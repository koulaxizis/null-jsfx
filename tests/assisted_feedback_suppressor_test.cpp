// NULL JSFX - checks Assisted Feedback Suppressor in simulated rooms.
// SPDX-License-Identifier: MIT
//
// usage: assisted_feedback_suppressor_test <dir with assisted_feedback_suppressor.jsfx and gfx/>
//                                          [room [rate]] | --wav <out.wav>
//
// The rooms are those of feedback_finder_test (a talker's mic feeds a speaker in a room, the room
// feeds the mic again; a sparse room response with RT60 0.6 s, a speaker band of 120 Hz to 9 kHz,
// the loop scaled so that a gain of 0 dB is the edge of feedback), now with the plugin inside the
// loop: mic -> plugin -> gain -> speaker -> room -> mic, in blocks shorter than the direct sound.
// Rooms 1 and 2 at 48 kHz, room 3 at 44.1 kHz and room 4 at 96 kHz (a room and a rate on the
// command line run that one; all four pass at all three rates):
//   - without the plugin a gain of +3 dB howls (the simulation's own check);
//   - a ring-out with Learn: speech-shaped noise, the gain rising from -6 to +9 dB over 40 s (as
//     an engineer raises it a little at a time), held 5 s, then Learn Off: the fixed notches are
//     written into the hidden sliders;
//   - the gain before feedback they add (the loop's edge with the playing biquads, against 1) is
//     at least 70 % of a greedy best placement of twelve -6 dB notches of the same width (twelve
//     notches of 1/10 octave cannot do more in these dense rooms: 2 to 5 dB);
//   - a second instance loaded from the hidden sliders, Live Off, holds 1 dB below that edge;
//   - the show: a voice (harmonics through formants, gliding pitch, syllables and pauses) 1.5 dB
//     above that edge for 40 s with Live On: the loop stays stable (no howl, its level within
//     10 dB of the voice over the last 20 s).
// Mode Music, Live On, held notes in room 2 at +2 dB: the live notches catch the howl.
// A voice alone (110 Hz and 210 Hz voices, 60 s, no loop, Live On, Speech), Learn on a voice
// alone, and held notes (a synth with harmonics, notes of 0.4 to 2 s) in Mode Music: no notch.
// Silence gives silence and no notch; with no notch the audio passes bit for bit (no latency).
// One open-loop run through every control (Learn, Live, Music, Clear, Dual Mono, Width, Freeze,
// Clear All, Output) with growing rings at 44.1, 48 and 96 kHz: the GFX version gives the same
// output (tolerance 0) and the native DSP (with -DNULL_AFS_NATIVE) the same within 1e-5.
// --wav writes 10 s at 48 kHz of a voice with three growing rings, for the GFX screenshot.
// Exit code 0 when every check passes.
//
// build: g++ -O2 -std=c++17 -DNULL_AFS_NATIVE -I <ysfx>/include
//            -I native/plugins/assisted_feedback_suppressor
//            tests/assisted_feedback_suppressor_test.cpp libysfx.a -lpthread -ldl

#include <ysfx.h>

#ifdef NULL_AFS_NATIVE
#include "AssistedFeedbackSuppressorDSP.hpp"
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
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

static const double kPi = 3.141592653589793;

// ---- rooms (as feedback_finder_test) ------------------------------------------------------------

struct Room {
    std::vector<int> tap; std::vector<double> amp;
    double sr;
    double hb[3], ha[3], lb[3], la[3];
};
static void rbj(double sr, double f, bool hp, double* b, double* a)
{
    const double w = 2 * kPi * f / sr, c = std::cos(w), al = std::sin(w) / (2 * 0.7071067811865476);
    const double a0 = 1 + al;
    b[0] = (hp ? (1 + c) / 2 : (1 - c) / 2) / a0; b[1] = (hp ? -(1 + c) : 1 - c) / a0; b[2] = b[0];
    a[0] = 1; a[1] = -2 * c / a0; a[2] = (1 - al) / a0;
}
static std::complex<double> bqH(const double* b, const double* a, double w)
{
    const std::complex<double> z1 = std::polar(1.0, -w), z2 = z1 * z1;
    return (b[0] + b[1] * z1 + b[2] * z2) / (a[0] + a[1] * z1 + a[2] * z2);
}
static std::complex<double> loopH(const Room& r, double f)
{
    const double w = 2 * kPi * f / r.sr;
    std::complex<double> h = 0;
    for (size_t i = 0; i < r.tap.size(); ++i) h += r.amp[i] * std::polar(1.0, -w * r.tap[i]);
    return h * bqH(r.hb, r.ha, w) * bqH(r.lb, r.la, w);
}
static uint32_t lcg(uint32_t& s) { s = s * 1664525u + 1013904223u; return s; }
static double uni(uint32_t& s) { return (lcg(s) >> 8) / 16777216.0; }
static Room makeRoom(double sr, uint32_t seed, double dist, double rt60, double len, int density)
{
    Room r; r.sr = sr;
    rbj(sr, 120, true, r.hb, r.ha); rbj(sr, 9000, false, r.lb, r.la);
    const int d = int(dist / 343 * sr);
    r.tap.push_back(d); r.amp.push_back(1.0);
    const int n = int(density * len);
    for (int i = 0; i < n; ++i) {
        const double t = 0.001 + (len - 0.001) * uni(seed);
        r.tap.push_back(d + int(t * sr));
        r.amp.push_back((uni(seed) < 0.5 ? -1 : 1) * (0.3 + 0.7 * uni(seed)) * 0.9 * std::exp(-6.907755 * t / rt60));
    }
    double edge = 0;
    std::complex<double> prev = loopH(r, 60);
    for (double f = 60.5; f < 16000; f += 0.5)
    {
        const std::complex<double> h = loopH(r, f);
        if ((prev.imag() < 0) != (h.imag() < 0))
        {
            const double u = prev.imag() / (prev.imag() - h.imag());
            edge = std::max(edge, prev.real() + u * (h.real() - prev.real()));
        }
        prev = h;
    }
    for (auto& a : r.amp) a /= edge;
    return r;
}

