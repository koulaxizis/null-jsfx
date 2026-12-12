// NULL JSFX - checks that the Learn rules of the Assisted plugins do what they promise.
// SPDX-License-Identifier: MIT
//
// usage: assisted_test <dir with assisted_eq.jsfx, assisted_comp.jsfx and gfx/>
//
// Each case renders a known signal through a plugin (and its GFX version) with Learn On, then
// reads the hidden Learned sliders back:
//   EQ  - a spectrum on the -4.5 dB/oct reference with a +6 dB bump at 250-400 Hz reads as mud
//         (the mud region high, the others near 0), the bump's band becomes the mud frequency,
//         Learn returns to Off, and the EQ then cuts there;
//       - silence never finishes learning;
//       - Learn turned off after 1 s finishes with what it heard.
//   Comp - a signal stepping between -30 and -6 dBFS: the 90th percentile reads near -6 dBFS,
//         the median near the quiet level, and the crest factor of a sine near 3 dB;
//       - a click train every 250 ms gives an onset interval near 250 ms;
//       - with Target Podcast, the output after Learn reads near -16 LUFS.
//   Reverb - clicks every 250 ms read as onsets 250 ms apart and keep the Warm decay under six
//         of them (the tail after Learn is shorter); white noise reads bright, a twice
//         low-passed one dark.
//   Delay - at 100 bpm the Natural echo comes a quarter note (600 ms) after the dry signal;
//         after Learn on clicks faster than the Warm echoes, the repeats halve: each echo of
//         a burst is about 15 dB under the one before.
//   De-Esser (4.3) - a voice (a 150 Hz harmonic tone) with hiss bursts around 7 kHz between its
//         notes: the learned frequency is in the hiss, the esses read louder there than the
//         vowels, and afterwards the bursts lose level while the tone keeps its own.
//   Native - the VST3/CLAP DSP (native/plugins/assisted_*/Assisted*DSP.hpp) learns the same
//         values as the JSFX from the same 16 s and then sounds the same (1e-5); the comparison
//         test (native/test/compare) covers the rest but never plays 15 s with Learn On.
// Exit code 0 when every check passes.
//
// build: g++ -O2 -std=c++17 -I <ysfx>/include -I native/common -I native/plugins/assisted_eq
//            -I native/plugins/assisted_comp -I native/plugins/assisted_reverb
//            -I native/plugins/assisted_delay tests/assisted_test.cpp libysfx.a -lpthread -ldl

#include <ysfx.h>

#include "AssistedCompDSP.hpp"
#include "AssistedDeesserDSP.hpp"
#include "AssistedGateDSP.hpp"
#include "AssistedLimiterDSP.hpp"
#include "AssistedWidthDSP.hpp"
#include "AssistedSaturationDSP.hpp"
#include "AssistedDelayDSP.hpp"
#include "AssistedEqDSP.hpp"
#include "AssistedReverbDSP.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <unistd.h>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <type_traits>
#include <vector>

static int g_fail = 0;

static void check(bool ok, const std::string& what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok)
        ++g_fail;
}

static ysfx_t* load(const std::string& path, double sr)
{
    ysfx_config_t* cfg = ysfx_config_new();
    ysfx_guess_file_roots(cfg, path.c_str());
    ysfx_t* fx = ysfx_new(cfg);
    ysfx_config_free(cfg);
    if (!ysfx_load_file(fx, path.c_str(), 0) || !ysfx_compile(fx, ysfx_compile_no_gfx))
    {
        std::printf("FAIL %s does not compile\n", path.c_str());
        ++g_fail;
        ysfx_free(fx);
        return nullptr;
    }
    ysfx_set_sample_rate(fx, sr);
    ysfx_set_block_size(fx, 512);
    ysfx_init(fx);
    return fx;
}

// renders `seconds` of gen(t) -> (l, r); returns the output
using Gen = std::function<void(size_t, double&, double&)>;
static std::vector<double> render(ysfx_t* fx, double sr, double seconds, const Gen& gen,
                                  double setAt = -1, uint32_t setSlider = 0, double setValue = 0)
{
    const size_t n = size_t(seconds * sr);
    std::vector<double> out;
    out.reserve(2 * n);
    std::vector<double> l(512), r(512), ol(512), orr(512);
    bool set = false;
    for (size_t pos = 0; pos < n; pos += 512)
    {
        const uint32_t m = uint32_t(std::min<size_t>(512, n - pos));
        if (!set && setAt >= 0 && double(pos) >= setAt * sr)
        {
            ysfx_slider_set_value(fx, setSlider, setValue);
            set = true;
        }
        for (uint32_t i = 0; i < m; ++i)
            gen(pos + i, l[i], r[i]);
        const double* ins[2] = { l.data(), r.data() };
        double* outs[2] = { ol.data(), orr.data() };
        ysfx_process_double(fx, ins, outs, 2, 2, m);
        for (uint32_t i = 0; i < m; ++i)
        {
            out.push_back(ol[i]);
            out.push_back(orr[i]);
        }
    }
    return out;
}

static double slider(ysfx_t* fx, uint32_t i) { return ysfx_slider_get_value(fx, i); }

// the host tempo the plugin sees from now on
static void set_tempo(ysfx_t* fx, double bpm)
{
    ysfx_time_info_t ti {};
    ti.tempo = bpm;
    ti.playback_state = ysfx_playback_paused;
    ti.time_signature[0] = 4;
    ti.time_signature[1] = 4;
    ysfx_set_time_info(fx, &ti);
}

// the -60 dB time of a tail from its 50 ms RMS (twice the -5 to -35 dB time), in seconds
static double t60(const std::vector<double>& out, double sr, double from)
{
    const size_t w = size_t(0.05 * sr);
    std::vector<double> db;
    for (size_t i = size_t(from * sr); i + w <= out.size() / 2; i += w)
    {
        double s = 0;
        for (size_t j = i; j < i + w; ++j)
            s += out[2 * j] * out[2 * j];
        db.push_back(10 * std::log10(s / double(w) + 1e-30));
    }
    double t5 = -1, t35 = -1;
    for (size_t i = 0; i < db.size(); ++i)
    {
        if (t5 < 0 && db[i] < db[0] - 5)
            t5 = double(i) * 0.05;
        if (t35 < 0 && db[i] < db[0] - 35)
            t35 = double(i) * 0.05;
    }
    return t5 >= 0 && t35 >= 0 ? 2 * (t35 - t5) : -1;
}

// a sum of sines, 24 per octave from 30 Hz to 16 kHz, with random phases: every third-octave
// band holds the same number of them, so the band levels follow amp_db(f)
static Gen spectrum(double sr, const std::function<double(double)>& amp_db, double level)
{
    auto fs = std::make_shared<std::vector<double>>();
    auto as = std::make_shared<std::vector<double>>();
    auto ps = std::make_shared<std::vector<double>>();
    std::mt19937 rng(7);
    std::uniform_real_distribution<double> u(0, 2 * M_PI);
    double sum = 0;
    for (double f = 20; f < 20000; f *= std::pow(2.0, 1.0 / 24))
    {
        fs->push_back(f);
        as->push_back(std::pow(10.0, amp_db(f) / 20));
        ps->push_back(u(rng));
        sum += as->back() * as->back() / 2;
    }
    const double norm = std::pow(10.0, level / 20) / std::sqrt(sum);
    return [=](size_t n, double& l, double& r) {
        double v = 0;
        const double t = double(n) / sr;
        for (size_t k = 0; k < fs->size(); ++k)
            v += (*as)[k] * std::sin(2 * M_PI * (*fs)[k] * t + (*ps)[k]);
        l = r = v * norm;
    };
}

// output RMS of a band around f (a narrow RBJ band-pass), in dB, after the first `skip` seconds
static double band_db(const std::vector<double>& out, double sr, double f, double skip)
{
    const double w = 2 * M_PI * f / sr, al = std::sin(w) / (2 * 8), a0 = 1 + al;
    const double b0 = al / a0, a1 = -2 * std::cos(w) / a0, a2 = (1 - al) / a0;
    double z1 = 0, z2 = 0, s = 0;
    size_t cnt = 0;
    for (size_t i = 0; i < out.size() / 2; ++i)
    {
        const double x = out[2 * i];
        const double y = b0 * x + z1;
        z1 = -a1 * y + z2;
        z2 = -b0 * x - a2 * y;
        if (double(i) >= skip * sr)
        {
            s += y * y;
            ++cnt;
        }
    }
    return 10 * std::log10(s / double(cnt) + 1e-30);
}

