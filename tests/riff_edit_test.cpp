// NULL JSFX - Riff's edited pattern (Edit, 4.5) and its saved state.
// SPDX-License-Identifier: MIT
//
// usage: riff_edit_test <DATA/Effects/null_jsfx>
//
// A held C4 (velocity 100) plays Riff stopped at 120 bpm, 1/16, 16 steps, Note Length 50%, with
// an edited pattern loaded as its @serialize state: step 1 the root, tied over steps 2 and 3;
// step 4 a rest; step 5 the third, velocity draw 500, accented, tied over step 6; the rest
// rests. It checks, at 44.1 and 96 kHz:
//   - the plain JSFX sends exactly: C4 on (100) at 0, its note-off at the end of the last tied
//     step (2.5 steps), E4 on (velocity 100 x 0.5, accented: 96) at step 5, its note-off 1.5 steps
//     later; the GFX JSFX and the native DSP (RiffDSP.hpp) send the same messages at the same samples;
//   - the JSFX saves the same 163 numbers it loaded, and the native text round-trips them;
//   - Edit On with no edits (a project from before 4.5: no @serialize data) plays the seed's
//     pattern, message for message as Edit Off;
//   - a degree above the range plays its top, in both;
//   - Rotate (4.5) +2 plays the same two notes two steps later; -14 (the same in 16 steps) plays
//     the same; +15 puts the tied C4 on the last step, its note-off in the next cycle (3 s, so
//     E4 also comes again), in the JSFX, the GFX JSFX and the native DSP alike.
// Exit code 0 when every check passes.
//
// build: g++ -O2 -std=c++17 -I <ysfx>/include -I native/plugins/riff tests/riff_edit_test.cpp
//            libysfx.a -lpthread -ldl

#include <ysfx.h>

#include "RiffDSP.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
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
static constexpr int kSliders = 19;
// slider1..19 of riff.jsfx: C major, seed 1, density 75, 16 steps, 1/16, 1 octave, length 50,
// no lock, velocity range 30, accent 25, variation 50, no mutate, every 2, no legato, scale, no
// dromos, Edit and Rotate (set per run)
static const double kValues[kSliders] = { 0, 0, 1, 75, 16, 1, 1, 50, 0, 30, 25, 50, 0, 1, 0, 0, 0, 1, 0 };

struct Msg {
    uint32_t at;
    int a, b, c;
    bool operator==(const Msg& o) const { return at == o.at && a == o.a && b == o.b && c == o.c; }
};

static std::string show(const std::vector<Msg>& v)
{
    std::string s;
    for (const Msg& m : v)
    {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%s%u:%02X %d %d", s.empty() ? "" : ", ", m.at, m.a, m.b, m.c);
        s += buf;
    }
    return s;
}

static nullriff::Edits pattern()
{
    nullriff::Edits e;
    e.has = true;
    e.on[0] = 1; e.deg[0] = 0; e.vel[0] = 0;
    e.tie[1] = e.tie[2] = 1;
    e.on[4] = 1; e.deg[4] = 2; e.vel[4] = 500; e.acc[4] = 1;
    e.tie[5] = 1;
    return e;
}

// the @serialize numbers of an Edits (riff.jsfx: 1314, 1, has, then 32 each of on, deg, vel, acc, tie)
static std::vector<float> numbers(const nullriff::Edits& e)
{
    std::vector<float> v = { 1314.0f, 1.0f, e.has ? 1.0f : 0.0f };
    const int* arr[5] = { e.on, e.deg, e.vel, e.acc, e.tie };
    for (int a = 0; a < 5; ++a)
        for (int i = 0; i < 32; ++i)
            v.push_back(float(arr[a][i]));
    return v;
}

static ysfx_t* load(const std::string& path, double sr, const std::vector<float>* state, double edit, double rot = 0.0)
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
    std::vector<ysfx_state_slider_t> sl;
    for (int i = 0; i < kSliders; ++i)
        sl.push_back({ uint32_t(i), i == 17 ? edit : i == 18 ? rot : kValues[i] });
    std::vector<float> data = state ? *state : std::vector<float>();
    ysfx_state_t st {};
    st.sliders = sl.data();
    st.slider_count = uint32_t(sl.size());
    st.data = data.empty() ? nullptr : reinterpret_cast<uint8_t*>(data.data());
    st.data_size = data.size() * sizeof(float);
    if (!ysfx_load_state(fx, &st))
        check(false, path + " takes the state");
    return fx;
}