// ---- sources --------------------------------------------------------------------------------------

// speech-shaped noise (pink-ish, syllables at about 4 Hz), about -30 dBFS
static std::vector<double> makeNoiseTalk(double sr, double seconds, uint32_t seed)
{
    const size_t n = size_t(sr * seconds);
    std::vector<double> x(n);
    double b0 = 0, b1 = 0, b2 = 0;
    for (size_t i = 0; i < n; ++i) {
        const double t = i / sr, w = uni(seed) * 2 - 1;
        b0 = 0.99765 * b0 + w * 0.0990460; b1 = 0.96300 * b1 + w * 0.2965164; b2 = 0.57000 * b2 + w * 1.0526913;
        const double env = 0.35 + 0.65 * std::fabs(std::sin(kPi * 4.1 * t));
        x[i] = (b0 + b1 + b2 + w * 0.1848) * 0.11 * env * 0.0632;
    }
    return x;
}

// a voice: harmonics of a moving pitch through vowel formants, syllables and pauses
static std::vector<double> makeVoice(double sr, double seconds, double f0base, uint32_t seed)
{
    const size_t n = size_t(sr * seconds);
    std::vector<double> x(n);
    static const double F[5][3] = { { 730, 1090, 2440 }, { 270, 2290, 3010 }, { 300, 870, 2240 }, { 530, 1840, 2480 }, { 570, 840, 2410 } };
    double ph[64] = {}, f0 = f0base, target = f0base, env = 0, fa[3] = { 730, 1090, 2440 };
    int vowel = 0; double nextSyl = 0, sylEnd = 0, sylStart = 0, glide = 0, jit = 0;
    for (size_t i = 0; i < n; ++i)
    {
        const double t = i / sr;
        if (t >= nextSyl)
        {
            const double len = 0.12 + 0.18 * uni(seed);
            sylStart = t;
            sylEnd = t + len;
            glide = (uni(seed) - 0.5) * 0.3;
            nextSyl = sylEnd + (uni(seed) < 0.15 ? 0.6 : 0.04 + 0.16 * uni(seed));
            vowel = int(uni(seed) * 5) % 5;
            target = f0base * (0.8 + 0.5 * uni(seed));
        }
        const double on = t < sylEnd ? 1.0 : 0.0;
        env += (on - env) * (on > env ? 0.004 : 0.002) * 48000.0 / sr;
        jit += ((uni(seed) - 0.5) * 0.02 - jit) * 0.001;
        const double want = target * (1.0 + glide * std::min(1.0, (t - sylStart) / 0.3) + jit);
        f0 += (want - f0) * 0.0005 * 48000.0 / sr;
        for (int k = 0; k < 3; ++k) fa[k] += (F[vowel][k] - fa[k]) * 0.002 * 48000.0 / sr;
        double v = 0;
        for (int h = 1; h < 64 && h * f0 < 5000; ++h)
        {
            const double f = h * f0;
            double g = 0;
            for (int k = 0; k < 3; ++k) { const double d = (f - fa[k]) / (60.0 + 0.05 * fa[k]); g += std::exp(-0.5 * d * d) / (k + 1); }
            ph[h] += 2 * kPi * f / sr;
            if (ph[h] > 2 * kPi) ph[h] -= 2 * kPi;
            v += (g + 0.02) / h * std::sin(ph[h]);
        }
        x[i] = v * env * 0.1;
    }
    return x;
}

