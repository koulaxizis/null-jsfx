// NULL JSFX - Harmonizer: Latency and Stabilizer (4.9, issue #446).
// SPDX-License-Identifier: MIT
//
// usage: harmonizer_latency_test <DATA/Effects/null_jsfx>
//
// Plays voice-like tones (a harmonic-rich tone with vibrato and a little pitch jitter) through
// Harmonizer and checks at 44.1 and 48 kHz:
//   - Formant Preserve: the voices start later the higher Latency is, near the delay the JSFX
//     states (Tiny about 9 ms .. High about 39 ms);
//   - Mode MIDI, a 110 Hz voice and the note A3 held: High tracks it (the voice sings 220 Hz),
//     Tiny (350 Hz and up) does not, so the voice is not at 220 Hz there;
//   - Stabilizer 100 % changes the MIDI voice of a jittery input, and the output stays finite;
//   - a Latency change while playing: the voices fade out and in, with no step larger than the
//     steady signal's own;
//   - the GFX JSFX plays every phrase exactly as the plain JSFX (0), and the native DSP
//     (HarmonizerDSP.hpp) within 1e-5, Latency changes included.
// Exit code 0 when every check passes.
//
// build: g++ -O2 -std=c++17 -I <ysfx>/include -I native/common -I native/plugins/harmonizer
//        tests/harmonizer_latency_test.cpp libysfx.a -lpthread -ldl

#include <ysfx.h>

#include "HarmonizerDSP.hpp"
#include "HarmonizerSliders.hpp"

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

// a slider change at a time (1-based slider, value)
struct Change {
    double at;
    int slider;
    double value;
};