static void test_eq(const std::string& path)
{
    const std::string name = path.substr(path.find_last_of('/') + 1);
    const double sr = 48000;
    auto ref = [](double f) { return -4.5 * std::log2(f / 1000); };
    auto bump = [ref](double f) { return ref(f) + (f >= 250 && f <= 400 ? 6.0 : 0.0); };

    if (ysfx_t* fx = load(path, sr))
    {
        ysfx_slider_set_value(fx, 1, 4);   // Source Mix
        ysfx_slider_set_value(fx, 0, 1);   // Learn On
        const Gen g = spectrum(sr, bump, -20);
        render(fx, sr, 16, g);
        check(slider(fx, 0) == 0, name + ": Learn returns to Off after 15 s of signal");
        check(slider(fx, 8) == 1, name + ": Learned is Yes");
        check(slider(fx, 10) > 1.5, name + ": a 250-400 Hz bump reads as mud (" + std::to_string(slider(fx, 10)) + " dB)");
        check(slider(fx, 11) >= 250 && slider(fx, 11) <= 400,
              name + ": the mud frequency is in the bump (" + std::to_string(slider(fx, 11)) + " Hz)");
        bool flat = true;
        for (uint32_t i : { 9u, 12u, 13u, 14u })
            flat = flat && std::fabs(slider(fx, i)) < 1.5;
        check(flat, name + ": low, honk, presence and air stay within 1.5 dB of the reference (" + std::to_string(slider(fx, 9)) + ", " + std::to_string(slider(fx, 12)) + ", " + std::to_string(slider(fx, 13)) + ", " + std::to_string(slider(fx, 14)) + ")");
        // the EQ now cuts the bump: compare the band at 315 Hz with 1 kHz, before and after
        const std::vector<double> out = render(fx, sr, 2, g);
        const double before = bump(315) - bump(1000);
        const double after = band_db(out, sr, 315, 0.5) - band_db(out, sr, 1000, 0.5);
        check(after < before - 1, name + ": after Learn the EQ cuts 315 Hz against 1 kHz (" +
                                      std::to_string(before) + " -> " + std::to_string(after) + " dB)");
        ysfx_free(fx);
    }

    if (ysfx_t* fx = load(path, sr))
    {
        ysfx_slider_set_value(fx, 0, 1);
        render(fx, sr, 16, [](size_t, double& l, double& r) { l = r = 0; });
        check(slider(fx, 0) == 1 && slider(fx, 8) == 0, name + ": silence never finishes learning");
        ysfx_free(fx);
    }

    if (ysfx_t* fx = load(path, sr))
    {
        ysfx_slider_set_value(fx, 0, 1);
        render(fx, sr, 1.5, spectrum(sr, ref, -20), 1.0, 0, 0);
        check(slider(fx, 8) == 1, name + ": Learn turned off after 1 s finishes with what it heard");
        ysfx_free(fx);
    }
}


// integrated loudness (BS.1770, as the plugin measures it but with exact gating) of an output
static double lufs(const std::vector<double>& out, double sr, double skip)
{
    const double pi = M_PI;
    double k = std::tan(pi * 1681.974450955533 / sr);
    const double vh = std::pow(10.0, 3.999843853973347 / 20), vb = std::pow(vh, 0.4996667741545416);
    double q = 0.7071752369554196, a0 = 1 + k / q + k * k;
    const double b0 = (vh + vb * k / q + k * k) / a0, b1 = 2 * (k * k - vh) / a0, b2 = (vh - vb * k / q + k * k) / a0;
    const double a1 = 2 * (k * k - 1) / a0, a2 = (1 - k / q + k * k) / a0;
    k = std::tan(pi * 38.13547087602444 / sr);
    q = 0.5003270373238773;
    const double c0 = 1 + k / q + k * k, c1 = 2 * (k * k - 1) / c0, c2 = (1 - k / q + k * k) / c0;
    double z[2][4] = {};
    const size_t sub = size_t(0.1 * sr);
    std::vector<double> subs;
    double acc = 0;
    size_t cnt = 0;
    for (size_t i = size_t(skip * sr); i < out.size() / 2; ++i)
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            const double x = out[2 * i + ch];
            const double y = b0 * x + z[ch][0];
            z[ch][0] = b1 * x - a1 * y + z[ch][1];
            z[ch][1] = b2 * x - a2 * y;
            const double kk = y + z[ch][2];
            z[ch][2] = -2 * y - c1 * kk + z[ch][3];
            z[ch][3] = y - c2 * kk;
            acc += kk * kk;
        }
        if (++cnt == sub)
        {
            subs.push_back(acc);
            acc = 0;
            cnt = 0;
        }
    }
    std::vector<double> blocks;
    for (size_t i = 3; i < subs.size(); ++i)
        blocks.push_back((subs[i] + subs[i - 1] + subs[i - 2] + subs[i - 3]) / (4.0 * double(sub)));
    auto mean = [&](double gate) {
        double p = 0, n = 0;
        for (double b : blocks)
            if (-0.691 + 10 * std::log10(b) > gate) { p += b; n += 1; }
        return n > 0 ? -0.691 + 10 * std::log10(p / n) : -200.0;
    };
    return mean(mean(-70) - 10);
}

static void test_comp(const std::string& path)
{
    const std::string name = path.substr(path.find_last_of('/') + 1);
    const double sr = 48000;
    // a 1 kHz sine whose level steps every 0.5 s: three quiet steps (-20 dBFS), then one at -6
    auto steps = [sr](double quiet) {
        return [sr, quiet](size_t n, double& l, double& r) {
            const double t = double(n) / sr;
            const double db = (size_t(t / 0.5) % 4) == 3 ? -6.0 : quiet;
            l = r = std::pow(10.0, db / 20) * std::sqrt(2.0) * std::sin(2 * M_PI * 1000 * t);
        };
    };
    if (ysfx_t* fx = load(path, sr))
    {
        ysfx_slider_set_value(fx, 0, 1);
        render(fx, sr, 16, steps(-20));
        check(slider(fx, 0) == 0 && slider(fx, 8) == 1, name + ": Learn finishes and returns to Off");
        check(std::fabs(slider(fx, 9) + 6) < 1, name + ": the loud parts read near -6 dBFS (" + std::to_string(slider(fx, 9)) + ")");
        check(std::fabs(slider(fx, 10) + 20) < 1, name + ": the median reads near -20 dBFS (" + std::to_string(slider(fx, 10)) + ")");
        check(std::fabs(slider(fx, 11) - 3) < 1, name + ": a sine's crest factor reads near 3 dB (" + std::to_string(slider(fx, 11)) + ")");
        ysfx_free(fx);
    }
    // (4.3) the quiet steps 34 dB under the loud parts are left out by the relative gate
    if (ysfx_t* fx = load(path, sr))
    {
        ysfx_slider_set_value(fx, 0, 1);
        render(fx, sr, 16, steps(-40));
        check(std::fabs(slider(fx, 10) + 6) < 1, name + ": the relative gate leaves out parts 34 dB down (median " + std::to_string(slider(fx, 10)) + ")");
        ysfx_free(fx);
    }
    // clicks every 250 ms (a 2 ms burst at -6 dBFS over a -40 dBFS hum)
    auto clicks = [sr](size_t n, double& l, double& r) {
        const double t = double(n) / sr;
        const double ph = std::fmod(t, 0.25);
        const double a = ph < 0.002 ? 0.5 : 0.01;
        l = r = a * std::sin(2 * M_PI * 220 * t);
    };
    if (ysfx_t* fx = load(path, sr))
    {
        ysfx_slider_set_value(fx, 0, 1);
        render(fx, sr, 16, clicks);
        check(std::fabs(slider(fx, 12) - 250) < 15, name + ": clicks every 250 ms read as onsets 250 ms apart (" + std::to_string(slider(fx, 12)) + " ms)");
        ysfx_free(fx);
    }
    // Podcast: after Learn the output sits near -16 LUFS
    if (ysfx_t* fx = load(path, sr))
    {
        ysfx_slider_set_value(fx, 2, 5);
        ysfx_slider_set_value(fx, 0, 1);
        auto ref = [](double f) { return -4.5 * std::log2(f / 1000); };
        const Gen g = spectrum(sr, ref, -30);
        render(fx, sr, 16, g);
        const std::vector<double> out = render(fx, sr, 6, g);
        const double l = lufs(out, sr, 1);
        check(std::fabs(l + 16) < 1.5, name + ": Target Podcast brings the output near -16 LUFS (" + std::to_string(l) + " LUFS)");
        ysfx_free(fx);
    }
    // (4.3) Extra Target Broadcast and Streaming stand in for Target: -23 and -14 LUFS from the shared
    // loudness targets
    for (auto [extra, want] : { std::pair<int, double>{ 6, -23 }, std::pair<int, double>{ 7, -14 } })
        if (ysfx_t* fx = load(path, sr))
        {
            ysfx_slider_set_value(fx, 2, 0);
            ysfx_slider_set_value(fx, 19, extra);
            ysfx_slider_set_value(fx, 0, 1);
            auto ref = [](double f) { return -4.5 * std::log2(f / 1000); };
            const Gen g = spectrum(sr, ref, -30);
            render(fx, sr, 16, g);
            const std::vector<double> out = render(fx, sr, 6, g);
            const double l = lufs(out, sr, 1);
            check(std::fabs(l - want) < 1.5, name + ": Extra Target " + (extra == 6 ? "Broadcast" : "Streaming") + " brings the output near "
                  + std::to_string(int(want)) + " LUFS (" + std::to_string(l) + " LUFS)");
            ysfx_free(fx);
        }
}