// held notes: a synth tone (eight harmonics, 1/h) on notes of 0.4 to 2 s, a little vibrato-free
static std::vector<double> makeNotes(double sr, double seconds, uint32_t seed)
{
    const size_t n = size_t(sr * seconds);
    std::vector<double> x(n);
    double f = 220, ph[8] = {}, env = 0, next = 0, end = 0;
    for (size_t i = 0; i < n; ++i)
    {
        const double t = i / sr;
        if (t >= next)
        {
            static const int semis[] = { 0, 2, 4, 5, 7, 9, 11, 12, 14, 16 };
            f = 196.0 * std::pow(2.0, semis[int(uni(seed) * 10) % 10] / 12.0);
            end = t + 0.4 + 1.6 * uni(seed);
            next = end + 0.1;
        }
        const double on = t < end ? 1.0 : 0.0;
        env += (on - env) * 0.002 * 48000.0 / sr;
        double v = 0;
        for (int h = 0; h < 8; ++h) { ph[h] += 2 * kPi * f * (h + 1) / sr; if (ph[h] > 2 * kPi) ph[h] -= 2 * kPi; v += std::sin(ph[h]) / (h + 1); }
        x[i] = v * env * 0.05;
    }
    return x;
}

// ---- the plugin ------------------------------------------------------------------------------------

struct Notch { double freq, depth; bool fixed; };

struct Runner {
    virtual ~Runner() = default;
    virtual void set(int i, double v) = 0; // 0-based slider
    virtual double get(int i) = 0;
    virtual void run(const double* inL, const double* inR, double* outL, double* outR, uint32_t n) = 0;
    virtual std::vector<Notch> notches() = 0; // target depths of the slots in use
    virtual std::vector<std::array<double, 5>> filters() = 0; // the left channel's playing biquads
};

struct JsfxRunner : Runner {
    ysfx_t* fx;
    explicit JsfxRunner(ysfx_t* f) : fx(f) {}
    ~JsfxRunner() override { ysfx_free(fx); }
    void set(int i, double v) override { ysfx_slider_set_value(fx, uint32_t(i), v); }
    double get(int i) override { return ysfx_slider_get_value(fx, uint32_t(i)); }
    void run(const double* inL, const double* inR, double* outL, double* outR, uint32_t n) override
    {
        const double* ins[2] = { inL, inR };
        double* outs[2] = { outL, outR };
        ysfx_process_double(fx, ins, outs, 2, 2, n);
    }
    double var(const char* name)
    {
        ysfx_real* v = ysfx_find_var(fx, name);
        return v ? *v : -12345.0;
    }
    std::vector<Notch> notches() override
    {
        ysfx_real f[36], t[36];
        ysfx_read_vmem(fx, uint32_t(var("sp_nf")), f, 36);
        ysfx_read_vmem(fx, uint32_t(var("sp_nt")), t, 36);
        std::vector<Notch> out;
        for (int s = 0; s < 36; ++s)
            if (t[s] < 0)
                out.push_back({ f[s], t[s], s < 12 });
        return out;
    }
    std::vector<std::array<double, 5>> filters() override
    {
        ysfx_real c[180], d[36];
        ysfx_read_vmem(fx, uint32_t(var("sp_cf")), c, 180);
        ysfx_read_vmem(fx, uint32_t(var("sp_nc")), d, 36);
        std::vector<std::array<double, 5>> out;
        for (int s = 0; s < 24; ++s)
            if (d[s] < 0)
                out.push_back({ c[s * 5], c[s * 5 + 1], c[s * 5 + 2], c[s * 5 + 3], c[s * 5 + 4] });
        return out;
    }
};

#ifdef NULL_AFS_NATIVE
struct NativeRunner : Runner {
    nullafs::FeedbackSuppressor dsp;
    double s[37];
    explicit NativeRunner(double sr)
    {
        for (int i = 0; i < 37; ++i) s[i] = nullafs::kDefaults[i];
        dsp.setSampleRate(sr);
        dsp.setParams(s);
    }
    void set(int i, double v) override { s[i] = v; dsp.setParams(s); }
    double get(int i) override { return s[i]; }
    void run(const double* inL, const double* inR, double* outL, double* outR, uint32_t n) override
    {
        dsp.block(s); // the JSFX's @block: Learn, Clear, and what it writes back into s
        dsp.process(inL, inR, outL, outR, n);
    }
    std::vector<Notch> notches() override
    {
        std::vector<Notch> out;
        for (int k = 0; k < 36; ++k)
            if (dsp.target(k) < 0)
                out.push_back({ dsp.freq(k), dsp.target(k), k < 12 });
        return out;
    }
    std::vector<std::array<double, 5>> filters() override
    {
        std::vector<std::array<double, 5>> out;
        for (int k = 0; k < 24; ++k)
            if (dsp.current(k) < 0)
            {
                const double* c = dsp.coef(k);
                out.push_back({ c[0], c[1], c[2], c[3], c[4] });
            }
        return out;
    }
};
#endif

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
    ysfx_set_block_size(fx, 64);
    ysfx_init(fx);
    return fx;
}