// a voice-like tone: silence until start, then f0 with five harmonics, 5.5 Hz vibrato of
// +-vib cents and a random pitch step of +-jit cents every 10 ms (Park-Miller)
static std::vector<double> tone(double sr, size_t n, double f0, double start, double vib, double jit)
{
    std::vector<double> x(n, 0.0);
    double ph = 0.0, seed = 4711.0, j = 0.0;
    const size_t step = size_t(sr * 0.01);
    for (size_t i = 0; i < n; ++i)
    {
        const double t = double(i) / sr;
        if (t < start)
            continue;
        if (i % step == 0)
        {
            seed = std::fmod(seed * 16807.0, 2147483647.0);
            j = jit * (seed / 2147483647.0 * 2.0 - 1.0);
        }
        const double cents = vib * std::sin(2 * M_PI * 5.5 * t) + j;
        ph += f0 * std::pow(2.0, cents / 1200.0) / sr;
        ph -= std::floor(ph);
        double s = 0.0;
        for (int h = 1; h <= 5; ++h)
            s += std::sin(2 * M_PI * h * ph) / h;
        x[i] = 0.3 * s;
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
    return fx;
}

// the phrase through a JSFX: sliders set before @init, notes and slider changes on the way;
// left and right out, one after the other
static std::vector<double> runJsfx(const std::string& path, double sr, const std::vector<double>& in,
                                   const std::vector<std::pair<int, double>>& sl, const std::vector<Note>& notes,
                                   const std::vector<Change>& ch)
{
    ysfx_t* fx = load(path, sr);
    if (!fx)
        return {};
    for (const auto& s : sl)
        ysfx_slider_set_value(fx, uint32_t(s.first - 1), s.second);
    ysfx_init(fx);
    ysfx_time_info_t ti {};
    ti.tempo = 120;
    ti.playback_state = ysfx_playback_playing;
    ti.time_signature[0] = 4;
    ti.time_signature[1] = 4;
    std::vector<double> out(in.size() * 2), l(kBlock), r(kBlock), ol(kBlock), orr(kBlock);
    for (size_t pos = 0; pos < in.size(); pos += kBlock)
    {
        const uint32_t m = uint32_t(std::min<size_t>(kBlock, in.size() - pos));
        for (const Change& c : ch)
        {
            const size_t at = size_t(std::lround(c.at * sr));
            if (at >= pos && at < pos + m)
                ysfx_slider_set_value(fx, uint32_t(c.slider - 1), c.value);
        }
        ysfx_set_time_info(fx, &ti);
        for (const Note& nt : notes)
            for (int k = 0; k < 2; ++k)
            {
                const size_t at = size_t(std::lround((k == 0 ? nt.at : nt.at + nt.len) * sr));
                if (at >= pos && at < pos + m)
                {
                    const uint8_t msg[3] = { uint8_t(k == 0 ? 0x90 : 0x80), uint8_t(nt.key), 100 };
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
        {
            out[pos + i] = ol[i];
            out[in.size() + pos + i] = orr[i];
        }
        ti.time_position += double(m) / sr;
        ti.beat_position += double(m) / sr * 2.0;
    }
    ysfx_free(fx);
    return out;
}

// the same through the native DSP: a slider change applies at its block, as the host does
static std::vector<double> runNative(double sr, const std::vector<double>& in, const std::vector<std::pair<int, double>>& sl,
                                     const std::vector<Note>& notes, const std::vector<Change>& ch)
{
    double v[nullharmonizer::kNumSliders];
    for (uint32_t i = 0; i < nullharmonizer::kNumSliders; ++i)
        v[i] = nullharmonizer::kSliders[i].def;
    for (const auto& s : sl)
        v[s.first - 1] = s.second;
    nullharmonizer::HarmonizerProcessor dsp;
    dsp.setSampleRate(sr);
    dsp.setParams(v);
    std::vector<double> out(in.size() * 2);
    for (size_t pos = 0; pos < in.size(); pos += kBlock)
    {
        const size_t m = std::min<size_t>(kBlock, in.size() - pos);
        bool changed = false;
        for (const Change& c : ch)
        {
            const size_t at = size_t(std::lround(c.at * sr));
            if (at >= pos && at < pos + m)
            {
                v[c.slider - 1] = c.value;
                changed = true;
            }
        }
        if (changed)
            dsp.setParams(v);
        for (size_t i = 0; i < m; ++i)
        {
            for (const Note& nt : notes)
                for (int k = 0; k < 2; ++k)
                {
                    const size_t at = size_t(std::lround((k == 0 ? nt.at : nt.at + nt.len) * sr));
                    if (at == pos + i)
                        dsp.midi(uint8_t(k == 0 ? 0x90 : 0x80), uint8_t(nt.key), 100);
                }
            double l = in[pos + i], r = in[pos + i];
            dsp.processSample(l, r);
            out[pos + i] = l;
            out[in.size() + pos + i] = r;
        }
    }
    return out;
}

static double maxDiff(const std::vector<double>& a, const std::vector<double>& b)
{
    if (a.size() != b.size() || a.empty())
        return 1e9;
    double d = 0.0;
    for (size_t i = 0; i < a.size(); ++i)
        d = std::max(d, std::fabs(a[i] - b[i]));
    return d;
}

// pitch of the left channel between t0 and t1 seconds: the first lag whose normalised
// autocorrelation comes within 10 % of the best one (60 Hz to 1 kHz)
static double freq(const std::vector<double>& x, double sr, double t0, double t1)
{
    const size_t a = size_t(t0 * sr), b = std::min(size_t(t1 * sr), x.size() / 2);
    const size_t lo = size_t(sr / 1000.0), hi = size_t(sr / 60.0);
    if (b <= a + 2 * hi)
        return 0.0;
    const size_t n = b - a - hi;
    std::vector<double> r(hi + 2, 0.0);
    double best = 0.0;
    for (size_t l = lo; l <= hi + 1; ++l)
    {
        double s = 0.0, e0 = 0.0, e1 = 0.0;
        for (size_t i = 0; i < n; ++i)
        {
            s += x[a + i] * x[a + i + l];
            e0 += x[a + i] * x[a + i];
            e1 += x[a + i + l] * x[a + i + l];
        }
        r[l] = e0 > 0.0 && e1 > 0.0 ? s / std::sqrt(e0 * e1) : 0.0;
        best = std::max(best, r[l]);
    }
    for (size_t l = lo + 1; l <= hi; ++l)
        if (r[l] >= 0.9 * best && r[l] >= r[l - 1] && r[l] >= r[l + 1])
        {
            const double den = r[l - 1] - 2.0 * r[l] + r[l + 1];
            const double d = den < 0.0 ? 0.5 * (r[l - 1] - r[l + 1]) / den : 0.0;
            return sr / (double(l) + d);
        }
    return 0.0;
}

// the first sample of the left channel above thr
static size_t onset(const std::vector<double>& x, double thr)
{
    for (size_t i = 0; i < x.size() / 2; ++i)
        if (std::fabs(x[i]) > thr)
            return i;
    return x.size();
}

// the largest sample-to-sample step of the left channel between t0 and t1 seconds
static double maxStep(const std::vector<double>& x, double sr, double t0, double t1)
{
    const size_t a = size_t(t0 * sr) + 1, b = std::min(size_t(t1 * sr), x.size() / 2);
    double d = 0.0;
    for (size_t i = a; i < b; ++i)
        d = std::max(d, std::fabs(x[i] - x[i - 1]));
    return d;
}

static bool finite(const std::vector<double>& x)
{
    for (double v : x)
        if (!std::isfinite(v))
            return false;
    return !x.empty();
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf(stderr, "usage: %s <DATA/Effects/null_jsfx>\n", argv[0]);
        return 2;
    }
    const std::string dir = argv[1];
    const std::string plain = dir + "/harmonizer.jsfx", gfx = dir + "/gfx/harmonizer_gfx.jsfx";
    static const char* const kLat[] = { "Tiny", "Low", "Normal", "High" };

    for (double sr : { 44100.0, 48000.0 })
    {
        const std::string at = " at " + std::to_string(int(sr)) + " Hz";
        // every phrase is checked against the GFX JSFX (0) and the native DSP (1e-5)
        auto forms = [&](const std::string& what, const std::vector<double>& in, const std::vector<std::pair<int, double>>& sl,
                         const std::vector<Note>& notes, const std::vector<Change>& ch) {
            const std::vector<double> a = runJsfx(plain, sr, in, sl, notes, ch);
            const std::vector<double> g = runJsfx(gfx, sr, in, sl, notes, ch);
            const std::vector<double> n = runNative(sr, in, sl, notes, ch);
            check(finite(a), what + ": finite" + at);
            check(maxDiff(a, g) == 0.0, what + ": GFX = JSFX (0)" + at);
            const double d = maxDiff(a, n);
            check(d <= 1e-5, what + ": native = JSFX (" + std::to_string(d) + ")" + at);
            return a;
        };

        // 1. Formant Preserve: the voices come later the higher Latency is
        const size_t n1 = size_t(sr * 1.0);
        const std::vector<double> t440 = tone(sr, n1, 440.0, 0.3, 0.0, 0.0);
        size_t on[4];
        for (int li = 0; li < 4; ++li)
        {
            // Mix 100 (voices only), voice 1 at 0 semitones and 0 dB, voice 2 silent, no Delay
            const std::vector<double> y = forms(std::string("Formant onset ") + kLat[li], t440,
                                                { { 1, 0 }, { 3, 0 }, { 4, -48 }, { 5, 0 }, { 6, 0 }, { 7, 0 }, { 8, 100 }, { 12, 1 }, { 20, li } }, {}, {});
            on[li] = onset(y, 0.01);
            const size_t start = size_t(0.3 * sr);
            const double ms = on[li] > start ? double(on[li] - start) / sr * 1000.0 : -1.0;
            std::printf("     %s: voices from %.1f ms%s\n", kLat[li], ms, at.c_str());
        }
        check(on[0] < on[1] && on[1] < on[2] && on[2] < on[3], "Formant voices come later with each Latency step" + at);
        // the stated delays (9, 15, 24, 39 ms) less the first grain's half-length, within 5 ms
        static const double kMs[] = { 8.7, 14.9, 23.9, 38.8 }, kMinF[] = { 350.0, 200.0, 120.0, 70.0 };
        for (int li = 0; li < 4; ++li)
        {
            const double ms = (double(on[li]) - 0.3 * sr) / sr * 1000.0;
            const double lo = kMs[li] - 1000.0 / kMinF[li] - 5.0, hi = kMs[li] + 5.0;
            check(ms >= lo && ms <= hi, std::string("Formant delay of ") + kLat[li] + " near " + std::to_string(kMs[li]) + " ms" + at);
        }

        // 2. Mode MIDI, a 110 Hz voice, A3 (220 Hz) held: High tracks it, Tiny does not
        const size_t n2 = size_t(sr * 1.5);
        const std::vector<double> t110 = tone(sr, n2, 110.0, 0.0, 0.0, 0.0);
        const std::vector<Note> a3 = { { 0.05, 1.4, 57 } };
        double f[4];
        for (int li : { 0, 3 })
        {
            const std::vector<double> y = forms(std::string("MIDI 110 Hz voice ") + kLat[li], t110,
                                                { { 3, 0 }, { 5, 0 }, { 6, 0 }, { 7, 0 }, { 8, 100 }, { 9, 2 }, { 20, li } }, a3, {});
            f[li] = freq(y, sr, 0.8, 1.4);
            std::printf("     %s: MIDI voice at %.1f Hz%s\n", kLat[li], f[li], at.c_str());
        }
        check(std::fabs(f[3] - 220.0) < 4.0, "High tracks a 110 Hz voice (voice at 220 Hz)" + at);
        check(std::fabs(f[0] - 220.0) > 10.0, "Tiny does not track a 110 Hz voice" + at);

        // 3. Stabilizer on a jittery 440 Hz voice in Mode MIDI (A4 held), every Latency
        const size_t n3 = size_t(sr * 1.5);
        const std::vector<double> tj = tone(sr, n3, 440.0, 0.0, 25.0, 15.0);
        const std::vector<Note> a4 = { { 0.05, 1.4, 69 }, { 0.6, 0.7, 64 } };
        for (int li = 0; li < 4; ++li)
        {
            std::vector<double> y[3];
            int k = 0;
            for (double st : { 0.0, 40.0, 100.0 })
                y[k++] = forms(std::string("MIDI jittery voice ") + kLat[li] + " Stabilizer " + std::to_string(int(st)), tj,
                               { { 7, 60 }, { 8, 80 }, { 9, 2 }, { 12, li == 1 ? 1 : 0 }, { 20, li }, { 21, st } }, a4, {});
            check(maxDiff(y[0], y[2]) > 1e-3, std::string("Stabilizer 100 changes the voices at ") + kLat[li] + at);
        }

        // 4. Latency changes while playing (Formant Preserve and the two-tap shifter)
        const std::vector<Change> moves = { { 0.5, 20, 0 }, { 0.8, 20, 2 }, { 1.1, 20, 1 }, { 1.12, 20, 3 } };
        for (int fm : { 0, 1 })
        {
            const std::string what = std::string("Latency changes, Formant ") + (fm ? "On" : "Off");
            const std::vector<double> y = forms(what, tj, { { 8, 100 }, { 9, 2 }, { 12, fm } }, a4, moves);
            const double steady = maxStep(y, sr, 0.2, 0.49);
            const double moving = maxStep(y, sr, 0.49, 1.4);
            std::printf("     %s: largest step %.4f (steady %.4f)%s\n", what.c_str(), moving, steady, at.c_str());
            check(moving <= 1.5 * steady, what + ": no step beyond the steady signal's" + at);
        }
    }
    std::printf("%s\n", g_fail ? "harmonizer_latency_test: FAILED" : "harmonizer_latency_test: all passed");
    return g_fail ? 1 : 0;
}
