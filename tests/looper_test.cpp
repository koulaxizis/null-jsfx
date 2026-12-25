// NULL JSFX - checks Looper: recording, overdub, playback, bars, MIDI and the transport.
// SPDX-License-Identifier: MIT
//
// usage: looper_test <dir with looper.jsfx and gfx/>
//
// The input is stereo noise (left) and a 220 Hz sine with noise (right). Mode changes at block
// boundaries (the slider) or at a sample inside a block (MIDI Control), at 44.1, 48 and 96 kHz:
//   - Free: Record, then Play: the output (Dry off) is the recorded audio, pass after pass, with
//     the Fade window at both ends; Stop silences it, Play starts it from the beginning again;
//   - Overdub with Feedback 50: after one pass the loop is half the old loop plus the new input;
//   - Reverse plays the recorded audio backwards, Double speed every second sample;
//   - 1 Bar at 120 BPM is 2 s in 4/4 and 1.5 s in 6/8; a bar loop left before its first pass
//     ends plays silence for the rest;
//   - Clear empties the loop; Dry Level -60 is silence, 0 the input;
//   - MIDI Control: C1 and E1 start and close a loop at their samples; with MIDI Control off
//     the notes do nothing; every MIDI message passes through;
//   - a transport start keeps the loop and plays it from the beginning; a new sample rate
//     empties it;
//   - the GFX version gives the same output (tolerance 0), and the native DSP
//     (native/plugins/looper) the same within 1e-9, over one long scenario with all of the above.
// Exit code 0 when every check passes.
//
// build: g++ -O2 -std=c++17 -I <ysfx>/include -I native/plugins/looper tests/looper_test.cpp
//            libysfx.a -lpthread -ldl

#include <ysfx.h>

#include "LooperDSP.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

static int g_fail = 0;

static void check(bool ok, const std::string& what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok)
        ++g_fail;
}

static constexpr uint32_t kBlock = 512;

// ---- the input --------------------------------------------------------------------------------

struct Signal {
    std::vector<double> l, r;
};

static Signal makeInput(double sr, size_t n)
{
    Signal s;
    s.l.resize(n);
    s.r.resize(n);
    uint32_t seed = 4242;
    for (size_t i = 0; i < n; ++i)
    {
        seed = seed * 1664525u + 1013904223u;
        const double w = (double(seed >> 8) / 16777216.0) * 2.0 - 1.0;
        s.l[i] = 0.3 * w;
        s.r[i] = 0.25 * std::sin(2 * 3.141592653589793 * 220.0 * i / sr) + 0.05 * w;
    }
    return s;
}

// ---- a scenario -------------------------------------------------------------------------------

// at sample `at`: set slider (1..9) to v; or (slider 0) a MIDI note-on of `note`; or (slider -1)
// the transport: v = 1 playing, 0 stopped
struct Ev {
    size_t at;
    int slider;
    double v;
    int note = 0;
};

struct Scenario {
    double sr = 48000;
    size_t frames = 0;
    double tempo = 120;
    uint32_t num = 4, denom = 4;
    std::vector<double> init; // slider values at load (9), defaults when empty
    std::vector<Ev> ev;
};

struct Out {
    std::vector<double> l, r;
    std::vector<uint8_t> midi; // the MIDI that came out: offset, status, data1, data2 per message
    double len = -1;           // the loop's length at the end (JSFX: var len)
};

static const double kDefaults[9] = { 0, 0, 100, 0, 0, 0, 1, 5, 0 };

static ysfx_t* load(const std::string& path, double sr)
{
    ysfx_config_t* cfg = ysfx_config_new();
    ysfx_guess_file_roots(cfg, path.c_str());
    ysfx_t* fx = ysfx_new(cfg);
    ysfx_config_free(cfg);
    if (!ysfx_load_file(fx, path.c_str(), 0) || !ysfx_compile(fx, ysfx_compile_no_gfx))
    {
        std::printf("FAIL cannot load %s\n", path.c_str());
        ++g_fail;
        ysfx_free(fx);
        return nullptr;
    }
    ysfx_set_sample_rate(fx, sr);
    ysfx_set_block_size(fx, kBlock);
    ysfx_init(fx);
    return fx;
}