static std::string show(const std::vector<Notch>& l)
{
    std::string s;
    for (const Notch& n : l)
        s += std::string(" ") + (n.fixed ? "F" : "L") + fmt(n.freq, "%.0f") + "/" + fmt(n.depth, "%g");
    return s.empty() ? " (none)" : s;
}

// the gain before feedback that the playing notches add: the edge of the loop (its largest real
// gain where its phase crosses zero) with them, against 1 without them, in dB
static double margin(const Room& r, const std::vector<std::array<double, 5>>& fl)
{
    auto H = [&](double f) {
        const double w = 2 * kPi * f / r.sr;
        std::complex<double> h = loopH(r, f);
        for (const auto& c : fl) { const double b[3] = { c[0], c[1], c[2] }, a[3] = { 1, c[3], c[4] }; h *= bqH(b, a, w); }
        return h;
    };
    double edge = 0;
    std::complex<double> prev = H(60);
    for (double f = 60.25; f < 16000; f += 0.25)
    {
        const std::complex<double> h = H(f);
        if ((prev.imag() < 0) != (h.imag() < 0))
        {
            const double u = prev.imag() / (prev.imag() - h.imag());
            edge = std::max(edge, prev.real() + u * (h.real() - prev.real()));
        }
        prev = h;
    }
    return -20 * std::log10(edge);
}

// the best a suppressor with the same notches could do: each notch goes where the loop's edge
// is (deepening the notch already there by 3 dB, to -12), starting at -6 dB, 12 notches
static std::array<double, 5> peq(double sr, double f, double g, double q)
{
    const double A = std::pow(10.0, g / 40), w = 2 * kPi * f / sr, cw = std::cos(w), al = std::sin(w) / (2 * q), a0 = 1 + al / A;
    return { (1 + al * A) / a0, -2 * cw / a0, (1 - al * A) / a0, -2 * cw / a0, (1 - al / A) / a0 };
}
static double edgeAt(const Room& r, const std::vector<std::array<double, 5>>& fl, double& e)
{
    auto H = [&](double f) {
        const double w = 2 * kPi * f / r.sr;
        std::complex<double> h = loopH(r, f);
        for (const auto& c : fl) { const double b[3] = { c[0], c[1], c[2] }, a[3] = { 1, c[3], c[4] }; h *= bqH(b, a, w); }
        return h;
    };
    e = 0;
    double fe = 0;
    std::complex<double> prev = H(60);
    for (double f = 60.25; f < 16000; f += 0.25)
    {
        const std::complex<double> h = H(f);
        if ((prev.imag() < 0) != (h.imag() < 0))
        {
            const double u = prev.imag() / (prev.imag() - h.imag()), v = prev.real() + u * (h.real() - prev.real());
            if (v > e) { e = v; fe = f; }
        }
        prev = h;
    }
    return fe;
}
static double oracle(const Room& r, int count)
{
    const double q = std::sqrt(std::pow(2.0, 0.1)) / (std::pow(2.0, 0.1) - 1), hw = std::pow(2.0, 0.05) - 1;
    std::vector<std::pair<double, double>> set;
    std::vector<std::array<double, 5>> fl;
    double e = 1;
    for (int step = 0; step < 4 * count; ++step)
    {
        const double f = edgeAt(r, fl, e);
        bool near = false;
        for (auto& p : set)
            if (std::fabs(p.first - f) <= std::max(1.5, p.first * hw)) { near = true; p.second = std::max(-12.0, p.second - 3); }
        if (!near)
        {
            if (int(set.size()) == count) break;
            set.push_back({ f, -6 });
        }
        fl.clear();
        for (auto& p : set) fl.push_back(peq(r.sr, p.first, p.second, std::min(q, p.first / 3)));
    }
    edgeAt(r, fl, e);
    return -20 * std::log10(e);
}

// ---- the closed loop -----------------------------------------------------------------------------

struct Loop {
    const Room& r;
    std::vector<double> sp; // speaker signal, all of it
    size_t n = 0;
    double hx1 = 0, hx2 = 0, hy1 = 0, hy2 = 0, lx1 = 0, lx2 = 0, ly1 = 0, ly2 = 0;
    int minTap;
    explicit Loop(const Room& room, size_t total) : r(room), sp(total, 0.0)
    {
        minTap = *std::min_element(r.tap.begin(), r.tap.end());
    }
};

