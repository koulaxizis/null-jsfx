// NULL JSFX - checks Feedback Finder on synthetic ring-outs.
// SPDX-License-Identifier: MIT
//
// usage: feedback_finder_test <dir with feedback_finder.jsfx and gfx/> [--wav <out.wav>]
//
// The signal is a talker in a room that starts to ring: noise shaped like speech (pink-ish,
// with syllables at about 4 Hz) at -30 dBFS, a steady ring at 315 Hz (-38 dBFS) from 1 s, a ring
// at 1250 Hz that grows 3 dB/s from -60 dBFS from 4 s, and a 200 ms burst at 2500 Hz at 3 s
// that is not a ring. At 44.1, 48 and 96 kHz:
//   - after 10 s (Memory Latch) the two rings are listed, ringing, within 1 Hz, with their
//     ISO bands (315 and 1250 Hz) and cuts; the growing one grows (1.5 to 4.5 dB/s, marked
//     above 1 dB/s), the steady one does not; the burst is not listed;
//   - the audio passes through bit for bit, Output Mute silences it;
//   - the noise alone, and silence, list nothing;
//   - the 315 Hz ring stops at 10 s: with Memory 2 s it leaves the list within 3 s, with Latch
//     it stays, held, once its 5 s window has passed (16 s);
//   - Clear empties the list and goes back to Off by itself;
//   - the GFX version lists the same rings (tolerance 0);
//   - the native DSP (native/plugins/feedback_finder) lists the same rings (frequency 1e-6 Hz,
//     the rest 1e-6), and passes the audio the same way.
// With --wav it also writes the 48 kHz signal, for a check against ring_finder.py of the
// koulaxizis-live-sound skill (not part of CI).
// Exit code 0 when every check passes.
//
// build: g++ -O2 -std=c++17 -I <ysfx>/include -I native/plugins/feedback_finder
//            tests/feedback_finder_test.cpp libysfx.a -lpthread -ldl

#include <ysfx.h>

#include "FeedbackFinderDSP.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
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

static std::string fmt(double v, const char* f = "%.2f")
{
    char b[48];
    std::snprintf(b, sizeof(b), f, v);
    return b;
}

// ---- the signal -------------------------------------------------------------------------------

struct Talk {
    bool noise = true, ring315 = true, ring1250 = true, burst = true;
    double stop315 = 1e9; // the 315 Hz ring stops here (s)
};

static std::vector<float> makeSignal(double sr, double seconds, const Talk& tk)
{
    const size_t n = size_t(sr * seconds);
    std::vector<float> x(n);
    uint32_t seed = 22222;
    double b0 = 0, b1 = 0, b2 = 0;
    for (size_t i = 0; i < n; ++i)
    {
        const double t = i / sr;
        double v = 0;
        if (tk.noise)
        {
            seed = seed * 1664525u + 1013904223u;
            const double w = (double(seed) / 4294967296.0) * 2.0 - 1.0;
            // pink-ish (Paul Kellet's economy filter), syllables at about 4 Hz
            b0 = 0.99765 * b0 + w * 0.0990460;
            b1 = 0.96300 * b1 + w * 0.2965164;
            b2 = 0.57000 * b2 + w * 1.0526913;
            const double pink = (b0 + b1 + b2 + w * 0.1848) * 0.11;
            const double env = 0.35 + 0.65 * std::fabs(std::sin(3.141592653589793 * 4.1 * t));
            v += pink * env * std::pow(10.0, -30.0 / 20.0) * 2.0;
        }
        if (tk.ring315 && t >= 1.0 && t < tk.stop315)
            v += std::pow(10.0, -38.0 / 20.0) * std::sin(2 * 3.141592653589793 * 315.0 * t);
        if (tk.ring1250 && t >= 4.0)
            v += std::pow(10.0, (-60.0 + 3.0 * (t - 4.0)) / 20.0) * std::sin(2 * 3.141592653589793 * 1250.0 * t);
        if (tk.burst && t >= 3.0 && t < 3.2)
            v += std::pow(10.0, -30.0 / 20.0) * std::sin(2 * 3.141592653589793 * 2500.0 * t);
        x[i] = float(v);
    }
    return x;
}

// ---- the plugin --------------------------------------------------------------------------------

struct RingOut {
    double freq, band, cut, persistence, prominence, growth;
    bool live;
};