// the native DSP against the JSFX: same input (rounded to float, as a host gives it), same
// 512-sample blocks, Learn On from the start; the learned sliders must match exactly and the
// output, during and after Learn, within 1e-5
template <class Dsp>
static void test_native(const std::string& path, Dsp& dsp, int numValues, const std::vector<std::pair<int, double>>& set,
                        const Gen& gen, double tempo = 0, const Gen* ref = nullptr, uint32_t done = 8)
{
    // (4.3) ref: the reference on pins 3/4; done: the slider that says Learn (or Learn Reference) finished
    const std::string name = path.substr(path.find_last_of('/') + 1) + " vs native" + (ref ? " (reference)" : "");
    const double sr = 48000;
    ysfx_t* fx = load(path, sr);
    if (!fx)
        return;
    if (tempo > 0)
        set_tempo(fx, tempo);
    for (int i = 0; i < numValues; ++i)
        dsp.s[i] = ysfx_slider_get_value(fx, uint32_t(i));
    for (auto [i, v] : set)
    {
        ysfx_slider_set_value(fx, uint32_t(i), v);
        dsp.s[i] = v;
    }
    dsp.setSampleRate(sr);
    dsp.update();
    std::vector<double> l(512), r(512), ol(512), orr(512);
    std::vector<float> fl(512), fr(512), nl(512), nr(512);
    std::vector<double> l3(512, 0.0), r3(512, 0.0);
    std::vector<float> f3(512, 0.0f), g3(512, 0.0f);
    double worst = 0;
    const size_t n = size_t(18 * sr);
    for (size_t pos = 0; pos < n; pos += 512)
    {
        for (uint32_t i = 0; i < 512; ++i)
        {
            double a, b;
            gen(pos + i, a, b);
            fl[i] = float(a); fr[i] = float(b);
            l[i] = fl[i]; r[i] = fr[i];
            if (ref)
            {
                (*ref)(pos + i, a, b);
                f3[i] = float(a); g3[i] = float(b);
                l3[i] = f3[i]; r3[i] = g3[i];
            }
        }
        const double* ins[4] = { l.data(), r.data(), l3.data(), r3.data() };
        double* outs[2] = { ol.data(), orr.data() };
        ysfx_process_double(fx, ins, outs, ref ? 4 : 2, 2, 512);
        if constexpr (std::is_same_v<Dsp, nullassisteddelay::AssistedDelayProcessor>)
            dsp.block(tempo > 0 ? tempo : 120.0);
        else
            dsp.block();
        dsp.process(fl.data(), fr.data(), nl.data(), nr.data(), 512, f3.data(), g3.data());
        for (uint32_t i = 0; i < 512; ++i)
            worst = std::max({ worst, std::fabs(ol[i] - nl[i]), std::fabs(orr[i] - nr[i]) });
    }
    bool same = true;
    std::string vals;
    for (int i = 0; i < numValues; ++i)
    {
        const double a = ysfx_slider_get_value(fx, uint32_t(i));
        if (a != dsp.s[i])
        {
            same = false;
            vals += " slider" + std::to_string(i + 1) + " " + std::to_string(a) + "/" + std::to_string(dsp.s[i]);
        }
    }
    check(ysfx_slider_get_value(fx, done) == 1, name + ": Learn finished");
    check(same, name + ": the learned sliders match" + vals);
    char buf[64];
    std::snprintf(buf, sizeof(buf), " (max |diff| %.3g)", worst);
    check(worst <= 1e-5, name + ": the output matches" + buf);
    ysfx_free(fx);
}

// 250 ms clicks: a 2 ms burst at -6 dBFS over a -40 dBFS hum
static void clicks(double sr, size_t n, double& l, double& r)
{
    const double t = double(n) / sr;
    const double a = std::fmod(t, 0.25) < 0.002 ? 0.5 : 0.01;
    l = r = a * std::sin(2 * M_PI * 220 * t);
}

static void test_reverb(const std::string& path)
{
    const std::string name = path.substr(path.find_last_of('/') + 1);
    const double sr = 48000;
    const Gen click = [sr](size_t n, double& l, double& r) { clicks(sr, n, l, r); };
    std::mt19937 rng(3);
    std::normal_distribution<double> nd(0, 0.1);
    auto noise = [&](size_t, double& l, double& r) { l = r = nd(rng); };
    // a 3 s noise burst then 4 s of silence: the tail's -60 dB time
    auto tail = [&](ysfx_t* fx) {
        std::mt19937 g2(5);
        const std::vector<double> out = render(fx, sr, 7, [&](size_t n, double& l, double& r) {
            l = r = double(n) < 3 * sr ? nd(g2) : 0.0;
        });
        return t60(out, sr, 3.5); // after the ducking has let go
    };
    double before = -1;
    if (ysfx_t* fx = load(path, sr))
    {
        ysfx_slider_set_value(fx, 1, 3); // Source Instrument, Target Warm: 1.98 s
        ysfx_slider_set_value(fx, 2, 1);
        before = tail(fx);
        ysfx_slider_set_value(fx, 0, 1);
        render(fx, sr, 16, click);
        check(slider(fx, 0) == 0 && slider(fx, 8) == 1, name + ": Learn finishes and returns to Off");
        check(std::fabs(slider(fx, 11) - 250) < 15, name + ": clicks every 250 ms read as onsets 250 ms apart (" + std::to_string(slider(fx, 11)) + " ms)");
        const double after = tail(fx);
        check(before > 0 && after > 0 && after < before * 0.85,
              name + ": the decay is kept under six onset intervals (" + std::to_string(before) + " -> " + std::to_string(after) + " s)");
        ysfx_free(fx);
    }
    if (ysfx_t* fx = load(path, sr))
    {
        ysfx_slider_set_value(fx, 0, 1);
        render(fx, sr, 16, noise);
        check(slider(fx, 12) > -3, name + ": white noise reads bright (" + std::to_string(slider(fx, 12)) + " dB)");
        ysfx_free(fx);
    }
    if (ysfx_t* fx = load(path, sr))
    {
        double z1 = 0, z2 = 0;
        const double a = 1 - std::exp(-2 * M_PI * 300 / sr);
        ysfx_slider_set_value(fx, 0, 1);
        render(fx, sr, 16, [&](size_t, double& l, double& r) {
            z1 += a * (nd(rng) - z1);
            z2 += a * (z1 - z2);
            l = r = 4 * z2;
        });
        check(slider(fx, 12) < -20, name + ": noise low-passed twice at 300 Hz reads dark (" + std::to_string(slider(fx, 12)) + " dB)");
        ysfx_free(fx);
    }
}

// the peak of |left| within [t0, t1) seconds and where it is (in seconds)
static std::pair<double, double> peak(const std::vector<double>& out, double sr, double t0, double t1)
{
    double p = 0, at = -1;
    for (size_t i = size_t(t0 * sr); i < size_t(t1 * sr) && 2 * i < out.size(); ++i)
        if (std::fabs(out[2 * i]) > p)
        {
            p = std::fabs(out[2 * i]);
            at = double(i) / sr;
        }
    return { p, at };
}

static void test_delay(const std::string& path)
{
    const std::string name = path.substr(path.find_last_of('/') + 1);
    const double sr = 48000;
    // a 20 ms 1 kHz burst at the start, then silence
    auto burst = [sr](size_t n, double& l, double& r) {
        l = r = double(n) < 0.02 * sr ? 0.5 * std::sin(2 * M_PI * 1000 * double(n) / sr) : 0.0;
    };
    if (ysfx_t* fx = load(path, sr))
    {
        set_tempo(fx, 100);
        ysfx_slider_set_value(fx, 1, 3); // Instrument
        const std::vector<double> out = render(fx, sr, 1.5, burst);
        const auto e = peak(out, sr, 0.1, 1.2);
        check(std::fabs(e.second - 0.6) < 0.025, name + ": at 100 bpm the Natural echo comes after a quarter note (" + std::to_string(e.second) + " s)");
        ysfx_free(fx);
    }
    if (ysfx_t* fx = load(path, sr))
    {
        set_tempo(fx, 100);
        ysfx_slider_set_value(fx, 1, 3); // Instrument
        ysfx_slider_set_value(fx, 2, 1); // Warm: a dotted quarter (900 ms), 4 repeats
        ysfx_slider_set_value(fx, 0, 1);
        render(fx, sr, 16, [sr](size_t n, double& l, double& r) { clicks(sr, n, l, r); });
        render(fx, sr, 4, [](size_t, double& l, double& r) { l = r = 0; });
        check(slider(fx, 8) == 1 && std::fabs(slider(fx, 11) - 250) < 15, name + ": Learn reads the clicks' onsets (" + std::to_string(slider(fx, 11)) + " ms)");
        const std::vector<double> out = render(fx, sr, 2.5, burst);
        const double e1 = peak(out, sr, 0.85, 0.95).first, e2 = peak(out, sr, 1.75, 1.85).first;
        const double d = 20 * std::log10(e2 / e1);
        check(std::fabs(d + 15) < 1.5, name + ": with onsets faster than the echoes the repeats halve (" + std::to_string(d) + " dB per echo)");
        ysfx_free(fx);
    }
}

