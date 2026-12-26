// NULL JSFX - Follow (beta) in Riff and Arpeggiator: a follow note moves the pattern within the
// scale (or dromos), from the keys below Split Key (Key) or from Follow Channel (Changes).
// SPDX-License-Identifier: MIT
//
// usage: follow_test <DATA/Effects/null_jsfx> [old riff.jsfx] [old arpeggiator.jsfx]
//
// Stopped at 120 bpm, at 44.1 and 96 kHz, it checks:
//   - Riff, Follow Key: C (72) held plays the riff; the follow notes E (52) and later G (55),
//     below Split Key 60, move every note by 2 and then 4 degrees of C major from the step after
//     them, and are neither passed on nor start the riff;
//   - Riff, Follow Changes: the notes on channel 2 move it the same way and are passed on, note-on
//     and note-off, message for message;
//   - Arpeggiator, Follow Key: the chord C E G (60 64 67) moves a degree up in C major with the
//     follow note D (50), and two semitones with Scale Chromatic; Follow Changes with Dromos
//     Hijaz on D moves it by the follow note's degree in Hijaz and passes the channel 2 notes on;
//   - in every case the GFX JSFX sends the same messages at the same samples as the plain JSFX,
//     and so does the native DSP (RiffDSP.hpp, ArpeggiatorDSP.hpp);
//   - with the older .jsfx files given, Follow Off (the default) sends exactly what they send,
//     with keys below Split Key and notes on channel 2 among the input.
// Exit code 0 when every check passes.
//
// build: g++ -O2 -std=c++17 -I <ysfx>/include -I native/plugins/riff -I native/plugins/arpeggiator
//            tests/follow_test.cpp libysfx.a -lpthread -ldl

#include <ysfx.h>

#include "ArpeggiatorDSP.hpp"
#include "RiffDSP.hpp"

#include <cmath>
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

struct Msg {
    uint32_t at;
    int a, b, c;
    bool operator==(const Msg& o) const { return at == o.at && a == o.a && b == o.b && c == o.c; }
};

struct Ev {
    double t; // seconds
    int a, b, c;
};

static ysfx_t* load(const std::string& path, double sr, const std::vector<double>& values)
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
    for (size_t i = 0; i < values.size(); ++i)
        if (ysfx_slider_exists(fx, uint32_t(i)))
            ysfx_slider_set_value(fx, uint32_t(i), values[i]);
    ysfx_init(fx);
    return fx;
}

static uint32_t at(double t, double sr) { return uint32_t(std::floor(t * sr)); }

static std::vector<Msg> runJsfx(const std::string& path, double sr, const std::vector<double>& values,
                                const std::vector<Ev>& evs, double secs)
{
    std::vector<Msg> out;
    ysfx_t* fx = load(path, sr, values);
    if (!fx)
        return out;
    const uint32_t n = uint32_t(sr * secs);
    std::vector<double> l(kBlock), r(kBlock), ol(kBlock), orr(kBlock);
    ysfx_time_info_t ti {};
    ti.tempo = 120.0;
    ti.playback_state = ysfx_playback_paused;
    ti.time_signature[0] = 4;
    ti.time_signature[1] = 4;
    for (uint32_t pos = 0; pos < n; pos += kBlock)
    {
        const uint32_t m = std::min<uint32_t>(kBlock, n - pos);
        ysfx_set_time_info(fx, &ti);
        for (const Ev& e : evs)
        {
            const uint32_t s = at(e.t, sr);
            if (s >= pos && s < pos + m)
            {
                const uint8_t d[3] = { uint8_t(e.a), uint8_t(e.b), uint8_t(e.c) };
                ysfx_midi_event_t ev { 0, s - pos, 3, d };
                ysfx_send_midi(fx, &ev);
            }
        }
        const double* ins[2] = { l.data(), r.data() };
        double* outs[2] = { ol.data(), orr.data() };
        ysfx_process_double(fx, ins, outs, 2, 2, m);
        ysfx_midi_event_t ev;
        while (ysfx_receive_midi(fx, &ev))
            if (ev.size == 3)
                out.push_back({ pos + ev.offset, ev.data[0], ev.data[1], ev.data[2] });
    }
    ysfx_free(fx);
    return out;
}

// ---- Riff --------------------------------------------------------------------------------------

// slider1..22 of riff.jsfx: C major, seed 1, density 75, 16 steps, 1/16, 1 octave, length 50, no
// lock, velocity range 30, accent 25, variation 50, no mutate, every 2, no legato, scale, no
// dromos, no edit, no rotate; Follow, Split Key 60, Follow Channel 2
static std::vector<double> riffValues(int fol)
{
    return { 0, 0, 1, 75, 16, 1, 1, 50, 0, 30, 25, 50, 0, 1, 0, 0, 0, 0, 0, double(fol), 60, 2 };
}