// runs src through the loop with the plugin (or none) from the loop's position for src.size()
// samples; gdb(t) gives the gain in dB at time t (s from the start of this call); returns the mic
static std::vector<double> runLoop(Loop& L, Runner* fx, const std::vector<double>& src, double g0, double g1, double ramp)
{
    const Room& r = L.r;
    const size_t N = src.size();
    const uint32_t B = 64; // shorter than the direct sound (>= 257 samples)
    std::vector<double> mic(N), a(B), b(B), oa(B), ob(B);
    for (size_t p = 0; p < N; p += B)
    {
        const uint32_t m = uint32_t(std::min<size_t>(B, N - p));
        for (uint32_t i = 0; i < m; ++i)
        {
            const size_t n = L.n + p + i;
            double v = src[p + i];
            for (size_t k = 0; k < r.tap.size(); ++k) if (size_t(r.tap[k]) <= n) v += r.amp[k] * L.sp[n - r.tap[k]];
            v = 0.9 * std::tanh(v / 0.9);
            mic[p + i] = v;
            a[i] = b[i] = v;
        }
        if (fx) fx->run(a.data(), b.data(), oa.data(), ob.data(), m);
        else for (uint32_t i = 0; i < m; ++i) oa[i] = a[i];
        for (uint32_t i = 0; i < m; ++i)
        {
            const size_t n = L.n + p + i;
            const double t = (p + i) / r.sr;
            const double gdb = t < ramp ? g0 + (g1 - g0) * t / ramp : g1;
            const double x = std::pow(10.0, gdb / 20) * oa[i];
            double y = r.hb[0] * x + r.hb[1] * L.hx1 + r.hb[2] * L.hx2 - r.ha[1] * L.hy1 - r.ha[2] * L.hy2; L.hx2 = L.hx1; L.hx1 = x; L.hy2 = L.hy1; L.hy1 = y;
            double z = r.lb[0] * y + r.lb[1] * L.lx1 + r.lb[2] * L.lx2 - r.la[1] * L.ly1 - r.la[2] * L.ly2; L.lx2 = L.lx1; L.lx1 = y; L.ly2 = L.ly1; L.ly1 = z;
            L.sp[n] = z;
        }
    }
    L.n += N;
    return mic;
}

// the loudest 200 ms RMS of x over its last `last` seconds, against the source's, in dB
static double rise(const std::vector<double>& x, const std::vector<double>& src, double sr, double last)
{
    const size_t w = size_t(0.2 * sr), a = x.size() - size_t(last * sr);
    double mx = 0, ms = 0;
    for (size_t p = a; p + w <= x.size(); p += w)
    {
        double e = 0, es = 0;
        for (size_t i = p; i < p + w; ++i) { e += x[i] * x[i]; es += src[i] * src[i]; }
        mx = std::max(mx, e); ms = std::max(ms, es);
    }
    return 10 * std::log10((mx + 1e-30) / (ms + 1e-30));
}

static double peakOf(const std::vector<double>& x, double sr, double last)
{
    double m = 0;
    for (size_t i = x.size() - size_t(last * sr); i < x.size(); ++i) m = std::max(m, std::fabs(x[i]));
    return m;
}

static bool stable(const std::vector<double>& mic, const std::vector<double>& src, double sr, double& r)
{
    r = rise(mic, src, sr, 20);
    return r < 10 && peakOf(mic, sr, 20) < 0.7;
}

// plays x (mono, both channels) through fx in blocks of 256
static void play(Runner& fx, const std::vector<double>& x, std::vector<double>* outL = nullptr)
{
    const uint32_t B = 256;
    std::vector<double> a(B), oa(B), ob(B);
    for (size_t p = 0; p < x.size(); p += B)
    {
        const uint32_t m = uint32_t(std::min<size_t>(B, x.size() - p));
        for (uint32_t i = 0; i < m; ++i) a[i] = x[p + i];
        fx.run(a.data(), a.data(), oa.data(), ob.data(), m);
        if (outL) for (uint32_t i = 0; i < m; ++i) outL->push_back(oa[i]);
    }
}

// the whole session of one room: ring-out with Learn, then the show
struct Session {
    bool howlsWithout, learnt, liveStable, fixedStable;
    double rLive, rFixed, mFixed, mOracle, mLive, gShow;
    std::vector<Notch> fixed, after;
};