struct Runner {
    virtual ~Runner() = default;
    virtual void set(int i, double v) = 0; // 0-based slider
    virtual double get(int i) = 0;
    virtual void run(const float* in, float* outL, float* outR, uint32_t n) = 0;
    virtual std::vector<RingOut> list() = 0;
};

struct JsfxRunner : Runner {
    ysfx_t* fx;
    explicit JsfxRunner(ysfx_t* f) : fx(f) {}
    ~JsfxRunner() override { ysfx_free(fx); }
    void set(int i, double v) override { ysfx_slider_set_value(fx, uint32_t(i), v); }
    double get(int i) override { return ysfx_slider_get_value(fx, uint32_t(i)); }
    void run(const float* in, float* outL, float* outR, uint32_t n) override
    {
        std::vector<double> a(n), b(n), c(n), d(n);
        for (uint32_t i = 0; i < n; ++i)
            a[i] = b[i] = in[i];
        const double* ins[2] = { a.data(), b.data() };
        double* outs[2] = { c.data(), d.data() };
        ysfx_process_double(fx, ins, outs, 2, 2, n);
        for (uint32_t i = 0; i < n; ++i)
        {
            outL[i] = float(c[i]);
            outR[i] = float(d[i]);
        }
    }
    double var(const char* name)
    {
        ysfx_real* v = ysfx_find_var(fx, name);
        return v ? *v : -12345.0;
    }
    std::vector<RingOut> list() override
    {
        std::vector<RingOut> out;
        const int n = int(var("ff_ln"));
        const uint32_t base = uint32_t(var("ff_lf"));
        ysfx_real m[64];
        ysfx_read_vmem(fx, base, m, 64);
        for (int i = 0; i < n; ++i)
            out.push_back({ m[i], m[8 + i], m[16 + i], m[24 + i], m[32 + i], m[40 + i], m[48 + i] != 0 });
        return out;
    }
};

struct NativeRunner : Runner {
    nullff::FeedbackFinder dsp;
    double s[8] = { 80, 12000, 10, 30, 3, 0, 0, 0 };
    explicit NativeRunner(double sr)
    {
        dsp.setSampleRate(sr);
        update();
    }
    void update() { dsp.setParams(s[0], s[1], s[2], s[3], int(std::lround(s[4])), int(std::lround(s[6])), int(std::lround(s[7]))); }
    void set(int i, double v) override
    {
        s[i] = v;
        update();
    }
    double get(int i) override { return s[i]; }
    void run(const float* in, float* outL, float* outR, uint32_t n) override
    {
        // the plugin's process(): Clear first, as the JSFX's @block
        if (s[5] >= 0.5)
        {
            dsp.clear();
            s[5] = 0;
        }
        dsp.process(in, in, outL, outR, n);
    }
    std::vector<RingOut> list() override
    {
        std::vector<RingOut> out;
        for (int i = 0; i < dsp.count(); ++i)
            out.push_back({ dsp.listFreq(i), dsp.listBand(i), dsp.listCut(i), dsp.listPersistence(i), dsp.listProminence(i),
                            dsp.listGrowth(i), dsp.listLive(i) });
        return out;
    }
};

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

// plays x through r from sample a to b; returns the largest difference of out from in (or from 0, muted)
static double play(Runner& r, const std::vector<float>& x, size_t a, size_t b, bool muted = false)
{
    static constexpr uint32_t kBlock = 256;
    std::vector<float> l(kBlock), rr(kBlock);
    double err = 0;
    for (size_t p = a; p < b; p += kBlock)
    {
        const uint32_t n = uint32_t(std::min<size_t>(kBlock, b - p));
        r.run(x.data() + p, l.data(), rr.data(), n);
        for (uint32_t i = 0; i < n; ++i)
        {
            const double want = muted ? 0.0 : x[p + i];
            err = std::max(err, std::max(std::fabs(l[i] - want), std::fabs(rr[i] - want)));
        }
    }
    return err;
}

static const RingOut* near(const std::vector<RingOut>& l, double f, double tol)
{
    for (const RingOut& r : l)
        if (std::fabs(r.freq - f) <= tol)
            return &r;
    return nullptr;
}