// the events of sample range [a, b): sliders and transport only at a (block boundaries)
static Out runJsfx(const std::string& path, const Scenario& sc, const Signal& in)
{
    Out o;
    ysfx_t* fx = load(path, sc.sr);
    if (!fx)
        return o;
    for (int i = 0; i < 9; ++i)
        ysfx_slider_set_value(fx, uint32_t(i), sc.init.empty() ? kDefaults[i] : sc.init[i]);
    o.l.resize(sc.frames);
    o.r.resize(sc.frames);
    bool playing = false;
    std::vector<double> a(kBlock), b(kBlock), c(kBlock), d(kBlock);
    for (size_t n = 0; n < sc.frames; n += kBlock)
    {
        const uint32_t len = uint32_t(std::min<size_t>(kBlock, sc.frames - n));
        for (const Ev& e : sc.ev)
        {
            if (e.at < n || e.at >= n + len)
                continue;
            if (e.slider > 0 && e.at == n)
                ysfx_slider_set_value(fx, uint32_t(e.slider - 1), e.v);
            else if (e.slider < 0 && e.at == n)
                playing = e.v >= 0.5;
            else if (e.slider == 0)
            {
                uint8_t msg[3] = { 0x90, uint8_t(e.note), 100 };
                ysfx_midi_event_t me = { 0, uint32_t(e.at - n), 3, msg };
                ysfx_send_midi(fx, &me);
            }
        }
        ysfx_time_info_t ti = { sc.tempo, playing ? (uint32_t)ysfx_playback_playing : 0u, n / sc.sr,
                                n / sc.sr * sc.tempo / 60, { sc.num, sc.denom } };
        ysfx_set_time_info(fx, &ti);
        for (uint32_t i = 0; i < len; ++i)
        {
            a[i] = in.l[n + i];
            b[i] = in.r[n + i];
        }
        const double* ins[2] = { a.data(), b.data() };
        double* outs[2] = { c.data(), d.data() };
        ysfx_process_double(fx, ins, outs, 2, 2, len);
        for (uint32_t i = 0; i < len; ++i)
        {
            o.l[n + i] = c[i];
            o.r[n + i] = d[i];
        }
        ysfx_midi_event_t me;
        while (ysfx_receive_midi(fx, &me))
        {
            o.midi.push_back(uint8_t(me.offset & 255));
            o.midi.insert(o.midi.end(), me.data, me.data + me.size);
        }
    }
    if (ysfx_real* v = ysfx_find_var(fx, "len"))
        o.len = *v;
    ysfx_free(fx);
    return o;
}

// the native DSP as the plugin drives it: parameters before the block, REAPER's reset at a
// transport start
static Out runNative(const Scenario& sc, const Signal& in)
{
    Out o;
    nulllooper::Looper dsp;
    dsp.setSampleRate(sc.sr);
    double s[9];
    for (int i = 0; i < 9; ++i)
        s[i] = sc.init.empty() ? kDefaults[i] : sc.init[i];
    auto params = [&]() {
        nulllooper::Params p;
        p.mode = s[0]; p.length = s[1]; p.feedback = s[2]; p.loopDb = s[3]; p.dryDb = s[4];
        p.reverse = s[5]; p.speed = s[6]; p.fadeMs = s[7]; p.midi = s[8];
        return p;
    };
    dsp.setTime(sc.tempo, sc.num, sc.denom);
    dsp.setParams(params());
    o.l.resize(sc.frames);
    o.r.resize(sc.frames);
    bool playing = false;
    for (size_t n = 0; n < sc.frames; n += kBlock)
    {
        const uint32_t len = uint32_t(std::min<size_t>(kBlock, sc.frames - n));
        std::vector<nulllooper::MidiMsg> midi;
        bool changed = false;
        for (const Ev& e : sc.ev)
        {
            if (e.at < n || e.at >= n + len)
                continue;
            if (e.slider > 0 && e.at == n)
            {
                s[e.slider - 1] = e.v;
                changed = true;
            }
            else if (e.slider < 0 && e.at == n)
            {
                const bool p = e.v >= 0.5;
                if (p && !playing)
                    dsp.reset();
                playing = p;
            }
            else if (e.slider == 0)
                midi.push_back({ uint32_t(e.at - n), 0x90, uint8_t(e.note), 100 });
        }
        if (changed)
            dsp.setParams(params());
        dsp.process(in.l.data() + n, in.r.data() + n, o.l.data() + n, o.r.data() + n, len,
                    midi.data(), uint32_t(midi.size()));
    }
    o.len = dsp.length();
    return o;
}