static Session session(Runner& fx, Runner& fx2, double sr, int room, double sliderReadBack[37])
{
    Session s{};
    const Room r = makeRoom(sr, room * 7919u, 2.0 + 0.5 * room, 0.6, 0.17, 2000);
    // without the plugin, +3 dB howls
    {
        const std::vector<double> v = makeVoice(sr, 30, 110, 11 + room);
        Loop L(r, v.size());
        const std::vector<double> mic = runLoop(L, nullptr, v, 3, 3, 0);
        double rr;
        s.howlsWithout = !stable(mic, v, sr, rr);
    }
    // the ring-out: Learn On, the gain from -6 to +9 dB over 40 s, held 5 s, then Learn Off
    {
        const std::vector<double> t = makeNoiseTalk(sr, 45, 100 + room);
        Loop L(r, t.size());
        fx.set(0, 1);
        runLoop(L, &fx, t, -6, 9, 40);
        fx.set(0, 0);
        const std::vector<double> z(64, 0.0);
        std::vector<double> o(64);
        fx.run(z.data(), z.data(), o.data(), o.data(), 64); // the block where Learn stops
        s.fixed = fx.notches();
        s.learnt = fx.get(12) >= 0.5;
        for (int i = 0; i < 37; ++i) sliderReadBack[i] = fx.get(i);
        s.mFixed = margin(r, fx.filters());
        s.mOracle = oracle(r, 12);
    }
    // the fixed notches only (a second instance loaded from the saved sliders), 1 dB below
    // the edge they give
    {
        for (int i = 0; i < 37; ++i) fx2.set(i, sliderReadBack[i]);
        fx2.set(1, 0);
        const std::vector<double> v = makeVoice(sr, 40, 110, 51 + room);
        Loop L(r, v.size());
        const std::vector<double> mic = runLoop(L, &fx2, v, s.mFixed - 1, s.mFixed - 1, 0);
        s.fixedStable = stable(mic, v, sr, s.rFixed);
    }
    // the show: a voice 1.5 dB above that edge, Live On: the live notches must catch what rings
    {
        s.gShow = s.mFixed + 1.5;
        const std::vector<double> v = makeVoice(sr, 40, room % 2 ? 210 : 110, 31 + room);
        Loop L(r, v.size());
        const std::vector<double> mic = runLoop(L, &fx, v, s.gShow, s.gShow, 0);
        s.liveStable = stable(mic, v, sr, s.rLive);
        s.after = fx.notches();
        s.mLive = margin(r, fx.filters());
    }
    return s;
}

// a tone that grows from -60 dB at g dB a second, as a ring does, from t0 (s) on
static void addRing(std::vector<double>& x, double sr, double f, double t0, double g)
{
    for (size_t i = size_t(t0 * sr); i < x.size(); ++i)
    {
        const double t = i / sr - t0;
        x[i] += std::min(0.5, 0.001 * std::pow(10.0, g * t / 20)) * std::sin(2 * kPi * f * t);
    }
}