static std::string show(const std::vector<RingOut>& l)
{
    std::string s;
    for (const RingOut& r : l)
        s += " [" + fmt(r.freq, "%.1f") + " Hz " + fmt(r.band, "%g") + " " + fmt(r.cut, "%g") + " dB " +
             fmt(r.persistence * 100, "%.0f") + "% +" + fmt(r.prominence, "%.1f") + " " + fmt(r.growth, "%.1f") + " dB/s" +
             (r.live ? "" : " held") + "]";
    return s.empty() ? " (none)" : s;
}

static bool same(const std::vector<RingOut>& a, const std::vector<RingOut>& b, double tol)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::fabs(a[i].freq - b[i].freq) > tol || a[i].band != b[i].band || a[i].cut != b[i].cut ||
            std::fabs(a[i].persistence - b[i].persistence) > tol || std::fabs(a[i].prominence - b[i].prominence) > tol ||
            std::fabs(a[i].growth - b[i].growth) > tol || a[i].live != b[i].live)
            return false;
    return true;
}

static void writeWav(const std::string& path, const std::vector<float>& x, int sr)
{
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f)
        return;
    const uint32_t data = uint32_t(x.size() * 4), riff = 36 + data, fmtLen = 16, rate = uint32_t(sr), bps = rate * 4;
    const uint16_t tag = 3, ch = 1, align = 4, bits = 32;
    std::fwrite("RIFF", 1, 4, f); std::fwrite(&riff, 4, 1, f); std::fwrite("WAVEfmt ", 1, 8, f);
    std::fwrite(&fmtLen, 4, 1, f); std::fwrite(&tag, 2, 1, f); std::fwrite(&ch, 2, 1, f); std::fwrite(&rate, 4, 1, f);
    std::fwrite(&bps, 4, 1, f); std::fwrite(&align, 2, 1, f); std::fwrite(&bits, 2, 1, f);
    std::fwrite("data", 1, 4, f); std::fwrite(&data, 4, 1, f); std::fwrite(x.data(), 4, x.size(), f);
    std::fclose(f);
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf(stderr, "usage: feedback_finder_test <dir> [--wav out.wav]\n");
        return 2;
    }
    const std::string dir = argv[1];
    const std::string plain = dir + "/feedback_finder.jsfx", gfx = dir + "/gfx/feedback_finder_gfx.jsfx";
    if (argc >= 4 && std::strcmp(argv[2], "--wav") == 0)
        writeWav(argv[3], makeSignal(48000, 10, Talk()), 48000);

    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        const std::string at = " at " + fmt(sr / 1000, "%g") + " kHz";
        const Talk talk;
        const std::vector<float> x = makeSignal(sr, 16, talk);
        const size_t s10 = size_t(sr * 10);

        // the ring-out, Memory Latch: plain JSFX, GFX JSFX and the native DSP side by side
        ysfx_t* fp = load(plain, sr);
        ysfx_t* fg = load(gfx, sr);
        if (!fp || !fg)
            return 1;
        JsfxRunner jp(fp), jg(fg);
        NativeRunner nat(sr);
        const double e1 = play(jp, x, 0, s10), e2 = play(jg, x, 0, s10), e3 = play(nat, x, 0, s10);
        check(e1 == 0 && e2 == 0 && e3 == 0, "the audio passes through bit for bit" + at);
        const std::vector<RingOut> lp = jp.list(), lg = jg.list(), ln = nat.list();
        std::printf("     JSFX%s\n", show(lp).c_str());
        const RingOut* a = near(lp, 315, 1.0);
        const RingOut* b = near(lp, 1250, 1.0);
        check(a && a->live && a->band == 315 && a->growth < 1, "315 Hz listed, ringing, band 315, not growing" + at);
        check(b && b->live && b->band == 1250 && b->growth >= 1.5 && b->growth <= 4.5,
              "1250 Hz listed, ringing, band 1250, growing about 3 dB/s" + at + (b ? " (" + fmt(b->growth) + ")" : ""));
        check(a && a->cut == (a->prominence >= 15 ? -6 : -3) && b && b->cut == (b->prominence >= 15 ? -6 : -3),
              "the cut follows the prominence" + at);
        check(!near(lp, 2500, 30), "the 200 ms burst at 2500 Hz is not listed" + at);
        check(lp.size() == 2, "nothing else is listed" + at + " (" + std::to_string(lp.size()) + ")");
        check(same(lp, lg, 0.0), "the GFX version lists the same rings" + at);
        check(same(lp, ln, 1e-6), "the native DSP lists the same rings" + at + (same(lp, ln, 1e-6) ? "" : show(ln)));

        // Listen: ring 1 alone, the same in the native DSP (1e-5)
        {
            jp.set(7, 2);
            nat.set(7, 2);
            const size_t a0 = s10, a1 = s10 + size_t(sr * 0.5);
            std::vector<float> l1(256), r1(256), l2(256), r2(256);
            double e = 0, pin = 0, pout = 0;
            for (size_t p = a0; p < a1; p += 256)
            {
                const uint32_t n = uint32_t(std::min<size_t>(256, a1 - p));
                jp.run(x.data() + p, l1.data(), r1.data(), n);
                nat.run(x.data() + p, l2.data(), r2.data(), n);
                for (uint32_t i = 0; i < n; ++i)
                {
                    e = std::max(e, double(std::fabs(l1[i] - l2[i])));
                    pin += double(x[p + i]) * x[p + i];
                    pout += double(l1[i]) * l1[i];
                }
            }
            const double ring1 = lp.empty() ? 0 : lp[0].freq;
            const double ringDb = ring1 < 800 ? -38.0 : -60.0 + 3.0 * 6.25; // ring 1's level then (about 10.25 s)
            const double outDb = 10 * std::log10(pout / (a1 - a0) + 1e-30) + 3.0103; // a sine's peak
            check(std::fabs(outDb - ringDb) < 3.0 && pout < pin,
                  "Output Listen plays ring 1 at about its level (" + fmt(outDb) + " dB)" + at);
            check(e < 1e-5, "the native Listen sounds the same (" + fmt(e, "%.1e") + ")" + at);
            jp.set(7, 0);
            nat.set(7, 0);
        }

        // the 315 Hz ring stops: Latch holds it, Memory 2 s lets it go
        Talk stop = talk;
        stop.stop315 = 10.0;
        const std::vector<float> y = makeSignal(sr, 16, stop);
        play(jp, y, s10, size_t(sr * 16));
        play(nat, y, s10, size_t(sr * 16));
        const std::vector<RingOut> lh = jp.list();
        const RingOut* h = near(lh, 315, 1.0);
        check(h && !h->live, "Latch: the 315 Hz ring stays, held, after it stops" + at);
        check(same(lh, nat.list(), 1e-6), "the native DSP holds the same" + at);
        jp.set(5, 1);
        nat.set(5, 1);
        play(jp, y, size_t(sr * 16) - 512, size_t(sr * 16));
        play(nat, y, size_t(sr * 16) - 512, size_t(sr * 16));
        check(jp.list().empty() && jp.get(5) == 0, "Clear empties the list and goes back to Off" + at);
        check(nat.list().empty() && nat.get(5) == 0, "the native Clear does the same" + at);

        {
            ysfx_t* f2 = load(plain, sr);
            JsfxRunner j2(f2);
            j2.set(4, 0); // Memory 2 s
            play(j2, y, 0, s10);
            const bool before = near(j2.list(), 315, 1.0) != nullptr;
            play(j2, y, s10, size_t(sr * 13));
            check(before && !near(j2.list(), 315, 1.0), "Memory 2 s: the 315 Hz ring leaves the list within 3 s" + at);
        }
        {
            ysfx_t* f3 = load(plain, sr);
            JsfxRunner j3(f3);
            Talk noise;
            noise.ring315 = noise.ring1250 = noise.burst = false;
            const std::vector<float> z = makeSignal(sr, 8, noise);
            play(j3, z, 0, z.size());
            check(j3.list().empty(), "noise alone lists nothing" + at + show(j3.list()));
            j3.set(7, 1);
            const double em = play(j3, z, 0, size_t(sr), true);
            check(em == 0, "Output Mute silences the output" + at);
            j3.set(7, 2);
            const double el = play(j3, z, 0, size_t(sr), true);
            check(el == 0, "Output Listen is silent while nothing rings" + at);
        }
        {
            ysfx_t* f4 = load(plain, sr);
            JsfxRunner j4(f4);
            const std::vector<float> z(size_t(sr * 4), 0.0f);
            play(j4, z, 0, z.size());
            check(j4.list().empty(), "silence lists nothing" + at);
        }
    }
    std::printf("%s\n", g_fail ? "feedback_finder_test: FAILED" : "feedback_finder_test: all checks passed");
    return g_fail ? 1 : 0;
}