// (4.3) a voice: a 150 Hz harmonic tone for 0.4 s, then 0.1 s of hiss band-passed around 7 kHz
static Gen voice_with_esses(double sr, double ess_db)
{
    auto st = std::make_shared<std::array<double, 4>>();
    const double w = 2 * M_PI * 7000 / sr, al = std::sin(w) / (2 * 2.0), a0 = 1 + al;
    const double b0 = al / a0, a1 = -2 * std::cos(w) / a0, a2 = (1 - al) / a0;
    const double ess = std::pow(10.0, ess_db / 20);
    return [=](size_t n, double& l, double& r) {
        const double t = double(n) / sr, ph = std::fmod(t, 0.5);
        uint32_t h = uint32_t(n) * 2654435761u;
        h ^= h >> 15;
        h *= 2246822519u;
        h ^= h >> 13;
        const double noise = double(h & 0xffff) / 32768.0 - 1;
        const double y = b0 * noise + (*st)[0];
        (*st)[0] = -a1 * y + (*st)[1];
        (*st)[1] = -b0 * noise - a2 * y;
        double v = 0;
        if (ph < 0.4)
        {
            for (int k = 1; k <= 20; ++k)
                v += std::sin(2 * M_PI * k * 150 * t) / k;
            v *= 0.05;
        }
        else
            v = ess * 4 * y;
        l = r = v;
    };
}

static void test_deesser(const std::string& path)
{
    const std::string name = path.substr(path.find_last_of('/') + 1);
    const double sr = 48000;
    if (ysfx_t* fx = load(path, sr))
    {
        ysfx_slider_set_value(fx, 0, 1);
        const Gen g = voice_with_esses(sr, -12);
        // the bursts' level before Learn has set anything that cuts them hard (Amount 0)
        ysfx_slider_set_value(fx, 3, 0);
        std::vector<double> out = render(fx, sr, 2, g);
        const double before = band_db(out, sr, 7000, 0.5), toneBefore = band_db(out, sr, 300, 0.5);
        ysfx_slider_set_value(fx, 3, 100);
        render(fx, sr, 15, g);
        check(slider(fx, 0) == 0 && slider(fx, 8) == 1, name + ": Learn finishes and returns to Off");
        check(slider(fx, 9) >= 5600 && slider(fx, 9) <= 9000, name + ": the learned frequency is in the hiss (" + std::to_string(slider(fx, 9)) + " Hz)");
        check(slider(fx, 10) > slider(fx, 11) + 6, name + ": the esses read louder than the vowels there (" + std::to_string(slider(fx, 10)) + " / " + std::to_string(slider(fx, 11)) + " dB)");
        out = render(fx, sr, 2, g);
        const double after = band_db(out, sr, 7000, 0.5);
        check(after < before - 2, name + ": after Learn the esses lose level (" + std::to_string(before) + " -> " + std::to_string(after) + " dB)");
        const double tone = band_db(out, sr, 300, 0.5);
        check(std::fabs(tone - toneBefore) < 0.5, name + ": the voice keeps its level (" + std::to_string(toneBefore) + " -> " + std::to_string(tone) + " dB at 300 Hz)");
        ysfx_free(fx);
    }
    if (ysfx_t* fx = load(path, sr))
    {
        ysfx_slider_set_value(fx, 0, 1);
        render(fx, sr, 16, [](size_t, double& l, double& r) { l = r = 0; });
        check(slider(fx, 0) == 1 && slider(fx, 8) == 0, name + ": silence never finishes learning");
        ysfx_free(fx);
    }
}

// (4.3) a drum: a 200 Hz hit every 0.5 s (peak -6 dB, falling 20 dB in 0.12 s) over noise at
// about -60 dB
static Gen hits_over_noise(double sr)
{
    return [=](size_t n, double& l, double& r) {
        const double t = double(n) / sr, ph = std::fmod(t, 0.5);
        uint32_t h = uint32_t(n) * 2654435761u;
        h ^= h >> 15;
        h *= 2246822519u;
        h ^= h >> 13;
        const double noise = 0.001 * (double(h & 0xffff) / 32768.0 - 1);
        l = r = 0.5 * std::sin(2 * M_PI * 200 * t) * std::exp(-ph / 0.05) + noise;
    };
}

static double rms_db(const std::vector<double>& out, double sr, double t0, double t1)
{
    double s = 0, k = 0;
    for (size_t i = 0; i + 1 < out.size(); i += 2)
    {
        const double ph = std::fmod(double(i / 2) / sr, 0.5);
        if (double(i / 2) / sr >= 0.5 && ph >= t0 && ph < t1)
        {
            s += out[i] * out[i];
            k += 1;
        }
    }
    return 10 * std::log10(std::max(s / std::max(k, 1.0), 1e-20));
}

static void test_gate(const std::string& path)
{
    const std::string name = path.substr(path.find_last_of('/') + 1);
    const double sr = 48000;
    if (ysfx_t* fx = load(path, sr))
    {
        const Gen g = hits_over_noise(sr);
        ysfx_slider_set_value(fx, 1, 1); // Drums
        ysfx_slider_set_value(fx, 3, 0);
        std::vector<double> out = render(fx, sr, 3, g);
        const double noiseBefore = rms_db(out, sr, 0.46, 0.5), hitBefore = rms_db(out, sr, 0.005, 0.05);
        ysfx_slider_set_value(fx, 3, 100);
        ysfx_slider_set_value(fx, 0, 1);
        render(fx, sr, 15.5, g);
        check(slider(fx, 0) == 0 && slider(fx, 8) == 1, name + ": Learn finishes and returns to Off");
        check(slider(fx, 9) < -54 && slider(fx, 9) > -66, name + ": the floor reads the noise (" + std::to_string(slider(fx, 9)) + " dB)");
        check(slider(fx, 10) > -20, name + ": the hits read loud (" + std::to_string(slider(fx, 10)) + " dB)");
        check(std::fabs(slider(fx, 11) - 500) < 30, name + ": the interval reads the hits (" + std::to_string(slider(fx, 11)) + " ms)");
        out = render(fx, sr, 3, g);
        const double noise = rms_db(out, sr, 0.46, 0.5), hit = rms_db(out, sr, 0.005, 0.05);
        check(noise < noiseBefore - 12, name + ": between the hits the noise goes down (" + std::to_string(noiseBefore) + " -> " + std::to_string(noise) + " dB)");
        check(std::fabs(hit - hitBefore) < 0.5, name + ": the hits keep their level (" + std::to_string(hitBefore) + " -> " + std::to_string(hit) + " dB)");
        ysfx_free(fx);
    }
    if (ysfx_t* fx = load(path, sr))
    {
        ysfx_slider_set_value(fx, 0, 1);
        render(fx, sr, 16, [](size_t, double& l, double& r) { l = r = 0; });
        check(slider(fx, 0) == 1 && slider(fx, 8) == 0, name + ": silence never finishes learning");
        ysfx_free(fx);
    }
}

// (4.3) Learn on a steady mix at about -20 LUFS, Streaming (-14 LUFS, -1 dBTP): the gain brings it up
// by the difference, and no sample passes the ceiling
static void test_limiter(const std::string& path)
{
    const std::string name = path.substr(path.find_last_of('/') + 1);
    const double sr = 48000;
    auto pink = [](double f) { return -4.5 * std::log2(f / 1000); };
    if (ysfx_t* fx = load(path, sr))
    {
        const Gen g = spectrum(sr, pink, -18);
        std::vector<double> out = render(fx, sr, 2, g);
        double before = 0;
        for (size_t i = sr; i < out.size(); ++i)
            before += out[i] * out[i];
        before = 10 * std::log10(before / double(out.size() - size_t(sr)));
        ysfx_slider_set_value(fx, 0, 1);
        render(fx, sr, 16, g);
        check(slider(fx, 0) == 0 && slider(fx, 8) == 1, name + ": Learn finishes and returns to Off");
        const double lufs = slider(fx, 9), tp = slider(fx, 10);
        check(lufs < -15 && lufs > -40, name + ": the learned loudness is the track's (" + std::to_string(lufs) + " LUFS)");
        check(tp > lufs + 3 && tp < 0, name + ": the true peak stands over the loudness (" + std::to_string(tp) + " dBTP)");
        out = render(fx, sr, 3, g);
        double after = 0, pk = 0;
        for (size_t i = sr; i < out.size(); ++i)
        {
            after += out[i] * out[i];
            pk = std::max(pk, std::fabs(out[i]));
        }
        after = 10 * std::log10(after / double(out.size() - size_t(sr)));
        const double want = std::min(12.0, -14 - lufs);
        check(std::fabs((after - before) - want) < 2.5, name + ": the level goes up by about the gain (" + std::to_string(after - before)
              + " dB for " + std::to_string(want) + ")");
        check(pk <= std::pow(10.0, -1.0 / 20) + 1e-9, name + ": no sample passes the -1 dB ceiling (" + std::to_string(20 * std::log10(pk)) + " dB)");
        ysfx_free(fx);
    }
    if (ysfx_t* fx = load(path, sr))
    {
        const Gen g = spectrum(sr, pink, -18);
        const std::vector<double> a = render(fx, sr, 2, g);
        double d = 0;
        for (size_t i = 0; i < 2000; ++i)
            d = std::max(d, std::fabs(a[i + 20000]));
        check(slider(fx, 8) == 0 && d > 0, name + ": before Learn it only guards the ceiling (no gain)");
        ysfx_free(fx);
    }
}