// secs seconds: the key goes down at sample 0 and stays down
static std::vector<Msg> runJsfx(ysfx_t* fx, double sr, double secs = 1.0)
{
    std::vector<Msg> out;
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
        if (pos == 0)
        {
            const uint8_t on[3] = { 0x90, 60, 100 };
            ysfx_midi_event_t ev { 0, 0, 3, on };
            ysfx_send_midi(fx, &ev);
        }
        const double* ins[2] = { l.data(), r.data() };
        double* outs[2] = { ol.data(), orr.data() };
        ysfx_process_double(fx, ins, outs, 2, 2, m);
        ysfx_midi_event_t ev;
        while (ysfx_receive_midi(fx, &ev))
            if (ev.size == 3)
                out.push_back({ pos + ev.offset, ev.data[0], ev.data[1], ev.data[2] });
    }
    return out;
}

static std::vector<Msg> runNative(double sr, const nullriff::Edits* e, bool edit, int octs = 1, int rot = 0, double secs = 1.0)
{
    nullriff::Params p;
    p.key = 0; p.scale = 0; p.seed = 1; p.dens = 0.75; p.steps = 16; p.rate = 1; p.octs = octs;
    p.nlen = 0.5; p.lock = 0; p.vrng = 0.3; p.acc = 0.25; p.vari = 0.5; p.mut = 0.0; p.mevery = 2;
    p.leg = false; p.chord = false; p.edit = edit; p.rot = rot;
    auto* dsp = new nullriff::RiffProcessor();
    dsp->setSampleRate(sr);
    dsp->reset();
    dsp->setParams(p);
    if (e)
        dsp->setEdits(*e);
    std::vector<Msg> out;
    const uint32_t n = uint32_t(sr * secs);
    for (uint32_t pos = 0; pos < n; pos += kBlock)
    {
        const uint32_t m = std::min<uint32_t>(kBlock, n - pos);
        dsp->begin(120.0, false, 0.0);
        if (pos == 0)
            dsp->input(0, 0x90, 60, 100);
        dsp->end(m, [&](uint32_t ofs, int a, int b, int c) { out.push_back({ pos + ofs, a, b, c }); });
    }
    delete dsp;
    return out;
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf(stderr, "usage: riff_edit_test <DATA/Effects/null_jsfx>\n");
        return 2;
    }
    const std::string dir = argv[1];
    const std::string plain = dir + "/riff.jsfx", gfx = dir + "/gfx/riff_gfx.jsfx";
    const nullriff::Edits e = pattern();
    const std::vector<float> st = numbers(e);

    for (double sr : { 44100.0, 96000.0 })
    {
        char tag[32];
        std::snprintf(tag, sizeof(tag), "%.0f Hz: ", sr);
        const double sl = 0.25 * sr * 60.0 / 120.0; // a 1/16 step in samples
        const std::vector<Msg> want = {
            { 0, 0x90, 60, 100 },
            { uint32_t(std::floor(sl * 2.5 + 0.001)), 0x80, 60, 0 },
            { uint32_t(std::floor(4.0 * sl + 0.001)), 0x90, 64, 96 },
            { uint32_t(std::floor(std::floor(4.0 * sl + 0.001) + sl * 1.5 + 0.001)), 0x80, 64, 0 },
        };

        ysfx_t* a = load(plain, sr, &st, 1.0);
        ysfx_t* g = load(gfx, sr, &st, 1.0);
        if (!a || !g)
            return 1;
        const std::vector<Msg> ma = runJsfx(a, sr), mg = runJsfx(g, sr), mn = runNative(sr, &e, true);
        check(ma == want, std::string(tag) + "JSFX: ties hold the note, a rest, accent and velocity [" + show(ma) + "]");
        check(mg == ma, std::string(tag) + "GFX JSFX sends the same [" + show(mg) + "]");
        check(mn == ma, std::string(tag) + "native DSP sends the same [" + show(mn) + "]");

        // the JSFX saves what it loaded; the native text round-trips it
        ysfx_state_t* sv = ysfx_save_state(a);
        std::vector<float> back(sv->data_size / sizeof(float));
        if (!back.empty())
            std::memcpy(back.data(), sv->data, sv->data_size);
        ysfx_state_free(sv);
        check(back == st, std::string(tag) + "JSFX saves the 163 numbers it loaded");
        nullriff::Edits rt;
        check(nullriff::decodeEdits(nullriff::encodeEdits(e).c_str(), rt) && nullriff::encodeEdits(rt) == nullriff::encodeEdits(e),
              std::string(tag) + "native text round-trips");
        ysfx_free(a);
        ysfx_free(g);

        // a project from before Edit: no @serialize data, Edit On plays the seed's pattern
        ysfx_t* on = load(plain, sr, nullptr, 1.0);
        ysfx_t* off = load(plain, sr, nullptr, 0.0);
        const std::vector<Msg> mon = runJsfx(on, sr), moff = runJsfx(off, sr);
        check(!moff.empty() && mon == moff, std::string(tag) + "Edit On without edits plays the seed's pattern");
        check(runNative(sr, nullptr, true) == moff, std::string(tag) + "native: the same");
        check(moff != ma, std::string(tag) + "the edits change what plays");
        ysfx_free(on);
        ysfx_free(off);

        // a degree above the range (degree 20, one octave of 7) plays the range's top (C5)
        nullriff::Edits hi = e;
        hi.deg[4] = 20;
        const std::vector<float> sth = numbers(hi);
        ysfx_t* h = load(plain, sr, &sth, 1.0);
        const std::vector<Msg> mh = runJsfx(h, sr);
        check(mh.size() == 4 && mh[2].b == 72, std::string(tag) + "a degree above the range plays its top [" + show(mh) + "]");
        check(runNative(sr, &hi, true) == mh, std::string(tag) + "native: the same");
        ysfx_free(h);

        // Rotate: a step's time and the note-off after t steps of length (Note Length 50%)
        auto at = [&](double k) { return uint32_t(std::floor(k * sl + 0.001)); };
        auto offAt = [&](double k, double len) { return uint32_t(std::floor(k * sl + sl * len + 0.001)); };
        const std::vector<Msg> want2 = {
            { at(2), 0x90, 60, 100 }, { offAt(2, 2.5), 0x80, 60, 0 },
            { at(6), 0x90, 64, 96 }, { offAt(6, 1.5), 0x80, 64, 0 },
        };
        for (double r : { 2.0, -14.0 })
        {
            char rt[48];
            std::snprintf(rt, sizeof(rt), "%sRotate %+.0f: ", tag, r);
            ysfx_t* ra = load(plain, sr, &st, 1.0, r);
            ysfx_t* rg = load(gfx, sr, &st, 1.0, r);
            const std::vector<Msg> mra = runJsfx(ra, sr), mrg = runJsfx(rg, sr);
            check(mra == want2, std::string(rt) + "the pattern two steps later [" + show(mra) + "]");
            check(mrg == mra, std::string(rt) + "GFX JSFX sends the same");
            check(runNative(sr, &e, true, 1, int(r)) == mra, std::string(rt) + "native DSP sends the same");
            ysfx_free(ra);
            ysfx_free(rg);
        }
        const std::vector<Msg> want15 = {
            { at(3), 0x90, 64, 96 }, { offAt(3, 1.5), 0x80, 64, 0 },
            { at(15), 0x90, 60, 100 }, { offAt(15, 2.5), 0x80, 60, 0 },
            { at(19), 0x90, 64, 96 }, { offAt(19, 1.5), 0x80, 64, 0 },
        };
        ysfx_t* r15 = load(plain, sr, &st, 1.0, 15.0);
        ysfx_t* g15 = load(gfx, sr, &st, 1.0, 15.0);
        const std::vector<Msg> m15 = runJsfx(r15, sr, 3.0);
        check(m15 == want15, std::string(tag) + "Rotate +15: the tied note runs into the next cycle [" + show(m15) + "]");
        check(runJsfx(g15, sr, 3.0) == m15, std::string(tag) + "Rotate +15: GFX JSFX sends the same");
        check(runNative(sr, &e, true, 1, 15, 3.0) == m15, std::string(tag) + "Rotate +15: native DSP sends the same");
        ysfx_free(r15);
        ysfx_free(g15);

        // Rotate on the seed's pattern (Edit Off): the JSFX and the native DSP agree
        ysfx_t* rs = load(plain, sr, nullptr, 0.0, -3.0);
        const std::vector<Msg> mrs = runJsfx(rs, sr, 3.0);
        check(!mrs.empty() && mrs == runNative(sr, nullptr, false, 1, -3, 3.0), std::string(tag) + "Rotate -3 on the seed's pattern: native DSP sends the same");
        ysfx_free(rs);
    }
    std::printf("riff_edit_test: %s\n", g_fail ? "FAILED" : "all passed");
    return g_fail ? 1 : 0;
}
