// NULL JSFX - Glitch FX: the held notes F#3, G3 and G#3 (Filter Sweep, Crush, Half Speed).
// SPDX-License-Identifier: MIT
//
// usage: glitch_notes_test <DATA/Effects/null_jsfx> [old glitch_fx.jsfx]
//
// Plays noise and a 220 Hz tone through Glitch FX with Trigger MIDI (velocity 127, Mix 100) and checks at 44.1 and 48 kHz:
//   - F#3 Filter Sweep closes: the highs of the noise fall by more than 20 dB after Sweep Time;
//   - G3 Crush: with Crush Bits 3 every wet value sits on the 3-bit grid and is held for the
//     samples of a quarter of 44.1 kHz;
//   - G#3 Half Speed: the tone comes out an octave down (zero crossings halve);
//   - with them released the dry signal passes (Mix follows no held note);
//   - the GFX JSFX plays every phrase exactly as the plain JSFX (0), and the native DSP
//     (GlitchFxDSP.hpp) within 1e-5, alone and together with C3 Stutter;
//   - with an older glitch_fx.jsfx given, Auto and the notes C3..F3 sound exactly as before (0).
// Exit code 0 when every check passes.
//
// build: g++ -O2 -std=c++17 -I <ysfx>/include -I native/plugins/glitch_fx
//        tests/glitch_notes_test.cpp libysfx.a -lpthread -ldl

#include <ysfx.h>

#include "GlitchFxDSP.hpp"
#include "GlitchFxSliders.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

static int g_fail = 0;

static void check(bool ok, const std::string& what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok)
        ++g_fail;
}

static constexpr uint32_t kBlock = 256;

struct Note {
    double at, len; // seconds
    int key;
};

// the input: 0 noise (Park-Miller, as the JSFX would make it), 1 a 220 Hz sine
static std::vector<double> input(int kind, double sr, size_t n)
{
    std::vector<double> x(n);
    double seed = 12345;
    for (size_t i = 0; i < n; ++i)
    {
        if (kind == 0)
        {
            seed = std::fmod(seed * 16807.0, 2147483647.0);
            x[i] = 0.5 * (seed / 2147483647.0 * 2.0 - 1.0);
        }
        else
            x[i] = 0.5 * std::sin(2 * M_PI * 220.0 * double(i) / sr);
    }
    return x;
}

static ysfx_t* load(const std::string& path, double sr)
{
    ysfx_config_t* cfg = ysfx_config_new();
    ysfx_guess_file_roots(cfg, path.c_str());
    ysfx_t* fx = ysfx_new(cfg);
    ysfx_config_free(cfg);
    if (!ysfx_load_file(fx, path.c_str(), 0) || !ysfx_compile(fx, ysfx_compile_no_gfx))
    {
        check(false, path + " compiles");
        ysfx_free(fx);
        return nullptr;
    }
    ysfx_set_sample_rate(fx, sr);
    ysfx_set_block_size(fx, kBlock);
    ysfx_init(fx);
    return fx;
}

// the phrase through a JSFX: sliders (1-based index, value), left channel out
static std::vector<double> runJsfx(ysfx_t* fx, double sr, const std::vector<double>& in,
                                   const std::vector<std::pair<int, double>>& sl, const std::vector<Note>& notes)
{
    for (const auto& s : sl)
        ysfx_slider_set_value(fx, uint32_t(s.first - 1), s.second);
    ysfx_time_info_t ti {};
    ti.tempo = 120;
    ti.playback_state = ysfx_playback_playing;
    ti.time_signature[0] = 4;
    ti.time_signature[1] = 4;
    std::vector<double> out(in.size()), l(kBlock), r(kBlock), ol(kBlock), orr(kBlock);
    for (size_t pos = 0; pos < in.size(); pos += kBlock)
    {
        const uint32_t m = uint32_t(std::min<size_t>(kBlock, in.size() - pos));
        ysfx_set_time_info(fx, &ti);
        for (const Note& nt : notes)
            for (int k = 0; k < 2; ++k)
            {
                const size_t at = size_t(std::lround((k == 0 ? nt.at : nt.at + nt.len) * sr));
                if (at >= pos && at < pos + m)
                {
                    const uint8_t msg[3] = { uint8_t(k == 0 ? 0x90 : 0x80), uint8_t(nt.key), 127 };
                    ysfx_midi_event_t ev {};
                    ev.offset = uint32_t(at - pos);
                    ev.size = 3;
                    ev.data = msg;
                    ysfx_send_midi(fx, &ev);
                }
            }
        for (uint32_t i = 0; i < m; ++i)
            l[i] = r[i] = in[pos + i];
        const double* ins[2] = { l.data(), r.data() };
        double* outs[2] = { ol.data(), orr.data() };
        ysfx_process_double(fx, ins, outs, 2, 2, m);
        for (uint32_t i = 0; i < m; ++i)
            out[pos + i] = ol[i];
        ti.time_position += double(m) / sr;
        ti.beat_position += double(m) / sr * 2.0;
    }
    return out;
}