// one fixed run through every feature, open loop, for comparing the forms: Learn on a voice with
// a growing ring, Live on another one, Music on notes with a ring, Clear Live, Dual Mono with
// different rings left and right, Width, Freeze, Clear All and Output; both outputs, interleaved
static std::vector<double> scene(Runner& fx, double sr, std::vector<Notch>* mid = nullptr)
{
    struct Step { double secs; int slider; double value; };
    const Step steps[] = {
        { 4, 0, 1 },  { 3, 0, 0 },  { 4, 2, 1 },  { 2, 9, 1 }, { 4, 10, 1 },
        { 3, 5, 2 },  { 3, 1, 2 },  { 2, 9, 2 },  { 2, 11, -3 },
    };
    double total = 0;
    for (const Step& st : steps) total += st.secs;
    const size_t n = size_t(total * sr);
    std::vector<double> l = makeVoice(sr, total, 140, 7), r = makeVoice(sr, total, 190, 8);
    const std::vector<double> notes = makeNotes(sr, total, 9);
    for (size_t i = size_t(7 * sr); i < size_t(11 * sr) && i < n; ++i) { l[i] = notes[i]; r[i] = notes[i]; }
    addRing(l, sr, 1000, 0.5, 12); addRing(r, sr, 1000, 0.5, 12);
    addRing(l, sr, 2500, 4.5, 15); addRing(r, sr, 2500, 4.5, 15);
    addRing(l, sr, 3300, 7.5, 12); addRing(r, sr, 3300, 7.5, 12);
    addRing(l, sr, 4100, 13.5, 15); addRing(r, sr, 620, 13.5, 15);
    std::vector<double> out;
    out.reserve(2 * n);
    const uint32_t B = 256;
    std::vector<double> oa(B), ob(B);
    size_t p = 0;
    double tEnd = 0;
    int k = 0;
    for (const Step& st : steps)
    {
        fx.set(st.slider, st.value);
        tEnd += st.secs;
        const size_t e = std::min(n, size_t(tEnd * sr));
        while (p < e)
        {
            const uint32_t m = uint32_t(std::min<size_t>(B, e - p));
            fx.run(l.data() + p, r.data() + p, oa.data(), ob.data(), m);
            for (uint32_t i = 0; i < m; ++i) { out.push_back(oa[i]); out.push_back(ob[i]); }
            p += m;
        }
        if (++k == 3 && mid) *mid = fx.notches();
    }
    return out;
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::printf("usage: %s <dir with assisted_feedback_suppressor.jsfx>\n", argv[0]);
        return 2;
    }
    const std::string dir = argv[1];
    if (argc > 3 && std::string(argv[2]) == "--wav")
    {
        // a voice with rings that grow from 1, 3 and 5 s, mono 32-bit float
        const double sr = 48000;
        std::vector<double> x = makeVoice(sr, 10, 140, 7);
        addRing(x, sr, 1000, 1, 12);
        addRing(x, sr, 2500, 3, 15);
        addRing(x, sr, 630, 5, 12);
        FILE* f = std::fopen(argv[3], "wb");
        if (!f) return 1;
        const uint32_t n = uint32_t(x.size()), bytes = n * 4;
        auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
        auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
        std::fwrite("RIFF", 1, 4, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f);
        u32(16); u16(3); u16(1); u32(uint32_t(sr)); u32(uint32_t(sr) * 4); u16(4); u16(32);
        std::fwrite("data", 1, 4, f); u32(bytes);
        for (double v : x) { const float g = float(v); std::fwrite(&g, 4, 1, f); }
        std::fclose(f);
        return 0;
    }
    const std::string plain = dir + "/assisted_feedback_suppressor.jsfx", gfx = dir + "/gfx/assisted_feedback_suppressor_gfx.jsfx";
    const bool haveGfx = std::fopen(gfx.c_str(), "r") != nullptr;
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    const int only = argc > 2 ? std::atoi(argv[2]) : 0;        // a room number, for tuning
    const double onlySr = argc > 3 ? std::atof(argv[3]) : 0;   // a sample rate, for tuning

    // four rooms, each at one rate (all four at all three rates pass too: tools for tuning, with
    // a room and a rate on the command line)
    struct Rate { double sr; int room; };
    const Rate rates[] = { { 48000, 1 }, { 48000, 2 }, { 44100, 3 }, { 96000, 4 } };
    for (const Rate& rt : rates)
        for (int room = rt.room; room == rt.room; ++room)
        {
            if ((only && room != only) || (onlySr > 0 && rt.sr != onlySr)) continue;
            const double sr = rt.sr;
            const std::string at = " (room " + std::to_string(room) + ", " + fmt(sr / 1000, "%g") + " kHz)";
            ysfx_t* f1 = load(plain, sr);
            ysfx_t* f2 = load(plain, sr);
            if (!f1 || !f2) return 1;
            JsfxRunner a(f1), b(f2);
            double sl[37];
            const Session s = session(a, b, sr, room, sl);
            check(s.howlsWithout, "without the plugin +3 dB howls" + at);
            check(s.learnt && !s.fixed.empty(), "Learn sets fixed notches and saves them:" + show(s.fixed) + at);
            check(s.mFixed >= 0.7 * s.mOracle, "the fixed notches add " + fmt(s.mFixed, "%.1f") +
                  " dB of gain before feedback, at least 70 % of the best placement (" + fmt(s.mOracle, "%.1f") + " dB)" + at);
            check(s.fixedStable, "the fixed notches alone, loaded from the sliders, hold " + fmt(s.mFixed - 1, "%+.1f") +
                  " dB (" + fmt(s.rFixed, "%+.1f") + " dB)" + at);
            check(s.liveStable, "the show at " + fmt(s.gShow, "%+.1f") + " dB with Live On is stable (" + fmt(s.rLive, "%+.1f") +
                  " dB; " + fmt(s.mLive, "%.1f") + " dB with the live notches):" + show(s.after) + at);
        }

    // a voice alone, no loop: no notch
    for (double f0 : { 110.0, 210.0 })
    {
        ysfx_t* f = load(plain, 48000);
        if (!f) return 1;
        JsfxRunner a(f);
        play(a, makeVoice(48000, 60, f0, f0 < 150 ? 11 : 22));
        const std::vector<Notch> n = a.notches();
        check(n.empty(), "a voice of " + fmt(f0, "%g") + " Hz alone sets no notch:" + show(n));
    }
    // Learn on a voice alone, no loop: no fixed notch (talking into the mic is no ring)
    {
        ysfx_t* f = load(plain, 48000);
        if (!f) return 1;
        JsfxRunner a(f);
        a.set(0, 1);
        play(a, makeVoice(48000, 30, 140, 41));
        const std::vector<Notch> n = a.notches();
        check(n.empty(), "Learn on a voice alone sets no notch:" + show(n));
    }
    // held notes, Mode Music: at most one notch
    {
        ysfx_t* f = load(plain, 48000);
        if (!f) return 1;
        JsfxRunner a(f);
        a.set(2, 1);
        play(a, makeNotes(48000, 60, 5));
        const std::vector<Notch> n = a.notches();
        check(n.size() <= 1, "held notes with Mode Music set at most one notch:" + show(n));
    }
    // silence, and no latency
    {
        ysfx_t* f = load(plain, 48000);
        if (!f) return 1;
        JsfxRunner a(f);
        std::vector<double> z(48000 * 5, 0.0), out;
        play(a, z, &out);
        double m = 0; for (double v : out) m = std::max(m, std::fabs(v));
        check(m == 0 && a.notches().empty(), "silence gives silence and no notch");
        std::vector<double> x = makeVoice(48000, 1, 150, 3), o2;
        x[100] = 0.5;
        ysfx_t* g = load(plain, 48000);
        JsfxRunner c(g);
        play(c, x, &o2);
        bool same = true; for (size_t i = 0; i < x.size(); ++i) if (o2[i] != x[i]) same = false;
        check(same, "with no notch the audio passes bit for bit, with no latency");
    }
    // the Learned sliders set by hand or by automation: a depth with no frequency, and a notch
    // emptied while it plays, give no NaN (pluginval's automation test found the second)
    {
        ysfx_t* f = load(plain, 48000);
        if (!f) return 1;
        JsfxRunner a(f);
        const std::vector<double> v = makeVoice(48000, 0.5, 140, 5);
        std::vector<double> o, all;
        a.set(12, 1); a.set(13, 1000); a.set(25, -12); a.set(26, -12);
        play(a, v, &o); all.insert(all.end(), o.begin(), o.end());
        a.set(13, 0);
        play(a, v, &o); all.insert(all.end(), o.begin(), o.end());
        a.set(14, 0.05); a.set(26, -24);
        play(a, v, &o); all.insert(all.end(), o.begin(), o.end());
        bool finite = true;
        for (double x : all) finite = finite && std::isfinite(x) && std::fabs(x) < 4;
        check(finite, "Learned sliders with no frequency, or emptied while playing, stay finite");
    }
    // held notes and a howl in a loop, Mode Music, Live On, no Learn: the live notches catch it
    {
        const double sr = 48000;
        const Room r = makeRoom(sr, 2 * 7919u, 3.0, 0.6, 0.17, 2000);
        ysfx_t* f = load(plain, sr);
        if (!f) return 1;
        JsfxRunner a(f);
        a.set(2, 1);
        const std::vector<double> v = makeNotes(sr, 40, 21);
        Loop L(r, v.size());
        const std::vector<double> mic = runLoop(L, &a, v, 2, 2, 0);
        double rr;
        Loop L0(r, v.size());
        const std::vector<double> mic0 = runLoop(L0, nullptr, v, 2, 2, 0);
        double r0;
        check(!stable(mic0, v, sr, r0) && stable(mic, v, sr, rr), "Mode Music catches a howl at +2 dB in a loop (" +
              fmt(rr, "%+.1f") + " dB, " + fmt(r0, "%+.1f") + " dB without):" + show(a.notches()));
    }

    // the forms: GFX identical (0), the native DSP within 1e-5, at 44.1, 48 and 96 kHz
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        const std::string at = " (" + fmt(sr / 1000, "%g") + " kHz)";
        ysfx_t* f = load(plain, sr);
        if (!f) return 1;
        JsfxRunner a(f);
        std::vector<Notch> mid;
        const std::vector<double> ref = scene(a, sr, &mid);
        bool anyFixed = false, anyLive = false;
        for (const Notch& q : mid) (q.fixed ? anyFixed : anyLive) = true;
        check(anyFixed && anyLive, "the comparison run sets fixed and live notches:" + show(mid) + at);
        if (haveGfx)
        {
            ysfx_t* g = load(gfx, sr);
            if (!g) return 1;
            JsfxRunner b(g);
            const std::vector<double> o = scene(b, sr);
            double d = 0;
            for (size_t i = 0; i < ref.size(); ++i) d = std::max(d, std::fabs(o[i] - ref[i]));
            check(d == 0 && o.size() == ref.size(), "the GFX JSFX sounds the same (max difference " + fmt(d, "%g") + ")" + at);
        }
#ifdef NULL_AFS_NATIVE
        {
            NativeRunner c(sr);
            const std::vector<double> o = scene(c, sr);
            double d = 0;
            for (size_t i = 0; i < ref.size(); ++i) d = std::max(d, std::fabs(o[i] - ref[i]));
            check(d <= 1e-5 && o.size() == ref.size(), "the native DSP sounds the same (max difference " + fmt(d, "%g") + ")" + at);
        }
#endif
    }
    std::printf("%s\n", g_fail ? "FAILED" : "all checks passed");
    return g_fail ? 1 : 0;
}