static std::vector<Msg> runRiffNative(double sr, int fol, const std::vector<Ev>& evs, double secs)
{
    nullriff::Params p;
    p.key = 0; p.scale = 0; p.seed = 1; p.dens = 0.75; p.steps = 16; p.rate = 1; p.octs = 1;
    p.nlen = 0.5; p.lock = 0; p.vrng = 0.3; p.acc = 0.25; p.vari = 0.5; p.mut = 0.0; p.mevery = 2;
    p.leg = false; p.chord = false; p.edit = false; p.rot = 0; p.fol = fol; p.fsplit = 60; p.fch = 1;
    auto* dsp = new nullriff::RiffProcessor();
    dsp->setSampleRate(sr);
    dsp->reset();
    dsp->setParams(p);
    std::vector<Msg> out;
    const uint32_t n = uint32_t(sr * secs);
    for (uint32_t pos = 0; pos < n; pos += kBlock)
    {
        const uint32_t m = std::min<uint32_t>(kBlock, n - pos);
        dsp->begin(120.0, false, 0.0);
        for (const Ev& e : evs)
        {
            const uint32_t s = at(e.t, sr);
            if (s >= pos && s < pos + m)
                dsp->input(s - pos, e.a, e.b, e.c);
        }
        dsp->end(m, [&](uint32_t ofs, int a, int b, int c) { out.push_back({ pos + ofs, a, b, c }); });
    }
    delete dsp;
    return out;
}

// ---- Arpeggiator -------------------------------------------------------------------------------

struct ArpSet {
    int fol = 0, key = 0, scale = 0, dromos = 0;
};

// slider1..30 of arpeggiator.jsfx: 1/16, Up, 1 octave, gate 50, no swing, no latch, 16 steps,
// seed 1, the lane at 100; Follow, Split Key 60, Follow Channel 2, Key, Scale, Dromos
static std::vector<double> arpValues(const ArpSet& s)
{
    std::vector<double> v = { 6, 0, 1, 50, 0, 0, 16, 1 };
    for (int i = 0; i < 16; ++i)
        v.push_back(100);
    for (double x : { double(s.fol), 60.0, 2.0, double(s.key), double(s.scale), double(s.dromos) })
        v.push_back(x);
    return v;
}

static std::vector<Msg> runArpNative(double sr, const ArpSet& s, const std::vector<Ev>& evs, double secs)
{
    nullarp::Params p;
    p.rate = 6; p.pattern = 0; p.octaves = 1; p.gate = 50; p.swing = 0; p.latch = 0; p.steps = 16; p.seed = 1;
    p.fol = s.fol; p.fsplit = 60; p.fch = 1; p.key = s.key;
    p.scl = s.dromos > 0 ? 11 + s.dromos : s.scale - 1;
    auto* dsp = new nullarp::ArpProcessor();
    dsp->setSampleRate(sr);
    dsp->reset();
    dsp->setParams(p);
    std::vector<Msg> out;
    const uint32_t n = uint32_t(sr * secs);
    for (uint32_t pos = 0; pos < n; pos += kBlock)
    {
        const uint32_t m = std::min<uint32_t>(kBlock, n - pos);
        dsp->begin(m, false, 120.0, 0.0);
        for (const Ev& e : evs)
        {
            const uint32_t q = at(e.t, sr);
            if (q >= pos && q < pos + m)
                dsp->input(q - pos, e.a, e.b, e.c);
        }
        dsp->end(m, [&](uint32_t ofs, int a, int b, int c) { out.push_back({ pos + ofs, a, b, c }); });
    }
    delete dsp;
    return out;
}

// ---- helpers -----------------------------------------------------------------------------------

static const int kMajor[7] = { 0, 2, 4, 5, 7, 9, 11 };
static const int kHijaz[7] = { 0, 1, 4, 5, 7, 8, 10 };

// note n (in the scale, from tonic t) moved up d degrees
static int up(const int* sc, int tonic, int n, int d)
{
    const int pc = (n - tonic + 120) % 12;
    int k = 6;
    while (k > 0 && sc[k] > pc)
        --k;
    const int j = k + d;
    return n - pc + sc[j % 7] + 12 * (j / 7) + (pc - sc[k]);
}

static std::vector<Msg> notesOn(const std::vector<Msg>& v, int ch)
{
    std::vector<Msg> o;
    for (const Msg& m : v)
        if (m.a == (0x90 | ch) && m.c > 0)
            o.push_back(m);
    return o;
}