static std::vector<double> runNative(double sr, const std::vector<double>& in, const std::vector<std::pair<int, double>>& sl,
                                     const std::vector<Note>& notes)
{
    float v[nullglitch::kNumSliders];
    for (uint32_t i = 0; i < nullglitch::kNumSliders; ++i)
        v[i] = nullglitch::kSliders[i].def;
    for (const auto& s : sl)
        v[s.first - 1] = float(s.second);
    nullglitch::GlitchProcessor dsp;
    dsp.setSampleRate(sr);
    dsp.setParams(nullglitch::paramsFrom([&v](uint32_t i) { return v[i]; }));
    std::vector<double> out(in.size()), r(kBlock), ol(kBlock), orr(kBlock);
    for (size_t pos = 0; pos < in.size(); pos += kBlock)
    {
        const uint32_t m = uint32_t(std::min<size_t>(kBlock, in.size() - pos));
        std::vector<nullglitch::MidiMsg> ev;
        for (const Note& nt : notes)
            for (int k = 0; k < 2; ++k)
            {
                const size_t at = size_t(std::lround((k == 0 ? nt.at : nt.at + nt.len) * sr));
                if (at >= pos && at < pos + m)
                    ev.push_back({ uint32_t(at - pos), uint8_t(k == 0 ? 0x90 : 0x80), uint8_t(nt.key), 127 });
            }
        std::stable_sort(ev.begin(), ev.end(), [](const nullglitch::MidiMsg& a, const nullglitch::MidiMsg& b) { return a.frame < b.frame; });
        dsp.process(in.data() + pos, in.data() + pos, ol.data(), orr.data(), m, 120.0, ev.data(), uint32_t(ev.size()));
        for (uint32_t i = 0; i < m; ++i)
            out[pos + i] = ol[i];
    }
    return out;
}

static double maxDiff(const std::vector<double>& a, const std::vector<double>& b)
{
    double d = a.size() == b.size() ? 0.0 : 1e9;
    for (size_t i = 0; i < std::min(a.size(), b.size()); ++i)
        d = std::max(d, std::fabs(a[i] - b[i]));
    return d;
}

// the level of the first difference (a crude high band) over [a, b) seconds, in dB
static double highDb(const std::vector<double>& x, double sr, double a, double b)
{
    double e = 0;
    size_t n = 0;
    for (size_t i = size_t(a * sr) + 1; i < size_t(b * sr) && i < x.size(); ++i, ++n)
    {
        const double d = x[i] - x[i - 1];
        e += d * d;
    }
    return 10 * std::log10(e / double(std::max<size_t>(1, n)) + 1e-30);
}

