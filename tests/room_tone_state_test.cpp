// NULL JSFX - Room Tone's learnt profile in the saved state (4.3).
// SPDX-License-Identifier: MIT
//
// usage: room_tone_state_test <DATA/Effects/null_jsfx>
//
// At 44.1, 48 and 96 kHz, on a fixed stereo room tone (Park-Miller noise, coloured and partly
// correlated between the channels) it checks:
//   - after Learn, the JSFX's @serialize data holds the profile, and the native DSP's
//     "roomtoneprofile" string holds the same values (1e-6 relative); the GFX JSFX saves the
//     same bytes and sounds the same (0);
//   - a fresh JSFX and a fresh native DSP loaded with that state fill gaps from it and sound the
//     same (1e-5); the string round-trips; the reloaded profile saves the same bytes again;
//   - at another sample rate the loaded profile is mapped by frequency in both (1e-5), and its
//     fill keeps the room tone's level (within 0.5 dB of the fill at the learnt rate);
//   - a sample rate change after Learn maps the profile in both (it used to clear it);
//   - an older state (no @serialize data) and an empty string change nothing (no fill).
// Exit code 0 when every check passes.
//
// build: g++ -O2 -std=c++17 -I <ysfx>/include -I native/common -I native/plugins/room_tone
//            tests/room_tone_state_test.cpp libysfx.a -lpthread -ldl

#include <ysfx.h>

#include "RoomToneState.hpp"

#include <algorithm>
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

static constexpr uint32_t kBlock = 512;
// slider indices (from 0) of room_tone.jsfx
static constexpr uint32_t kLearn = 0, kMode = 5, kListen = 6;

using Program = std::vector<double>; // interleaved stereo

// a room tone: Park-Miller noise through a one-pole low-pass, the right channel half shared
static Program room(double sr, double secs, double gain = 0.05)
{
    double seed = 4242.0;
    auto rnd = [&seed]() {
        seed *= 16807.0;
        seed -= std::floor(seed / 2147483647.0) * 2147483647.0;
        return seed / 2147483647.0 * 2.0 - 1.0;
    };
    const size_t n = size_t(secs * sr);
    Program p(2 * n);
    const double a = std::exp(-2.0 * M_PI * 2000.0 / sr);
    double yl = 0.0, yr = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        const double c = rnd(), l = rnd(), r = rnd();
        yl = yl * a + (c + 0.5 * l) * (1.0 - a);
        yr = yr * a + (c + 0.5 * r) * (1.0 - a);
        p[2 * i] = yl * gain;
        p[2 * i + 1] = yr * gain;
    }
    return p;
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

static Program renderJsfx(ysfx_t* fx, const Program& in)
{
    Program out(in.size());
    const size_t n = in.size() / 2;
    std::vector<double> l(kBlock), r(kBlock), ol(kBlock), orr(kBlock);
    for (size_t pos = 0; pos < n; pos += kBlock)
    {
        const uint32_t m = uint32_t(std::min<size_t>(kBlock, n - pos));
        for (uint32_t i = 0; i < m; ++i)
        {
            l[i] = in[2 * (pos + i)];
            r[i] = in[2 * (pos + i) + 1];
        }
        const double* ins[2] = { l.data(), r.data() };
        double* outs[2] = { ol.data(), orr.data() };
        ysfx_process_double(fx, ins, outs, 2, 2, m);
        for (uint32_t i = 0; i < m; ++i)
        {
            out[2 * (pos + i)] = ol[i];
            out[2 * (pos + i) + 1] = orr[i];
        }
    }
    return out;
}

struct JsState {
    std::vector<uint8_t> bytes;
    std::vector<std::pair<uint32_t, double>> sliders;
};

static JsState saveJsfx(ysfx_t* fx)
{
    JsState s;
    ysfx_state_t* st = ysfx_save_state(fx);
    s.bytes.assign(st->data, st->data + st->data_size);
    for (uint32_t i = 0; i < st->slider_count; ++i)
        s.sliders.push_back({ st->sliders[i].index, st->sliders[i].value });
    ysfx_state_free(st);
    return s;
}