static double maxDiff(const Out& a, const Out& b)
{
    if (a.l.size() != b.l.size() || a.l.empty())
        return 1e9;
    double m = 0;
    for (size_t i = 0; i < a.l.size(); ++i)
        m = std::max(m, std::max(std::fabs(a.l[i] - b.l[i]), std::fabs(a.r[i] - b.r[i])));
    return m;
}

// the fade window at loop position k of a loop of length L (Fade in samples)
static double fadeAt(size_t k, size_t L, double fadeN)
{
    if (fadeN <= 0)
        return 1;
    return std::min(1.0, std::min(double(k) + 1, double(L) - double(k)) / fadeN);
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf(stderr, "usage: looper_test <dir with looper.jsfx>\n");
        return 2;
    }
    const std::string dir = argv[1];
    const std::string plain = dir + "/looper.jsfx", gfx = dir + "/gfx/looper_gfx.jsfx";

    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        const std::string at = " (" + std::to_string(int(sr)) + " Hz)";
        const size_t b = kBlock;
        const double fadeN = std::floor(5 * sr / 1000);

        // ---- Free: Record, Play, Stop, Play; Dry off --------------------------------------------
        {
            Scenario sc;
            sc.sr = sr;
            const size_t r0 = 40 * b, r1 = r0 + 100 * b; // record 100 blocks
            const size_t L = r1 - r0, stop = r1 + 2 * L + 37 * b, again = stop + 10 * b;
            sc.frames = again + L + 4 * b;
            sc.ev = { { 0, 5, -60 }, { r0, 1, 1 }, { r1, 1, 3 }, { stop, 1, 0 }, { again, 1, 3 } };
            const Signal in = makeInput(sr, sc.frames);
            const Out o = runJsfx(plain, sc, in);
            check(o.len == double(L), "Free Record then Play: the loop is as long as the recording" + at);
            double e = 0, silent = 0;
            for (size_t k = 0; k < r1; ++k)
                silent = std::max(silent, std::fabs(o.l[k]) + std::fabs(o.r[k]));
            for (size_t k = 0; k < 2 * L; ++k)
            {
                const size_t p = k % L;
                const double g = fadeAt(p, L, fadeN);
                e = std::max(e, std::fabs(o.l[r1 + k] - in.l[r0 + p] * g));
                e = std::max(e, std::fabs(o.r[r1 + k] - in.r[r0 + p] * g));
            }
            check(silent == 0, "Record with Dry off is silent" + at);
            check(e < 1e-12, "Play: two passes of the recorded audio with the fades (" + std::to_string(e) + ")" + at);
            double s2 = 0, e2 = 0;
            for (size_t k = stop; k < again; ++k)
                s2 = std::max(s2, std::fabs(o.l[k]) + std::fabs(o.r[k]));
            for (size_t k = 0; k < L; ++k)
                e2 = std::max(e2, std::fabs(o.l[again + k] - in.l[r0 + k] * fadeAt(k, L, fadeN)));
            check(s2 == 0, "Stop is silent" + at);
            check(e2 < 1e-12, "Play after Stop starts from the beginning" + at);

            // the same with Dry 0: the input on top
            Scenario sd = sc;
            sd.ev[0].v = 0;
            const Out od = runJsfx(plain, sd, in);
            double ed = 0;
            for (size_t k = 0; k < sc.frames; ++k)
                ed = std::max(ed, std::fabs((od.l[k] - o.l[k]) - in.l[k]));
            check(ed < 1e-12, "Dry Level 0 adds the input" + at);
        }

        // ---- Overdub with Feedback 50 -----------------------------------------------------------
        {
            Scenario sc;
            sc.sr = sr;
            const size_t r0 = 10 * b, r1 = r0 + 64 * b, L = r1 - r0;
            const size_t dub = r1 + L, play = dub + L;
            sc.frames = play + L;
            sc.ev = { { 0, 5, -60 }, { 0, 3, 50 }, { r0, 1, 1 }, { r1, 1, 3 }, { dub, 1, 2 }, { play, 1, 3 } };
            const Signal in = makeInput(sr, sc.frames);
            const Out o = runJsfx(plain, sc, in);
            // the overdub pass starts at loop position (dub - r1) % L = 0
            double e = 0;
            for (size_t k = 0; k < L; ++k)
            {
                const double g = fadeAt(k, L, fadeN);
                const double want = (in.l[r0 + k] * 0.5 + in.l[dub + k]) * g;
                e = std::max(e, std::fabs(o.l[play + k] - want));
            }
            check(e < 1e-12, "Overdub, Feedback 50: half the old loop plus the new input" + at);
        }

        // ---- Reverse and Double ----------------------------------------------------------------
        {
            Scenario sc;
            sc.sr = sr;
            const size_t r0 = 10 * b, r1 = r0 + 64 * b, L = r1 - r0;
            sc.frames = r1 + L;
            sc.ev = { { 0, 5, -60 }, { 0, 6, 1 }, { 0, 8, 0 }, { r0, 1, 1 }, { r1, 1, 3 } };
            const Signal in = makeInput(sr, sc.frames);
            const Out o = runJsfx(plain, sc, in);
            double e = 0;
            for (size_t k = 0; k < L; ++k)
                e = std::max(e, std::fabs(o.l[r1 + k] - in.l[r0 + (L - 1 - k)]));
            check(e < 1e-12, "Reverse plays the loop backwards" + at);
            Scenario sd = sc;
            sd.ev[1] = { 0, 7, 2 };
            const Out od = runJsfx(plain, sd, in);
            double e2 = 0;
            for (size_t k = 0; k < L / 2; ++k)
                e2 = std::max(e2, std::fabs(od.l[r1 + k] - in.l[r0 + 2 * k]));
            check(e2 < 1e-12, "Double speed plays every second sample" + at);
        }

        // ---- bar lengths and Clear --------------------------------------------------------------
        {
            Scenario sc;
            sc.sr = sr;
            const size_t r0 = 8 * b;
            sc.frames = r0 + size_t(sr * 1.2);
            sc.ev = { { 0, 2, 1 }, { r0, 1, 1 } };
            const Signal in = makeInput(sr, sc.frames);
            check(runJsfx(plain, sc, in).len == std::floor(2 * sr + 0.5), "1 Bar at 120 BPM in 4/4 is 2 s" + at);
            Scenario s68 = sc;
            s68.num = 6;
            s68.denom = 8;
            check(runJsfx(plain, s68, in).len == std::floor(1.5 * sr + 0.5), "1 Bar at 120 BPM in 6/8 is 1.5 s" + at);
            // left after 1.2 s of 2: the rest of the bar plays silence
            Scenario sp = sc;
            const size_t leave = r0 + (size_t(sr * 1.2) / b) * b - 4 * b;
            sp.frames = leave + size_t(2 * sr) + b;
            sp.ev = { { 0, 5, -60 }, { 0, 8, 0 }, { 0, 2, 1 }, { r0, 1, 1 }, { leave, 1, 3 } };
            const Signal in2 = makeInput(sr, sp.frames);
            const Out op = runJsfx(plain, sp, in2);
            const size_t rec = leave - r0, L = size_t(std::floor(2 * sr + 0.5));
            double e = 0, tail = 0;
            for (size_t k = 0; k < rec; ++k)
                e = std::max(e, std::fabs(op.l[leave + k] - in2.l[r0 + k]));
            for (size_t k = rec; k < L && leave + k < sp.frames; ++k)
                tail = std::max(tail, std::fabs(op.l[leave + k]));
            check(e < 1e-12 && tail == 0, "a bar loop left early plays what was recorded, then silence" + at);
            Scenario sc2 = sp;
            sc2.ev.push_back({ leave + 20 * b, 1, 4 });
            const Out oc = runJsfx(plain, sc2, in2);
            double after = 0;
            for (size_t k = leave + 20 * b; k < sc2.frames; ++k)
                after = std::max(after, std::fabs(oc.l[k]) + std::fabs(oc.r[k]));
            check(after == 0 && oc.len == 0, "Clear empties the loop" + at);
        }

        // ---- MIDI Control -----------------------------------------------------------------------
        {
            Scenario sc;
            sc.sr = sr;
            const size_t r0 = 10 * b + 100, r1 = 70 * b + 300, L = r1 - r0;
            sc.frames = r1 + L + b;
            sc.ev = { { 0, 5, -60 }, { 0, 8, 0 }, { 0, 9, 1 }, { r0, 0, 0, 36 }, { r1, 0, 0, 40 } };
            const Signal in = makeInput(sr, sc.frames);
            const Out o = runJsfx(plain, sc, in);
            double e = 0;
            for (size_t k = 0; k < L; ++k)
                e = std::max(e, std::fabs(o.l[r1 + k] - in.l[r0 + k]));
            check(o.len == double(L) && e < 1e-12, "MIDI C1 and E1 record and close a loop at their samples" + at);
            check(o.midi.size() == 8, "every MIDI message passes through" + at);
            Scenario so = sc;
            so.ev[2].v = 0;
            check(runJsfx(plain, so, in).len == 0, "MIDI Control Off: the notes do nothing" + at);
        }

        // ---- the transport ---------------------------------------------------------------------
        {
            Scenario sc;
            sc.sr = sr;
            const size_t r0 = 10 * b, r1 = 50 * b, L = r1 - r0, play = r1 + 13 * b;
            sc.frames = play + L;
            sc.ev = { { 0, 5, -60 }, { 0, 8, 0 }, { r0, 1, 1 }, { r1, 1, 3 }, { play, -1, 1 } };
            const Signal in = makeInput(sr, sc.frames);
            const Out o = runJsfx(plain, sc, in);
            double e = 0;
            for (size_t k = 0; k < L; ++k)
                e = std::max(e, std::fabs(o.l[play + k] - in.l[r0 + k]));
            check(o.len == double(L) && e < 1e-12, "a transport start keeps the loop and plays it from the start" + at);
        }

        // ---- one long scenario: plain, GFX and native -------------------------------------------
        {
            Scenario sc;
            sc.sr = sr;
            sc.tempo = 97;
            sc.frames = size_t(sr * 30);
            auto t = [&](double s) { return (size_t(s * sr) / b) * b; };
            sc.ev = {
                { t(0.5), 1, 1 }, { t(2.2), 1, 2 }, { t(3.1), 3, 70 }, { t(4.0), 1, 3 }, { t(4.6), 6, 1 },
                { t(5.3), 7, 0 }, { t(6.1), 1, 2 }, { t(6.9), 7, 1 }, { t(7.4), 6, 0 }, { t(7.9), 1, 2 },
                { t(8.8), 4, -6.5 }, { t(9.2), 5, -12.3 }, { t(9.9), 1, 0 }, { t(10.4), 1, 3 }, { t(11.0), -1, 1 },
                { t(12.0), 2, 2 }, { t(12.5), 1, 1 }, { t(13.7), 7, 2 }, { t(14.2), 1, 3 }, { t(15.5), 8, 0 },
                { t(16.0), 1, 4 }, { t(16.5), 9, 1 }, { t(16.5) + 77, 0, 0, 36 }, { t(18.0) + 401, 0, 0, 38 },
                { t(19.3) + 5, 0, 0, 40 }, { t(20.0), -1, 0 }, { t(20.8), -1, 1 }, { t(21.0) + 9, 0, 0, 41 },
                { t(21.5) + 100, 0, 0, 40 }, { t(22.0) + 3, 0, 0, 43 }, { t(22.6), 2, 4 }, { t(22.6) + 17, 0, 0, 38 },
                { t(25.0), 8, 50 }, { t(25.5) + 200, 0, 0, 40 }, { t(27.0), 7, 0 }, { t(28.0), 1, 2 },
            };
            const Signal in = makeInput(sr, sc.frames);
            const Out p = runJsfx(plain, sc, in);
            const Out g = runJsfx(gfx, sc, in);
            const Out nat = runNative(sc, in);
            check(maxDiff(p, g) == 0, "GFX = plain JSFX over the long scenario" + at);
            const double dn = maxDiff(p, nat);
            check(dn < 1e-9, "native DSP = JSFX over the long scenario (" + std::to_string(dn) + ")" + at);
            double energy = 0;
            for (size_t k = 0; k < sc.frames; ++k)
                energy += p.l[k] * p.l[k];
            check(energy > 1 && std::isfinite(energy), "the long scenario makes sound and stays finite" + at);
        }
    }

    // a new sample rate empties the loop (the native DSP; the JSFX's null_init)
    {
        nulllooper::Looper dsp;
        dsp.setSampleRate(48000);
        nulllooper::Params p;
        p.mode = 1;
        dsp.setParams(p);
        std::vector<double> x(4800, 0.1), y(4800);
        dsp.process(x.data(), x.data(), y.data(), y.data(), 4800, nullptr, 0);
        p.mode = 3;
        dsp.setParams(p);
        dsp.reset();
        const bool kept = dsp.length() == 4800;
        dsp.setSampleRate(44100);
        check(kept && dsp.length() == 0, "native: reset() keeps the loop, a new sample rate empties it");
    }

    std::printf("%s\n", g_fail ? "looper_test: FAILED" : "looper_test: all checks passed");
    return g_fail ? 1 : 0;
}