static int crossings(const std::vector<double>& x, double sr, double a, double b)
{
    int c = 0;
    for (size_t i = size_t(a * sr) + 1; i < size_t(b * sr) && i < x.size(); ++i)
        if ((x[i - 1] < 0) != (x[i] < 0))
            ++c;
    return c;
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf(stderr, "usage: glitch_notes_test <DATA/Effects/null_jsfx> [old glitch_fx.jsfx]\n");
        return 2;
    }
    const std::string dir = argv[1];
    const std::string plain = dir + "/glitch_fx.jsfx", gfx = dir + "/gfx/glitch_fx_gfx.jsfx";
    const std::vector<std::pair<int, double>> midi = { { 15, 1 }, { 14, 100 }, { 20, 500 }, { 21, 3 } };

    for (double sr : { 44100.0, 48000.0 })
    {
        const size_t n = size_t(2.0 * sr);
        const std::vector<double> noise = input(0, sr, n), tone = input(1, sr, n);
        char what[200];
        ysfx_t* fx;

        // Filter Sweep on noise: held 0.2 .. 1.6 s, Sweep Time 0.5 s
        fx = load(plain, sr);
        if (!fx)
            return 1;
        std::vector<double> sw = runJsfx(fx, sr, noise, midi, { { 0.2, 1.4, 66 } });
        ysfx_free(fx);
        const double open = highDb(sw, sr, 0.05, 0.18), shut = highDb(sw, sr, 0.9, 1.5), after = highDb(sw, sr, 1.7, 1.95);
        std::snprintf(what, sizeof what, "%.0f Hz, F#3 Filter Sweep: highs %.1f dB before, %.1f dB closed, %.1f dB after", sr, open, shut, after);
        check(open - shut > 20 && std::fabs(after - open) < 1, what);

        // Crush, 3 bits: values on the grid of 1/4, held cr_n samples
        fx = load(plain, sr);
        std::vector<double> cr = runJsfx(fx, sr, noise, midi, { { 0.2, 1.0, 67 } });
        ysfx_free(fx);
        const int hold = std::max(1, int(std::floor(sr / 11025.0)));
        bool grid = true;
        for (size_t i = size_t(0.3 * sr); i < size_t(1.1 * sr); ++i)
            grid = grid && std::fabs(cr[i] * 4 - std::round(cr[i] * 4)) < 1e-6; // the dry part has faded to 1e-9
        int runs = 0, maxRun = 0, run = 1;
        for (size_t i = size_t(0.3 * sr) + 1; i < size_t(1.1 * sr); ++i)
        {
            if (std::fabs(cr[i] - cr[i - 1]) < 1e-6)
                ++run;
            else
            {
                maxRun = std::max(maxRun, run);
                run = 1;
                ++runs;
            }
        }
        std::snprintf(what, sizeof what, "%.0f Hz, G3 Crush 3 bits: on the 1/4 grid, values held up to %d samples (hold %d)", sr, maxRun, hold);
        check(grid && runs > 0 && maxRun >= hold, what);

        // Half Speed on the tone: an octave down
        fx = load(plain, sr);
        std::vector<double> hs = runJsfx(fx, sr, tone, midi, { { 0.2, 1.2, 68 } });
        ysfx_free(fx);
        const int c0 = crossings(tone, sr, 0.5, 1.3), c1 = crossings(hs, sr, 0.5, 1.3);
        std::snprintf(what, sizeof what, "%.0f Hz, G#3 Half Speed: %d zero crossings for %d of the input", sr, c1, c0);
        check(std::abs(2 * c1 - c0) <= 4 && maxDiff(std::vector<double>(hs.begin() + long(1.5 * sr), hs.end()),
                                                    std::vector<double>(tone.begin() + long(1.5 * sr), tone.end())) < 0.05,
              what);

        // GFX = plain (0) and native within 1e-5, alone and with C3 Stutter
        const std::vector<std::vector<Note>> phrases = {
            { { 0.2, 1.4, 66 } }, { { 0.2, 1.0, 67 } }, { { 0.2, 1.2, 68 } },
            { { 0.1, 1.5, 60 }, { 0.4, 0.8, 66 }, { 0.6, 0.5, 67 }, { 0.9, 0.4, 68 } },
            { { 0.1, 0.6, 68 }, { 0.3, 1.0, 62 }, { 0.5, 1.2, 67 } } };
        int k = 0;
        for (const auto& ph : phrases)
        {
            for (const auto* in : { &noise, &tone })
            {
                ysfx_t* a = load(plain, sr);
                ysfx_t* g = load(gfx, sr);
                const std::vector<double> pa = runJsfx(a, sr, *in, midi, ph), pg = runJsfx(g, sr, *in, midi, ph);
                const std::vector<double> pn = runNative(sr, *in, midi, ph);
                ysfx_free(a);
                ysfx_free(g);
                const double dg = maxDiff(pa, pg), dn = maxDiff(pa, pn);
                std::snprintf(what, sizeof what, "%.0f Hz, phrase %d (%s): GFX = plain (%.3g), native within 1e-5 (%.3g)", sr, k,
                              in == &noise ? "noise" : "tone", dg, dn);
                check(dg == 0 && dn <= 1e-5, what);
            }
            ++k;
        }

        // Auto and the notes C3..F3 as before
        if (argc > 2)
        {
            const std::vector<std::vector<std::pair<int, double>>> settings = {
                {}, { { 5, 1 }, { 7, 1 }, { 6, 7 }, { 9, 1 }, { 8, 50 }, { 11, 1 }, { 13, 1 } }, { { 15, 1 }, { 14, 100 } } };
            for (size_t s = 0; s < settings.size(); ++s)
            {
                ysfx_t* a = load(plain, sr);
                ysfx_t* o = load(argv[2], sr);
                const std::vector<Note> ph = { { 0.1, 0.5, 60 }, { 0.3, 0.6, 61 }, { 0.5, 0.4, 62 }, { 0.8, 0.5, 63 }, { 1.0, 0.5, 64 }, { 1.3, 0.4, 65 } };
                const double d = maxDiff(runJsfx(a, sr, noise, settings[s], ph), runJsfx(o, sr, noise, settings[s], ph));
                ysfx_free(a);
                ysfx_free(o);
                std::snprintf(what, sizeof what, "%.0f Hz, setting %zu sounds as before (%.3g)", sr, s, d);
                check(d == 0, what);
            }
        }
    }
    std::printf("glitch_notes_test: %d failed\n", g_fail);
    return g_fail ? 1 : 0;
}