// (4.3) a stereo mix: a pink-ish mid (L = R) and, at side_db, the same mid 731 samples later as
// the side (the same spectrum, little correlation with the mid)
static Gen stereo_mix(double sr, double side_db)
{
    auto pink = [](double f) { return -4.5 * std::log2(f / 1000); };
    const Gen mid = spectrum(sr, pink, -20);
    const double k = std::pow(10.0, side_db / 20);
    return [=](size_t n, double& l, double& r) {
        double m, d, unused;
        mid(n, m, unused);
        mid(n + 731, d, unused);
        l = m + k * d;
        r = m - k * d;
    };
}

static void test_width(const std::string& path)
{
    const std::string name = path.substr(path.find_last_of('/') + 1);
    const double sr = 48000;
    if (ysfx_t* fx = load(path, sr))
    {
        const Gen g = stereo_mix(sr, -24);
        ysfx_slider_set_value(fx, 0, 1);
        render(fx, sr, 16, g);
        check(slider(fx, 0) == 0 && slider(fx, 8) == 1, name + ": Learn finishes and returns to Off");
        check(std::fabs(slider(fx, 10) + 24) < 3 && std::fabs(slider(fx, 11) + 24) < 3, name + ": a side 24 dB down reads so in the mids and highs (mid "
              + std::to_string(slider(fx, 10)) + ", high " + std::to_string(slider(fx, 11)) + " dB)");
        check(slider(fx, 12) > 0.9, name + ": a narrow mix reads correlated (" + std::to_string(slider(fx, 12)) + ")");
        const std::vector<double> out = render(fx, sr, 2, g);
        // the side's highs (its first difference), out and in
        double worst = 0, side = 0, sideIn = 0, last = 0, lastIn = 0;
        for (size_t i = 0; i + 1 < out.size(); i += 2)
        {
            double a, b;
            g(i / 2, a, b);
            worst = std::max(worst, std::fabs((out[i] + out[i + 1]) - (a + b)));
            const double so = out[i] - out[i + 1], si = a - b;
            side += (so - last) * (so - last);
            sideIn += (si - lastIn) * (si - lastIn);
            last = so;
            lastIn = si;
        }
        check(worst < 1e-6, name + ": the mono sum stays as it is (max |diff| " + std::to_string(worst) + ")");
        check(side > sideIn * 1.6, name + ": a too narrow mix gets wider (side " + std::to_string(10 * std::log10(side / sideIn)) + " dB)");
        ysfx_free(fx);
    }
}

// (4.3) the level (dB) of f Hz (a harmonic of 200 Hz) in the left channel after `skip` seconds:
// a DFT over whole periods of 200 Hz
static double tone_db(const std::vector<double>& out, double sr, double f, double skip)
{
    const size_t a = size_t(skip * sr), per = size_t(std::floor(sr / 200 + 0.5));
    const size_t n = ((out.size() / 2 - a) / per) * per;
    double re = 0, im = 0;
    for (size_t i = 0; i < n; ++i)
    {
        const double x = out[2 * (a + i)], ph = 2 * M_PI * f * (double(i) / sr);
        re += x * std::cos(ph);
        im += x * std::sin(ph);
    }
    return 20 * std::log10(2 * std::sqrt(re * re + im * im) / double(n) + 1e-30);
}

// (4.3) a sine of f Hz at peak amplitude a on both channels
static Gen sine(double sr, double f, double a)
{
    return [=](size_t n, double& l, double& r) { l = r = a * std::sin(2 * M_PI * f * (double(n) / sr)); };
}

// (4.3) the saturation: harmonics on loud parts, none on quiet ones, even harmonics from the bias,
// Amount 0 leaves the signal as it is, and Learn reads level, crest and brightness
static void test_saturation(const std::string& path)
{
    const std::string name = path.substr(path.find_last_of('/') + 1);
    const double sr = 48000;
    // the 2nd and 3rd harmonics of a 200 Hz sine, under the fundamental (dB)
    auto harmonics = [&](double a, int target, double amount, double& h2, double& h3) {
        h2 = h3 = 0;
        if (ysfx_t* fx = load(path, sr))
        {
            ysfx_slider_set_value(fx, 1, 3); // Instrument
            ysfx_slider_set_value(fx, 2, target);
            ysfx_slider_set_value(fx, 3, amount);
            const std::vector<double> out = render(fx, sr, 1.5, sine(sr, 200, a));
            const double f1 = tone_db(out, sr, 200, 0.5);
            h2 = tone_db(out, sr, 400, 0.5) - f1;
            h3 = tone_db(out, sr, 600, 0.5) - f1;
            ysfx_free(fx);
        }
    };
    double h2, h3, q2, q3, w2, w3;
    harmonics(0.5, 0, 100, h2, h3);
    harmonics(0.003, 0, 100, q2, q3);
    check(h3 > -40, name + ": a loud sine gets harmonics (3rd " + std::to_string(h3) + " dB)");
    check(q3 < h3 - 30, name + ": a quiet one hardly any (3rd " + std::to_string(q3) + " dB)");
    harmonics(0.5, 1, 100, w2, w3);
    harmonics(0.5, 2, 100, q2, q3);
    check(w2 > q2 + 10, name + ": Warm adds even harmonics, Bright hardly any (2nd " + std::to_string(w2) + " / " + std::to_string(q2) + " dB)");
    if (ysfx_t* fx = load(path, sr))
    {
        ysfx_slider_set_value(fx, 3, 0);
        const Gen g = sine(sr, 200, 0.5);
        const std::vector<double> out = render(fx, sr, 0.5, g);
        double worst = 0;
        for (size_t i = 0; i < out.size(); i += 2)
        {
            double a, b;
            g(i / 2, a, b);
            worst = std::max(worst, std::fabs(out[i] - a));
        }
        check(worst == 0, name + ": Amount 0 leaves the signal as it is (max |diff| " + std::to_string(worst) + ")");
        ysfx_free(fx);
    }
    if (ysfx_t* fx = load(path, sr))
    {
        auto pink = [](double f) { return -4.5 * std::log2(f / 1000); };
        ysfx_slider_set_value(fx, 0, 1);
        render(fx, sr, 16, spectrum(sr, pink, -24));
        check(slider(fx, 0) == 0 && slider(fx, 9) == 1, name + ": Learn finishes and returns to Off");
        check(std::fabs(slider(fx, 10) + 24) < 1.5, name + ": the level reads the track's (" + std::to_string(slider(fx, 10)) + " dB)");
        check(slider(fx, 11) > 3 && slider(fx, 11) < 20, name + ": the crest reads (" + std::to_string(slider(fx, 11)) + " dB)");
        check(slider(fx, 12) < -3 && slider(fx, 12) > -40, name + ": the brightness reads (" + std::to_string(slider(fx, 12)) + " dB)");
        ysfx_free(fx);
    }
}

// ---- (4.3) Learn Reference from the Reference File ----------------------------------------------

static ysfx_t* load_root(const std::string& path, const std::string& dataRoot, double sr)
{
    ysfx_config_t* cfg = ysfx_config_new();
    ysfx_register_builtin_audio_formats(cfg);
    ysfx_guess_file_roots(cfg, path.c_str());
    ysfx_set_data_root(cfg, dataRoot.c_str());
    ysfx_t* fx = ysfx_new(cfg);
    ysfx_config_free(cfg);
    if (!ysfx_load_file(fx, path.c_str(), 0) || !ysfx_compile(fx, ysfx_compile_no_gfx))
    {
        check(false, path + " compiles");
        ysfx_free(fx);
        return nullptr;
    }
    ysfx_set_sample_rate(fx, sr);
    ysfx_set_block_size(fx, 512);
    ysfx_init(fx);
    return fx;
}