static void loadJsfx(ysfx_t* fx, const JsState& s)
{
    std::vector<ysfx_state_slider_t> sl;
    for (const auto& p : s.sliders)
        sl.push_back({ p.first, p.second });
    std::vector<uint8_t> data = s.bytes;
    ysfx_state_t st {};
    st.sliders = sl.data();
    st.slider_count = uint32_t(sl.size());
    st.data = data.data();
    st.data_size = data.size();
    ysfx_load_state(fx, &st);
}

// the @serialize data of the JSFX as a SavedProfile (ok = false: nothing learnt)
static nullrt::SavedProfile parse(const JsState& s)
{
    nullrt::SavedProfile p;
    const std::vector<uint8_t>& b = s.bytes;
    auto f = [&b](size_t i) { return nullrt::getF32(&b[4 * i]); };
    if (b.size() < 4 * 4 || f(0) != 1312.0f || f(1) != 1.0f)
        return p;
    p.sampleRate = f(2);
    p.count = f(3);
    if (!(p.count >= 1.0f) || b.size() != (4 + 4 * size_t(nullrt::kNB)) * 4)
        return p;
    for (int k = 0; k < 4 * nullrt::kNB; ++k)
        p.sums[k] = f(4 + size_t(k));
    p.ok = true;
    return p;
}

// the native DSP, driven as Plugin.cpp drives it
struct Native {
    nullrt::RoomTone dsp;
    nullrt::ProfileSnapshot snap;
    nullrt::SavedProfile msg;
    bool pending = false;
    double v[7] = { 0, -50, 0, 40, 80, 0, 0 };

    explicit Native(double sr)
    {
        dsp.setSnapshot(&snap);
        dsp.setSampleRate(sr);
        apply();
    }
    void apply() { dsp.setParams(v[0] >= 0.5, v[1], v[2], v[3], v[4], v[5] >= 0.5, v[6] >= 0.5); }
    void set(uint32_t i, double x)
    {
        v[i] = x;
        apply();
    }
    void saved(const nullrt::SavedProfile& s)
    {
        msg = s;
        pending = true;
    }
    Program render(const Program& in)
    {
        Program out(in.size());
        const size_t n = in.size() / 2;
        std::vector<double> l(kBlock), r(kBlock), ol(kBlock), orr(kBlock);
        for (size_t pos = 0; pos < n; pos += kBlock)
        {
            const uint32_t m = uint32_t(std::min<size_t>(kBlock, n - pos));
            if (pending)
            {
                dsp.takeSaved(msg);
                pending = false;
            }
            for (uint32_t i = 0; i < m; ++i)
            {
                l[i] = in[2 * (pos + i)];
                r[i] = in[2 * (pos + i) + 1];
            }
            dsp.process(l.data(), r.data(), ol.data(), orr.data(), m);
            for (uint32_t i = 0; i < m; ++i)
            {
                out[2 * (pos + i)] = ol[i];
                out[2 * (pos + i) + 1] = orr[i];
            }
        }
        return out;
    }
};

static double maxDiff(const Program& a, const Program& b)
{
    double m = a.size() == b.size() ? 0.0 : 1e9;
    for (size_t i = 0; i < std::min(a.size(), b.size()); ++i)
        m = std::max(m, std::fabs(a[i] - b[i]));
    return m;
}

static double profDiff(const nullrt::SavedProfile& a, const nullrt::SavedProfile& b)
{
    if (a.ok != b.ok || a.count != b.count)
        return 1e9;
    double m = 0.0, top = 0.0;
    for (int k = 0; k < 4 * nullrt::kNB; ++k)
        top = std::max(top, std::fabs(double(a.sums[k])));
    for (int k = 0; k < 4 * nullrt::kNB; ++k)
        m = std::max(m, std::fabs(double(a.sums[k]) - double(b.sums[k])) / std::max(1e-9 * top, std::fabs(double(a.sums[k]))));
    return m;
}

static double rms(const Program& p, size_t from)
{
    double s = 0.0;
    for (size_t i = 2 * from; i < p.size(); ++i)
        s += p[i] * p[i];
    return std::sqrt(s / double(std::max<size_t>(1, p.size() - 2 * from)));
}

static std::string fmt(const char* f, double a, double b = 0.0)
{
    char buf[256];
    std::snprintf(buf, sizeof(buf), f, a, b);
    return buf;
}