// every note-on of `moved` (channel 1) at a sample in [from, to) is the note-on of `base` at the
// same sample moved by f; returns how many were compared, -1 on a mismatch
static int movedBy(const std::vector<Msg>& base, const std::vector<Msg>& moved, uint32_t from, uint32_t to,
                   int (*f)(int))
{
    const std::vector<Msg> b = notesOn(base, 0), m = notesOn(moved, 0);
    int k = 0;
    for (const Msg& x : m)
    {
        if (x.at < from || x.at >= to)
            continue;
        bool found = false;
        for (const Msg& y : b)
            if (y.at == x.at && f(y.b) == x.b)
                found = true;
        if (!found)
            return -1;
        ++k;
    }
    return k;
}

static bool has(const std::vector<Msg>& v, int a, int b)
{
    for (const Msg& m : v)
        if (m.a == a && m.b == b)
            return true;
    return false;
}

static std::string count(const std::vector<Msg>& v)
{
    return std::to_string(v.size()) + " messages";
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf(stderr, "usage: follow_test <DATA/Effects/null_jsfx> [old riff.jsfx] [old arpeggiator.jsfx]\n");
        return 2;
    }
    const std::string dir = argv[1];
    const std::string riff = dir + "/riff.jsfx", riffGfx = dir + "/gfx/riff_gfx.jsfx";
    const std::string arp = dir + "/arpeggiator.jsfx", arpGfx = dir + "/gfx/arpeggiator_gfx.jsfx";
    const double secs = 2.0;

    for (double sr : { 44100.0, 96000.0 })
    {
        char tag[48];
        std::snprintf(tag, sizeof(tag), "%.0f Hz: ", sr);
        const std::string T = tag;
        const uint32_t step = uint32_t(std::ceil(0.125 * sr)); // a 1/16 step at 120 bpm

        // Riff, Key: C4 held, follow E at 0.5 s (released at 0.6 s), G at 1.2 s
        const std::vector<Ev> key = { { 0.0, 0x90, 72, 100 }, { 0.5, 0x90, 52, 90 }, { 0.6, 0x80, 52, 0 },
                                      { 1.2, 0x90, 55, 90 }, { 1.9, 0x80, 72, 0 } };
        const std::vector<Msg> rOff = runJsfx(riff, sr, riffValues(0), { key[0], key[4] }, secs);
        const std::vector<Msg> rKey = runJsfx(riff, sr, riffValues(1), key, secs);
        const int k1 = movedBy(rOff, rKey, at(0.5, sr) + step, at(1.2, sr), [](int n) { return up(kMajor, 0, n, 2); });
        const int k2 = movedBy(rOff, rKey, at(1.2, sr) + step, at(1.9, sr), [](int n) { return up(kMajor, 0, n, 4); });
        const int k0 = movedBy(rOff, rKey, 0, at(0.5, sr), [](int n) { return n; });
        check(k0 > 0 && k1 > 0 && k2 > 0, T + "Riff Follow Key: unmoved before E, 2 degrees up after E, 4 after G (" +
                                              std::to_string(k0) + ", " + std::to_string(k1) + ", " + std::to_string(k2) + " notes)");
        check(!has(rKey, 0x90, 52) && !has(rKey, 0x80, 52) && !has(rKey, 0x90, 55), T + "Riff Follow Key: the follow notes are not passed on");
        check(runJsfx(riffGfx, sr, riffValues(1), key, secs) == rKey, T + "Riff Follow Key: GFX = plain (" + count(rKey) + ")");
        check(runRiffNative(sr, 1, key, secs) == rKey, T + "Riff Follow Key: native = plain");

        // Riff, Changes: the bass on channel 2
        const std::vector<Ev> chg = { { 0.0, 0x90, 72, 100 }, { 0.5, 0x91, 40, 90 }, { 1.2, 0x81, 40, 0 },
                                      { 1.2, 0x91, 43, 90 }, { 1.9, 0x80, 72, 0 }, { 1.95, 0x81, 43, 0 } };
        const std::vector<Msg> rChg = runJsfx(riff, sr, riffValues(2), chg, secs);
        const int c1 = movedBy(rOff, rChg, at(0.5, sr) + step, at(1.2, sr), [](int n) { return up(kMajor, 0, n, 2); });
        const int c2 = movedBy(rOff, rChg, at(1.2, sr) + step, at(1.9, sr), [](int n) { return up(kMajor, 0, n, 4); });
        check(c1 > 0 && c2 > 0, T + "Riff Follow Changes: 2 then 4 degrees up (" + std::to_string(c1) + ", " + std::to_string(c2) + " notes)");
        bool pass = true;
        for (const Ev& e : chg)
            if ((e.a & 0x0F) == 1)
            {
                bool f = false;
                for (const Msg& m : rChg)
                    f = f || (m.at == at(e.t, sr) && m.a == e.a && m.b == e.b && m.c == e.c);
                pass = pass && f;
            }
        check(pass, T + "Riff Follow Changes: the channel 2 notes are passed on at their samples");
        check(runJsfx(riffGfx, sr, riffValues(2), chg, secs) == rChg, T + "Riff Follow Changes: GFX = plain (" + count(rChg) + ")");
        check(runRiffNative(sr, 2, chg, secs) == rChg, T + "Riff Follow Changes: native = plain");
        check(runRiffNative(sr, 0, key, secs) == runJsfx(riff, sr, riffValues(0), key, secs), T + "Riff Follow Off: native = plain");

        // Arpeggiator: C E G held, follow D at 0.5 s
        const std::vector<Ev> chord = { { 0.0, 0x90, 60, 100 }, { 0.0, 0x90, 64, 100 }, { 0.0, 0x90, 67, 100 },
                                        { 0.5, 0x90, 50, 90 }, { 0.6, 0x80, 50, 0 },
                                        { 1.8, 0x80, 60, 0 }, { 1.8, 0x80, 64, 0 }, { 1.8, 0x80, 67, 0 } };
        std::vector<Ev> plainChord;
        for (const Ev& e : chord)
            if (e.b != 50)
                plainChord.push_back(e);
        const std::vector<Msg> aOff = runJsfx(arp, sr, arpValues({}), plainChord, secs);
        struct Case { const char* name; ArpSet s; std::vector<Ev> evs; int (*f)(int); };
        const std::vector<Ev> chordChg = { chord[0], chord[1], chord[2], { 0.5, 0x91, 38, 90 }, { 1.0, 0x81, 38, 0 },
                                           chord[5], chord[6], chord[7] };
        const Case cases[] = {
            { "Key, C major, D: a degree up", { 1, 0, 1, 0 }, chord, [](int n) { return up(kMajor, 0, n, 1); } },
            { "Key, Chromatic, D: 2 semitones up", { 1, 0, 0, 0 }, chord, [](int n) { return n + 2; } },
            // C Hijaz is C Db E F G Ab Bb: the follow D is at or above Db, degree 1, a degree up
            { "Changes, Hijaz from C, D: a degree up", { 2, 0, 0, 2 }, chordChg, [](int n) { return up(kHijaz, 0, n, 1); } },
        };
        for (const Case& c : cases)
        {
            const std::vector<Msg> o = runJsfx(arp, sr, arpValues(c.s), c.evs, secs);
            const int before = movedBy(aOff, o, 0, at(0.5, sr), [](int n) { return n; });
            const int after = movedBy(aOff, o, at(0.5, sr) + step, at(1.8, sr), c.f);
            check(before > 0 && after > 0, T + "Arpeggiator Follow " + c.name + " (" + std::to_string(before) + ", " +
                                               std::to_string(after) + " notes)");
            if (c.s.fol == 1)
                check(!has(o, 0x90, 50) && !has(o, 0x80, 50), T + "Arpeggiator Follow " + c.name + ": D not passed on");
            else
                check(has(o, 0x91, 38) && has(o, 0x81, 38), T + "Arpeggiator Follow " + c.name + ": the channel 2 note passed on");
            check(runJsfx(arpGfx, sr, arpValues(c.s), c.evs, secs) == o, T + "Arpeggiator Follow " + c.name + ": GFX = plain (" + count(o) + ")");
            check(runArpNative(sr, c.s, c.evs, secs) == o, T + "Arpeggiator Follow " + c.name + ": native = plain");
        }
        check(runArpNative(sr, {}, chord, secs) == runJsfx(arp, sr, arpValues({}), chord, secs), T + "Arpeggiator Follow Off: native = plain");

        // Follow Off sounds as before: the old files, with the follow notes among the input
        if (argc > 2)
        {
            std::vector<double> v19 = riffValues(0);
            v19.resize(19);
            for (const auto* evs : { &key, &chg })
                check(runJsfx(riff, sr, riffValues(0), *evs, secs) == runJsfx(argv[2], sr, v19, *evs, secs),
                      T + "Riff Follow Off: as the older riff.jsfx");
        }
        if (argc > 3)
        {
            std::vector<double> v24 = arpValues({});
            v24.resize(24);
            for (const auto* evs : { &chord, &chordChg })
                check(runJsfx(arp, sr, arpValues({}), *evs, secs) == runJsfx(argv[3], sr, v24, *evs, secs),
                      T + "Arpeggiator Follow Off: as the older arpeggiator.jsfx");
        }
    }
    std::printf("follow_test: %d failed\n", g_fail);
    return g_fail ? 1 : 0;
}