// a WAV file of `seconds` of gen at sr: 32-bit float or 16-bit PCM, stereo
static void write_wav(const std::string& path, const Gen& gen, double sr, double seconds, bool f32)
{
    const uint32_t n = uint32_t(seconds * sr), bps = f32 ? 4 : 2, rate = uint32_t(sr);
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f)
    {
        check(false, "writes " + path);
        return;
    }
    auto u32 = [f](uint32_t v) { unsigned char b[4] = { uint8_t(v), uint8_t(v >> 8), uint8_t(v >> 16), uint8_t(v >> 24) }; std::fwrite(b, 1, 4, f); };
    auto u16 = [f](uint32_t v) { unsigned char b[2] = { uint8_t(v), uint8_t(v >> 8) }; std::fwrite(b, 1, 2, f); };
    const uint32_t data = n * 2 * bps;
    std::fwrite("RIFF", 1, 4, f); u32(36 + data); std::fwrite("WAVEfmt ", 1, 8, f);
    u32(16); u16(f32 ? 3 : 1); u16(2); u32(rate); u32(rate * 2 * bps); u16(2 * bps); u16(8 * bps);
    std::fwrite("data", 1, 4, f); u32(data);
    for (uint32_t i = 0; i < n; ++i)
    {
        double a, b;
        gen(i, a, b);
        for (double v : { a, b })
        {
            if (f32)
            {
                const float x = float(v);
                std::fwrite(&x, 4, 1, f);
            }
            else
            {
                const int16_t x = int16_t(std::lround(std::max(-1.0, std::min(32767.0 / 32768.0, v)) * 32768.0));
                u16(uint16_t(x));
            }
        }
    }
    std::fclose(f);
}

// one 512-sample block of gen through fx (the track on 1/2, silence on 3/4)
static void one_block(ysfx_t* fx, const Gen& gen, size_t pos)
{
    std::vector<double> l(512), r(512), z(512, 0.0), ol(512), orr(512);
    for (uint32_t i = 0; i < 512; ++i)
        gen(pos + i, l[i], r[i]);
    const double* ins[4] = { l.data(), r.data(), z.data(), z.data() };
    double* outs[2] = { ol.data(), orr.data() };
    ysfx_process_double(fx, ins, outs, 4, 2, 512);
}