// Learn on the room tone for 2 s, then Learn Off
static void learnJsfx(ysfx_t* fx, double sr)
{
    ysfx_slider_set_value(fx, kLearn, 1);
    renderJsfx(fx, room(sr, 2.0));
    ysfx_slider_set_value(fx, kLearn, 0);
    renderJsfx(fx, Program(2 * kBlock, 0.0));
}

static void learnNative(Native& n, double sr)
{
    n.set(kLearn, 1);
    n.render(room(sr, 2.0));
    n.set(kLearn, 0);
    n.render(Program(2 * kBlock, 0.0));
}

int main(int argc, char** argv)
{
    if (argc != 2)
    {
        std::fprintf(stderr, "usage: %s <DATA/Effects/null_jsfx>\n", argv[0]);
        return 2;
    }
    const std::string plain = std::string(argv[1]) + "/room_tone.jsfx";
    const std::string gfx = std::string(argv[1]) + "/gfx/room_tone_gfx.jsfx";

    // the fill alone (Constant bed, Listen Fill only) over 2 s of silence
    const auto bed = [](ysfx_t* fx) {
        ysfx_slider_set_value(fx, kMode, 1);
        ysfx_slider_set_value(fx, kListen, 1);
    };
    const auto bedN = [](Native& n) {
        n.set(kMode, 1);
        n.set(kListen, 1);
    };

    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        const std::string tag = fmt("%.0f Hz: ", sr);
        const Program silence(2 * size_t(2.0 * sr), 0.0);
        // gaps: 0.5 s of room tone with a tone burst, then 0.5 s of silence, twice
        Program gaps = room(sr, 2.0);
        for (size_t i = 0; i < gaps.size() / 2; ++i)
        {
            const double t = double(i) / sr;
            const bool talk = std::fmod(t, 1.0) < 0.5;
            const double s = talk ? 0.2 * std::sin(2 * M_PI * 440 * t) : 0.0;
            gaps[2 * i] = talk ? gaps[2 * i] + s : 0.0;
            gaps[2 * i + 1] = talk ? gaps[2 * i + 1] + 0.8 * s : 0.0;
        }

        ysfx_t* js = load(plain, sr);
        ysfx_t* jg = load(gfx, sr);
        if (!js || !jg)
            return 1;
        learnJsfx(js, sr);
        learnJsfx(jg, sr);
        const JsState sj = saveJsfx(js), sg = saveJsfx(jg);
        const nullrt::SavedProfile pj = parse(sj);
        check(pj.ok && pj.sampleRate == float(sr), tag + fmt("the JSFX saves the learnt profile (%.0f frames)", pj.count));
        check(sj.bytes == sg.bytes, tag + "the GFX JSFX saves the same bytes");

        Native nat(sr);
        learnNative(nat, sr);
        const nullrt::SavedProfile pn = nat.snap.read();
        check(profDiff(pj, pn) <= 1e-6, tag + fmt("the native profile matches (%.2g relative)", profDiff(pj, pn)));

        // reload into fresh instances: the same profile, the same fill in both
        nullrt::SavedProfile dec;
        const std::string str = nullrt::encodeProfile(pj);
        check(nullrt::decodeProfile(str.c_str(), dec) && nullrt::encodeProfile(dec) == str,
              tag + "roomtoneprofile string round trip");
        ysfx_t* jr = load(plain, sr);
        ysfx_t* jgr = load(gfx, sr);
        loadJsfx(jr, sj);
        loadJsfx(jgr, sj);
        check(saveJsfx(jr).bytes == sj.bytes, tag + "the reloaded JSFX saves the same bytes again");
        Native nr(sr);
        nr.saved(dec);
        const Program ojr = renderJsfx(jr, gaps), ogr = renderJsfx(jgr, gaps), onr = nr.render(gaps);
        check(maxDiff(ojr, ogr) == 0.0, tag + "reloaded: the GFX JSFX sounds the same (0)");
        check(maxDiff(ojr, onr) <= 1e-5, tag + fmt("reloaded: native fills the gaps the same (%.2g)", maxDiff(ojr, onr)));
        check(rms(ojr, size_t(1.6 * sr)) > 0.2 * rms(room(sr, 2.0), 0), tag + "reloaded: the gaps get the room tone");
        check(profDiff(pj, nr.snap.read()) == 0.0, tag + "reloaded native keeps the saved profile");
        bed(jr);
        bedN(nr);
        const Program bj = renderJsfx(jr, silence), bn = nr.render(silence);
        const double lvl = rms(bj, size_t(0.5 * sr));
        check(maxDiff(bj, bn) <= 1e-5, tag + fmt("reloaded: the bed is the same in both (%.2g)", maxDiff(bj, bn)));
        ysfx_free(jr);
        ysfx_free(jgr);

        // at another sample rate: mapped by frequency in both, at the same level
        for (double sr2 : { 44100.0, 48000.0, 96000.0 })
        {
            if (sr2 == sr)
                continue;
            const std::string tag2 = tag + fmt("loaded at %.0f Hz: ", sr2);
            const Program sil2(2 * size_t(2.0 * sr2), 0.0);
            ysfx_t* jm = load(plain, sr2);
            loadJsfx(jm, sj);
            const nullrt::SavedProfile pm = parse(saveJsfx(jm));
            Native nm(sr2);
            nm.saved(dec);
            nm.render(Program(2 * kBlock, 0.0));
            renderJsfx(jm, Program(2 * kBlock, 0.0));
            check(pm.ok && pm.sampleRate == float(sr2) && profDiff(pm, nm.snap.read()) <= 1e-6,
                  tag2 + fmt("mapped, the same profile in both (%.2g)", profDiff(pm, nm.snap.read())));
            bed(jm);
            bedN(nm);
            const Program a = renderJsfx(jm, sil2), b = nm.render(sil2);
            check(maxDiff(a, b) <= 1e-5, tag2 + fmt("the same fill in both (%.2g)", maxDiff(a, b)));
            const double l2 = rms(a, size_t(0.5 * sr2));
            check(std::fabs(20.0 * std::log10(l2 / lvl)) < 0.5, tag2 + fmt("the fill keeps its level (%.2f dB)", 20.0 * std::log10(l2 / lvl)));
            ysfx_free(jm);
        }

        // a sample rate change after Learn maps the profile (JSFX @init, native setSampleRate)
        {
            const double sr2 = sr == 48000.0 ? 96000.0 : 48000.0;
            ysfx_t* jc = load(plain, sr);
            learnJsfx(jc, sr);
            ysfx_set_sample_rate(jc, sr2);
            ysfx_init(jc);
            Native nc(sr);
            learnNative(nc, sr);
            nc.dsp.setSampleRate(sr2);
            nc.apply();
            bed(jc);
            bedN(nc);
            const Program sil2(2 * size_t(2.0 * sr2), 0.0);
            const Program a = renderJsfx(jc, sil2), b = nc.render(sil2);
            const double l2 = rms(a, size_t(0.5 * sr2));
            check(parse(saveJsfx(jc)).ok && l2 > 0.0 && maxDiff(a, b) <= 1e-5,
                  tag + fmt("a change to %.0f Hz keeps the profile, mapped, the same in both (%.2g)", sr2, maxDiff(a, b)));
            ysfx_free(jc);
        }

        // an older state (no @serialize data) and an empty string change nothing
        {
            ysfx_t* jo = load(plain, sr);
            JsState old;
            old.sliders = { { 0, 0 }, { 5, 1 }, { 6, 1 } }; // a 4.2 state: Constant bed, Fill only
            loadJsfx(jo, old);
            Native no(sr);
            nullrt::SavedProfile none;
            check(!nullrt::decodeProfile("", none) && !nullrt::decodeProfile("AAAA", none), tag + "an empty or short string is no profile");
            bedN(no);
            const Program a = renderJsfx(jo, silence), b = no.render(silence);
            check(!parse(saveJsfx(jo)).ok && rms(a, 0) == 0.0 && rms(b, 0) == 0.0 && !no.snap.read().ok,
                  tag + "an older state loads as before (no profile, no fill)");
            ysfx_free(jo);
        }
        ysfx_free(js);
        ysfx_free(jg);
    }

    std::printf("room_tone_state_test: %s (%d failed)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