// The Reference File against pins 3/4 and the native DSP. root holds null_jsfx_reference/ with
// a_ref48.wav (48 kHz float: the same samples the pins get) and b_ref44.wav (44.1 kHz 16-bit:
// read through the linear resampling). L: Learn Reference, F: Reference From (the file slider is
// F + 1), done: Reference Learned (all from 0).
template <class Dsp>
static void test_ref_file(const std::string& dir, const std::string& root, const std::string& plugin, int numValues,
                          uint32_t L, uint32_t F, uint32_t done, const Gen& track, const Gen& reference, double tempo)
{
    const double sr = 48000;
    const std::string plain = dir + "/" + plugin + ".jsfx";
    // pins 3/4, as before
    ysfx_t* pins = load(plain, sr);
    if (!pins)
        return;
    if (tempo > 0)
        set_tempo(pins, tempo);
    ysfx_slider_set_value(pins, L, 1);
    {
        std::vector<double> l(512), r(512), l3(512), r3(512), ol(512), orr(512);
        for (size_t pos = 0; pos < size_t(18 * sr); pos += 512)
        {
            for (uint32_t i = 0; i < 512; ++i)
            {
                double a, b;
                track(pos + i, l[i], r[i]);
                reference(pos + i, a, b);
                l3[i] = float(a);
                r3[i] = float(b);
            }
            const double* ins[4] = { l.data(), r.data(), l3.data(), r3.data() };
            double* outs[2] = { ol.data(), orr.data() };
            ysfx_process_double(pins, ins, outs, 4, 2, 512);
        }
    }
    check(slider(pins, done) == 1 && slider(pins, L) == 0, plugin + ": Learn Reference on pins 3/4 finishes");
    // the same reference from a_ref48.wav: learnt at once, in the block Learn Reference is turned on
    for (const std::string& path : { plain, dir + "/gfx/" + plugin + "_gfx.jsfx" })
    {
        const std::string name = path.substr(path.find_last_of('/') + 1);
        ysfx_t* fx = load_root(path, root, sr);
        if (!fx)
            continue;
        if (tempo > 0)
            set_tempo(fx, tempo);
        ysfx_slider_set_value(fx, F, 1);
        ysfx_slider_set_value(fx, F + 1, 0);
        ysfx_slider_set_value(fx, L, 1);
        one_block(fx, track, 0);
        bool same = true;
        std::string vals;
        for (int i = 0; i < numValues; ++i)
            if (uint32_t(i) != F && slider(fx, uint32_t(i)) != slider(pins, uint32_t(i)))
            {
                same = false;
                vals += " slider" + std::to_string(i + 1) + " " + std::to_string(slider(fx, uint32_t(i))) + "/"
                        + std::to_string(slider(pins, uint32_t(i)));
            }
        check(slider(fx, done) == 1 && slider(fx, L) == 0, name + ": Learn Reference from the Reference File finishes in one block");
        check(same, name + ": the Reference File learns what the same reference on pins 3/4 learns" + vals);
        ysfx_free(fx);
    }
    ysfx_free(pins);

    // b_ref44.wav (resampled 44.1 -> 48 kHz): the JSFX at once, the native DSP over the blocks
    ysfx_t* fx = load_root(plain, root, sr);
    if (!fx)
        return;
    if (tempo > 0)
        set_tempo(fx, tempo);
    ysfx_slider_set_value(fx, F, 1);
    ysfx_slider_set_value(fx, F + 1, 1);
    ysfx_slider_set_value(fx, L, 1);
    one_block(fx, track, 0);
    auto dsp = std::make_unique<Dsp>();
    for (int i = 0; i < numValues; ++i)
        dsp->s[i] = i == int(L) || i == int(F) ? 1.0 : (i == int(done) ? 0.0 : dsp->s[i]);
    dsp->setSampleRate(sr);
    dsp->update();
    nullassisted::RefFile file;
    nullassisted::loadRefFile((root + "/null_jsfx_reference/b_ref44.wav").c_str(), file);
    dsp->setReferenceFile(&file);
    std::vector<float> fl(512), fr(512), nl(512), nr(512), z(512, 0.0f);
    int blocks = 0;
    for (size_t pos = 0; blocks < 1000 && (blocks == 0 || dsp->feeding()); pos += 512, ++blocks)
    {
        for (uint32_t i = 0; i < 512; ++i)
        {
            double a, b;
            track(pos + i, a, b);
            fl[i] = float(a);
            fr[i] = float(b);
        }
        if constexpr (std::is_same_v<Dsp, nullassisteddelay::AssistedDelayProcessor>)
            dsp->block(tempo > 0 ? tempo : 120.0);
        else
            dsp->block();
        dsp->process(fl.data(), fr.data(), nl.data(), nr.data(), 512, z.data(), z.data());
    }
    bool same = true;
    std::string vals;
    for (int i = 0; i < numValues; ++i)
        if (slider(fx, uint32_t(i)) != dsp->s[i])
        {
            same = false;
            vals += " slider" + std::to_string(i + 1) + " " + std::to_string(slider(fx, uint32_t(i))) + "/" + std::to_string(dsp->s[i]);
        }
    check(slider(fx, done) == 1 && dsp->s[done] == 1 && dsp->s[L] == 0,
          plugin + " vs native: Learn Reference from a 44.1 kHz file finishes (native after " + std::to_string(blocks) + " blocks)");
    check(same, plugin + " vs native: the learnt reference matches" + vals);
    ysfx_free(fx);

    // c_short.wav (0.2 s): too short to learn from; Learn Reference gives up and goes Off
    if ((fx = load_root(plain, root, sr)))
    {
        if (tempo > 0)
            set_tempo(fx, tempo);
        ysfx_slider_set_value(fx, F, 1);
        ysfx_slider_set_value(fx, F + 1, 2);
        ysfx_slider_set_value(fx, L, 1);
        one_block(fx, track, 0);
        check(slider(fx, L) == 0 && slider(fx, done) == 0, plugin + ": a 0.2 s Reference File is too short: Learn Reference gives up");
        ysfx_free(fx);
    }
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf(stderr, "usage: assisted_test <dir>\n");
        return 2;
    }
    const std::string dir = argv[1];
    for (const char* f : { "/assisted_eq.jsfx", "/gfx/assisted_eq_gfx.jsfx" })
    {
        const std::string p = dir + f;
        if (FILE* fp = std::fopen(p.c_str(), "r"))
        {
            std::fclose(fp);
            test_eq(p);
        }
    }
    for (const char* f : { "/assisted_comp.jsfx", "/gfx/assisted_comp_gfx.jsfx" })
    {
        const std::string p = dir + f;
        if (FILE* fp = std::fopen(p.c_str(), "r"))
        {
            std::fclose(fp);
            test_comp(p);
        }
    }
    {
        auto ref = [](double f) { return -4.5 * std::log2(f / 1000); };
        auto bump = [ref](double f) { return ref(f) + (f >= 250 && f <= 400 ? 6.0 : 0.0); };
        auto eq = std::make_unique<nullassistedeq::AssistedEqProcessor>();
        test_native(dir + "/assisted_eq.jsfx", *eq, nullassistedeq::kNumValues, { { 1, 4 }, { 0, 1 } },
                    spectrum(48000, bump, -20));
        // (4.3) a pitched tone with a strong 7th harmonic, hiss bursts between its notes and Auto Source On, so the
        // pitch, voicing, sibilance, resonance and source guess of the shared analysis all count
        const Gen voiced = [](size_t n, double& l, double& r) {
            const double t = double(n) / 48000, ph = std::fmod(t, 0.5);
            uint32_t h = uint32_t(n) * 2654435761u;
            h ^= h >> 15;
            const double noise = double(h & 0xffff) / 32768.0 - 1;
            double y = 0;
            if (ph < 0.4)
            {
                const double f = 150;
                for (int k = 1; k <= 20; ++k)
                    y += std::sin(2 * M_PI * k * f * t) / k * (k == 7 ? 2.5 : 1);
                y *= 0.05;
            }
            else
                y = 0.03 * noise;
            l = y;
            r = y;
        };
        eq = std::make_unique<nullassistedeq::AssistedEqProcessor>();
        test_native(dir + "/assisted_eq.jsfx", *eq, nullassistedeq::kNumValues, { { 1, 0 }, { 16, 1 }, { 0, 1 } }, voiced);
        {
            char buf[200];
            std::snprintf(buf, sizeof(buf), "native Assisted EQ hears the pitch, the resonance at the 7th harmonic and the hiss"
                          " (%.0f Hz, %.0f Hz %.1f dB, %.1f dB, source %.0f, voiced %.0f)", eq->s[19], eq->s[22], eq->s[23], eq->s[21], eq->s[17], eq->s[18]);
            check(std::fabs(eq->s[19] - 150) < 8 && eq->s[18] > 50 && eq->s[22] > 900 && eq->s[22] < 1200 && eq->s[21] > 0, buf);
        }
        auto comp = std::make_unique<nullassistedcomp::AssistedCompProcessor>();
        test_native(dir + "/assisted_comp.jsfx", *comp, nullassistedcomp::kNumValues, { { 2, 5 }, { 14, 1 }, { 0, 1 } },
                    spectrum(48000, ref, -30));
        // clicks over a spectrum, so onsets, levels and brightness all count
        const Gen sp = spectrum(48000, ref, -30);
        const Gen mixed = [sp](size_t n, double& l, double& r) {
            double a, b, c, d;
            sp(n, a, b);
            clicks(48000, n, c, d);
            l = a + c;
            r = b + d;
        };
        auto rv = std::make_unique<nullassistedreverb::AssistedReverbProcessor>();
        test_native(dir + "/assisted_reverb.jsfx", *rv, nullassistedreverb::kNumValues, { { 2, 1 }, { 13, 1 }, { 0, 1 } }, mixed);
        auto dl = std::make_unique<nullassisteddelay::AssistedDelayProcessor>();
        test_native(dir + "/assisted_delay.jsfx", *dl, nullassisteddelay::kNumValues, { { 2, 2 }, { 13, 1 }, { 0, 1 } }, mixed, 100);
        // (4.3) Extra Target and Source Detail set: the tables beyond the seven targets and five sources
        eq = std::make_unique<nullassistedeq::AssistedEqProcessor>();
        test_native(dir + "/assisted_eq.jsfx", *eq, nullassistedeq::kNumValues, { { 1, 0 }, { 29, 2 }, { 28, 1 }, { 0, 1 } },
                    spectrum(48000, bump, -20));
        comp = std::make_unique<nullassistedcomp::AssistedCompProcessor>();
        test_native(dir + "/assisted_comp.jsfx", *comp, nullassistedcomp::kNumValues, { { 20, 5 }, { 19, 6 }, { 0, 1 } },
                    spectrum(48000, ref, -30));
        rv = std::make_unique<nullassistedreverb::AssistedReverbProcessor>();
        test_native(dir + "/assisted_reverb.jsfx", *rv, nullassistedreverb::kNumValues, { { 19, 14 }, { 18, 4 }, { 0, 1 } }, mixed);
        dl = std::make_unique<nullassisteddelay::AssistedDelayProcessor>();
        test_native(dir + "/assisted_delay.jsfx", *dl, nullassisteddelay::kNumValues, { { 19, 10 }, { 18, 2 }, { 0, 1 } }, mixed, 100);
        // Auto Source on a Source Detail of another source sets it back to General
        comp = std::make_unique<nullassistedcomp::AssistedCompProcessor>();
        test_native(dir + "/assisted_comp.jsfx", *comp, nullassistedcomp::kNumValues, { { 20, 13 }, { 14, 1 }, { 0, 1 } },
                    voiced);
        check(comp->s[20] == 0 || nullassisted::kSourceParent[nullassisted::kSources - 1 + int(comp->s[20])] == int(comp->s[1]),
              "native Assisted Comp: after Auto Source the Source Detail belongs to the Source (" + std::to_string(comp->s[1]) + ", "
              + std::to_string(comp->s[20]) + ")");
        // (4.3) Learn Reference: a bright, dynamic reference on pins 3/4 while a dull, steady track plays
        auto dull = [](double f) { return -4.5 * std::log2(f / 1000) - (f > 3000 ? 9.0 : 0.0); };
        auto bright = [](double f) { return -4.5 * std::log2(f / 1000) + (f > 3000 ? 6.0 : 0.0); };
        const Gen track = spectrum(48000, dull, -26);
        const Gen bsp = spectrum(48000, bright, -24);
        const Gen reference = [bsp](size_t n, double& l, double& r) {
            double a, b, c, d;
            bsp(n, a, b);
            clicks(48000, n, c, d);
            l = a + c;
            r = b + d;
        };
        eq = std::make_unique<nullassistedeq::AssistedEqProcessor>();
        test_native(dir + "/assisted_eq.jsfx", *eq, nullassistedeq::kNumValues, { { 30, 1 } }, track, 0, &reference, 32);
        check(eq->s[31] == 1 && eq->s[8] == 0 && eq->s[37] > 2,
              "native Assisted EQ: Learn Reference keeps the reference's air (" + std::to_string(eq->s[37])
              + " dB), turns Use Reference on and leaves Learn alone");
        comp = std::make_unique<nullassistedcomp::AssistedCompProcessor>();
        test_native(dir + "/assisted_comp.jsfx", *comp, nullassistedcomp::kNumValues, { { 21, 1 } }, track, 0, &reference, 23);
        rv = std::make_unique<nullassistedreverb::AssistedReverbProcessor>();
        test_native(dir + "/assisted_reverb.jsfx", *rv, nullassistedreverb::kNumValues, { { 20, 1 } }, track, 0, &reference, 22);
        dl = std::make_unique<nullassisteddelay::AssistedDelayProcessor>();
        test_native(dir + "/assisted_delay.jsfx", *dl, nullassisteddelay::kNumValues, { { 20, 1 } }, track, 100, &reference, 22);
        // then Learn on the track with Use Reference: the EQ lifts the highs toward the reference
        test_native(dir + "/assisted_eq.jsfx", *eq, nullassistedeq::kNumValues,
                    { { 30, 0 }, { 31, 1 }, { 32, 1 }, { 33, eq->s[33] }, { 34, eq->s[34] }, { 35, eq->s[35] },
                      { 36, eq->s[36] }, { 37, eq->s[37] }, { 0, 1 } }, track);
        check(eq->s[8] == 1 && eq->s[31] == 1, "native Assisted EQ: Learn with Use Reference keeps the reference");
    }
    for (const char* f : { "/assisted_deesser.jsfx", "/gfx/assisted_deesser_gfx.jsfx" })
        if (FILE* fp = std::fopen((dir + f).c_str(), "r"))
        {
            std::fclose(fp);
            test_deesser(dir + f);
        }
    {
        // (4.3) the native De-Esser learns and sounds as the JSFX, also with Extra Target and Detail
        auto ds = std::make_unique<nullassisteddeesser::AssistedDeesserProcessor>();
        test_native(dir + "/assisted_deesser.jsfx", *ds, nullassisteddeesser::kNumValues, { { 12, 1 }, { 0, 1 } },
                    voice_with_esses(48000, -12));
        ds = std::make_unique<nullassisteddeesser::AssistedDeesserProcessor>();
        test_native(dir + "/assisted_deesser.jsfx", *ds, nullassisteddeesser::kNumValues, { { 18, 2 }, { 17, 3 }, { 6, 1 }, { 0, 1 } },
                    voice_with_esses(48000, -18));
    }
    for (const char* f : { "/assisted_gate.jsfx", "/gfx/assisted_gate_gfx.jsfx" })
        if (FILE* fp = std::fopen((dir + f).c_str(), "r"))
        {
            std::fclose(fp);
            test_gate(dir + f);
        }
    {
        // (4.3) the native Gate learns and sounds as the JSFX, also with Extra Target, Detail and Key Listen
        auto gt = std::make_unique<nullassistedgate::AssistedGateProcessor>();
        test_native(dir + "/assisted_gate.jsfx", *gt, nullassistedgate::kNumValues, { { 12, 1 }, { 0, 1 } },
                    hits_over_noise(48000));
        gt = std::make_unique<nullassistedgate::AssistedGateProcessor>();
        test_native(dir + "/assisted_gate.jsfx", *gt, nullassistedgate::kNumValues, { { 18, 14 }, { 17, 4 }, { 5, 1.5 }, { 0, 1 } },
                    hits_over_noise(48000));
        gt = std::make_unique<nullassistedgate::AssistedGateProcessor>();
        test_native(dir + "/assisted_gate.jsfx", *gt, nullassistedgate::kNumValues, { { 6, 1 }, { 0, 1 } },
                    voice_with_esses(48000, -12));
    }
    for (const char* f : { "/assisted_limiter.jsfx", "/gfx/assisted_limiter_gfx.jsfx" })
        if (FILE* fp = std::fopen((dir + f).c_str(), "r"))
        {
            std::fclose(fp);
            test_limiter(dir + f);
        }
    {
        // (4.3) the native Limiter learns and sounds as the JSFX (Auto Source, Detail, Delta), and
        // learns a reference on 3/4
        auto pink = [](double f) { return -4.5 * std::log2(f / 1000); };
        auto lm = std::make_unique<nullassistedlimiter::AssistedLimiterProcessor>();
        test_native(dir + "/assisted_limiter.jsfx", *lm, nullassistedlimiter::kNumValues, { { 11, 1 }, { 2, 4 }, { 0, 1 } },
                    spectrum(48000, pink, -24));
        lm = std::make_unique<nullassistedlimiter::AssistedLimiterProcessor>();
        test_native(dir + "/assisted_limiter.jsfx", *lm, nullassistedlimiter::kNumValues, { { 16, 13 }, { 7, 1 }, { 6, 1 }, { 0, 1 } },
                    spectrum(48000, pink, -18));
        const Gen loud = spectrum(48000, pink, -16);
        lm = std::make_unique<nullassistedlimiter::AssistedLimiterProcessor>();
        test_native(dir + "/assisted_limiter.jsfx", *lm, nullassistedlimiter::kNumValues, { { 17, 1 } },
                    spectrum(48000, pink, -30), 0, &loud, 19);
        check(lm->s[18] == 1 && lm->s[17] == 0 && lm->s[20] > -20, "native Assisted Limiter: Learn Reference learns the reference's loudness ("
              + std::to_string(lm->s[20]) + " LUFS) and turns Use Reference on");
    }
    for (const char* f : { "/assisted_width.jsfx", "/gfx/assisted_width_gfx.jsfx" })
        if (FILE* fp = std::fopen((dir + f).c_str(), "r"))
        {
            std::fclose(fp);
            test_width(dir + f);
        }
    {
        // (4.3) the native Width learns and sounds as the JSFX (Auto Source, Detail, Extra Target,
        // Listen Side), and learns a reference on 3/4
        auto wd = std::make_unique<nullassistedwidth::AssistedWidthProcessor>();
        test_native(dir + "/assisted_width.jsfx", *wd, nullassistedwidth::kNumValues, { { 13, 1 }, { 0, 1 } },
                    stereo_mix(48000, -30));
        wd = std::make_unique<nullassistedwidth::AssistedWidthProcessor>();
        test_native(dir + "/assisted_width.jsfx", *wd, nullassistedwidth::kNumValues, { { 19, 9 }, { 18, 1 }, { 6, 1 }, { 5, 1 }, { 0, 1 } },
                    stereo_mix(48000, -36));
        const Gen wide = stereo_mix(48000, -18);
        wd = std::make_unique<nullassistedwidth::AssistedWidthProcessor>();
        test_native(dir + "/assisted_width.jsfx", *wd, nullassistedwidth::kNumValues, { { 20, 1 } },
                    stereo_mix(48000, -36), 0, &wide, 22);
        check(wd->s[21] == 1 && wd->s[20] == 0 && wd->s[23] > -20, "native Assisted Width: Learn Reference learns the reference's width ("
              + std::to_string(wd->s[23]) + " dB) and turns Use Reference on");
    }
    for (const char* f : { "/assisted_saturation.jsfx", "/gfx/assisted_saturation_gfx.jsfx" })
        if (FILE* fp = std::fopen((dir + f).c_str(), "r"))
        {
            std::fclose(fp);
            test_saturation(dir + f);
        }
    {
        // (4.3) the native Saturation learns and sounds as the JSFX (Auto Source, Detail, Extra
        // Target, the trims, Listen Harmonics)
        auto pink = [](double f) { return -4.5 * std::log2(f / 1000); };
        auto st = std::make_unique<nullassistedsaturation::AssistedSaturationProcessor>();
        test_native(dir + "/assisted_saturation.jsfx", *st, nullassistedsaturation::kNumValues, { { 13, 1 }, { 0, 1 } },
                    spectrum(48000, pink, -12), 0, nullptr, 9);
        st = std::make_unique<nullassistedsaturation::AssistedSaturationProcessor>();
        test_native(dir + "/assisted_saturation.jsfx", *st, nullassistedsaturation::kNumValues,
                    { { 19, 7 }, { 18, 2 }, { 4, 6 }, { 5, -2 }, { 6, 20 }, { 7, 1 }, { 0, 1 } },
                    voice_with_esses(48000, -12), 0, nullptr, 9);
        st = std::make_unique<nullassistedsaturation::AssistedSaturationProcessor>();
        test_native(dir + "/assisted_saturation.jsfx", *st, nullassistedsaturation::kNumValues, { { 1, 2 }, { 2, 6 }, { 3, 150 }, { 0, 1 } },
                    spectrum(48000, pink, -6), 0, nullptr, 9);
    }
    for (const char* f : { "/assisted_reverb.jsfx", "/gfx/assisted_reverb_gfx.jsfx" })
        if (FILE* fp = std::fopen((dir + f).c_str(), "r"))
        {
            std::fclose(fp);
            test_reverb(dir + f);
        }
    for (const char* f : { "/assisted_delay.jsfx", "/gfx/assisted_delay_gfx.jsfx" })
        if (FILE* fp = std::fopen((dir + f).c_str(), "r"))
        {
            std::fclose(fp);
            test_delay(dir + f);
        }
    {
        // (4.3) Learn Reference from the Reference File (a WAV in Data/null_jsfx_reference)
        const std::string root = (std::filesystem::temp_directory_path() / ("null_assisted_ref_" + std::to_string(::getpid()))).string();
        std::filesystem::create_directories(root + "/null_jsfx_reference");
        auto dull = [](double f) { return -4.5 * std::log2(f / 1000) - (f > 3000 ? 9.0 : 0.0); };
        auto bright = [](double f) { return -4.5 * std::log2(f / 1000) + (f > 3000 ? 6.0 : 0.0); };
        auto refAt = [bright](double rate) {
            const Gen bsp = spectrum(rate, bright, -24);
            return Gen([bsp, rate](size_t n, double& l, double& r) {
                double a, b, c, d;
                bsp(n, a, b);
                clicks(rate, n, c, d);
                l = a + c;
                r = b + d;
            });
        };
        const Gen track = spectrum(48000, dull, -26);
        const Gen ref48 = refAt(48000);
        write_wav(root + "/null_jsfx_reference/a_ref48.wav", ref48, 48000, 17, true);
        write_wav(root + "/null_jsfx_reference/b_ref44.wav", refAt(44100), 44100, 17, false);
        write_wav(root + "/null_jsfx_reference/c_short.wav", refAt(44100), 44100, 0.2, false);
        auto pink = [](double f) { return -4.5 * std::log2(f / 1000); };
        test_ref_file<nullassistedeq::AssistedEqProcessor>(dir, root, "assisted_eq", nullassistedeq::kNumValues, 30, 38, 32, track, ref48, 0);
        test_ref_file<nullassistedcomp::AssistedCompProcessor>(dir, root, "assisted_comp", nullassistedcomp::kNumValues, 21, 26, 23, track, ref48, 0);
        test_ref_file<nullassistedreverb::AssistedReverbProcessor>(dir, root, "assisted_reverb", nullassistedreverb::kNumValues, 20, 24, 22, track, ref48, 0);
        test_ref_file<nullassisteddelay::AssistedDelayProcessor>(dir, root, "assisted_delay", nullassisteddelay::kNumValues, 20, 24, 22, track, ref48, 100);
        test_ref_file<nullassistedlimiter::AssistedLimiterProcessor>(dir, root, "assisted_limiter", nullassistedlimiter::kNumValues, 17, 21, 19,
                                                                    spectrum(48000, pink, -30), ref48, 0);
        test_ref_file<nullassistedwidth::AssistedWidthProcessor>(dir, root, "assisted_width", nullassistedwidth::kNumValues, 20, 25, 22,
                                                                stereo_mix(48000, -36), ref48, 0);
        std::filesystem::remove_all(root);
    }
    std::printf("\n%d check(s) failed\n", g_fail);
    return g_fail ? 1 : 0;
}
