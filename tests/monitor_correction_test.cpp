// NULL JSFX - checks Assisted Monitor Correction against simulated rooms.
// SPDX-License-Identifier: MIT
//
// usage: monitor_correction_test <dir with assisted_monitor_correction.jsfx and gfx/>
//
// The plugin plays its sweep into a simulated room and hears it back on its input, as it would
// from a microphone: each speaker is a chain of biquads (the speaker's low end, the room's modes
// and a narrow null, a broad dip, its distance) summed into one microphone after 31 ms (the sound
// card and the air), plus noise at -80 dBFS. The plugin's output and the microphone are rounded
// to float, as a host gives them, so the JSFX and the native DSP see the same numbers.
//   - Learn Left finishes after the 11.5 s pass, sets Learn to Off and Mode to Mute, and counts
//     one position; the room's modes get cuts near their frequencies, the narrow null gets no
//     boost, nothing is boosted under the speaker's low end, the right speaker is untouched;
//   - played (Mode Correct), the modes come within 3 dB of the level at 1 kHz;
//   - Learn Both measures each speaker into its own bells;
//   - a second pass averages with the first (two positions), and a plugin loaded again starts a
//     new average;
//   - in a noisy room (white noise at -50 dBFS) the mode is still found;
//   - silence (no microphone) and a clipping microphone are refused; Learn Off stops a pass;
//     Clear removes the correction; at Amount 0 with Target Flat the plugin is transparent;
//   - the GFX version learns the same values;
//   - the native DSP (native/plugins/assisted_monitor_correction) learns the same values from the
//     same room, sounds the same while it measures and afterwards (1e-5).
// Exit code 0 when every check passes.
//
// build: g++ -O2 -std=c++17 -I <ysfx>/include -I native/common
//            -I native/plugins/assisted_monitor_correction tests/monitor_correction_test.cpp
//            libysfx.a -lpthread -ldl

#include <ysfx.h>

#include "AssistedMonitorCorrectionDSP.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

static int g_fail = 0;
static constexpr double kSr = 48000;
static constexpr uint32_t kBlock = 64;
static constexpr int kSliders = nullassistedmc::kNumValues;

static void check(bool ok, const std::string& what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok)
        ++g_fail;
}

static std::string fmt(double v)
{
    char b[32];
    std::snprintf(b, sizeof(b), "%.2f", v);
    return b;
}

static ysfx_t* load(const std::string& path)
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
    ysfx_set_sample_rate(fx, kSr);
    ysfx_set_block_size(fx, 512);
    ysfx_init(fx);
    return fx;
}

// ---- the room ---------------------------------------------------------------------------------

struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    double run(double x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    double db(double f) const
    {
        const double w = 2 * M_PI * f / kSr, c1 = std::cos(w), c2 = std::cos(2 * w);
        const double n = b0 * b0 + b1 * b1 + b2 * b2 + 2 * (b0 * b1 + b1 * b2) * c1 + 2 * b0 * b2 * c2;
        const double d = 1 + a1 * a1 + a2 * a2 + 2 * (a1 + a1 * a2) * c1 + 2 * a2 * c2;
        return 10 * std::log10(n / d);
    }
};

static Biquad peaking(double f, double g, double q)
{
    const double a = std::pow(10.0, g / 40), w = 2 * M_PI * f / kSr, al = std::sin(w) / (2 * q), a0 = 1 + al / a;
    Biquad b;
    b.b0 = (1 + al * a) / a0;
    b.b1 = -2 * std::cos(w) / a0;
    b.b2 = (1 - al * a) / a0;
    b.a1 = b.b1;
    b.a2 = (1 - al / a) / a0;
    return b;
}

static Biquad highpass(double f, double q)
{
    const double w = 2 * M_PI * f / kSr, al = std::sin(w) / (2 * q), c = std::cos(w), a0 = 1 + al;
    Biquad b;
    b.b0 = (1 + c) / 2 / a0;
    b.b1 = -(1 + c) / a0;
    b.b2 = b.b0;
    b.a1 = -2 * c / a0;
    b.a2 = (1 - al) / a0;
    return b;
}

struct Speaker {
    std::vector<Biquad> f;
    double gain = 1;
    double run(double x)
    {
        for (Biquad& b : f)
            x = b.run(x);
        return x * gain;
    }
    double db(double fr) const
    {
        double d = 20 * std::log10(gain);
        for (const Biquad& b : f)
            d += b.db(fr);
        return d;
    }
};

// left: low end 45 Hz, modes +10 dB at 63 Hz and +6 dB at 125 Hz, a narrow null at 90 Hz, a broad
// dip at 3 kHz; right: low end 50 Hz, modes +8 dB at 50 Hz and +5 dB at 200 Hz
static Speaker roomLeft(double mode63 = 10)
{
    Speaker s;
    s.f = { highpass(45, 0.7), peaking(63, mode63, 5), peaking(125, 6, 4), peaking(90, -15, 10), peaking(3000, -3, 0.8) };
    s.gain = std::pow(10.0, -6.0 / 20);
    return s;
}

static Speaker roomRight()
{
    Speaker s;
    s.f = { highpass(50, 0.7), peaking(50, 8, 4), peaking(200, 5, 3) };
    s.gain = std::pow(10.0, -7.0 / 20);
    return s;
}

// the plugin's outputs through both speakers into one microphone, 31 ms later, plus noise
struct Room {
    Speaker l, r;
    double extra = 1;      // the microphone's gain (clipping test)
    bool silent = false;   // no microphone
    double noiseAmp = 0.0001; // -80 dBFS
    std::vector<double> line = std::vector<double>(4096, 0.0);
    size_t pos = 0;
    static constexpr size_t kDelay = 1488;
    uint32_t seed = 12345;
    double noise()
    {
        seed = uint32_t((uint64_t(seed) * 16807) % 2147483647);
        return (double(seed) / 2147483647.0 * 2 - 1) * noiseAmp;
    }
    // the microphone now
    double mic() const { return line[pos]; }
    // the plugin's output now goes into the room
    void feed(double ol, double orr)
    {
        const double v = silent ? 0.0 : (l.run(ol) + r.run(orr)) * extra + noise();
        line[(pos + kDelay) % line.size()] = v;
        line[pos] = 0;
        pos = (pos + 1) % line.size();
    }
};

// ---- running the plugin in the room ---------------------------------------------------------

struct Runner {
    virtual ~Runner() = default;
    virtual void set(int i, double v) = 0;
    virtual double get(int i) = 0;
    // one block: in -> out (doubles that hold floats)
    virtual void run(const double* inL, const double* inR, double* outL, double* outR, uint32_t n) = 0;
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
        for (uint32_t i = 0; i < n; ++i)
        {
            outL[i] = double(float(outL[i]));
            outR[i] = double(float(outR[i]));
        }
    }
};

struct NativeRunner : Runner {
    std::unique_ptr<nullassistedmc::AssistedMonitorCorrectionProcessor> dsp =
        std::make_unique<nullassistedmc::AssistedMonitorCorrectionProcessor>();
    NativeRunner() { dsp->setSampleRate(kSr); }
    void set(int i, double v) override
    {
        dsp->s[i] = v;
        dsp->update();
    }
    double get(int i) override { return dsp->s[i]; }
    void run(const double* inL, const double* inR, double* outL, double* outR, uint32_t n) override
    {
        float il[kBlock], ir[kBlock], ol[kBlock], orr[kBlock];
        for (uint32_t i = 0; i < n; ++i)
        {
            il[i] = float(inL[i]);
            ir[i] = float(inR[i]);
        }
        dsp->block();
        dsp->process(il, ir, ol, orr, n);
        for (uint32_t i = 0; i < n; ++i)
        {
            outL[i] = ol[i];
            outR[i] = orr[i];
        }
    }
};

// `seconds` in the room; the microphone is on both inputs; returns the outputs (interleaved)
static std::vector<double> inRoom(Runner& p, Room& room, double seconds)
{
    const size_t n = size_t(seconds * kSr);
    std::vector<double> out;
    out.reserve(2 * n);
    double il[kBlock], ir[kBlock], ol[kBlock], orr[kBlock];
    for (size_t at = 0; at < n; at += kBlock)
    {
        const uint32_t m = uint32_t(std::min<size_t>(kBlock, n - at));
        // the microphone for this block was played into the room more than a block ago
        for (uint32_t i = 0; i < m; ++i)
        {
            il[i] = ir[i] = double(float(room.line[(room.pos + i) % room.line.size()]));
        }
        p.run(il, ir, ol, orr, m);
        for (uint32_t i = 0; i < m; ++i)
        {
            room.feed(ol[i], orr[i]);
            out.push_back(ol[i]);
            out.push_back(orr[i]);
        }
    }
    return out;
}

// the plugin's gain (dB) on channel c for a sine at f, after it settles
static double sineGain(Runner& p, double f, int c = 0)
{
    const size_t n = size_t(1.0 * kSr);
    double il[kBlock], ir[kBlock], ol[kBlock], orr[kBlock];
    double si = 0, so = 0;
    for (size_t at = 0; at < n; at += kBlock)
    {
        for (uint32_t i = 0; i < kBlock; ++i)
            il[i] = ir[i] = double(float(0.1 * std::sin(2 * M_PI * f * double(at + i) / kSr)));
        p.run(il, ir, ol, orr, kBlock);
        if (at >= n / 2)
            for (uint32_t i = 0; i < kBlock; ++i)
            {
                si += il[i] * il[i];
                so += c ? orr[i] * orr[i] : ol[i] * ol[i];
            }
    }
    return 10 * std::log10(so / si);
}

static int bellOf(int c, int b) { return nullassistedmc::bellSlider(c, b); }

// the bell of channel c nearest to f within a sixth of an octave (-1: none)
static int bellNear(Runner& p, int c, double f)
{
    int best = -1;
    double bd = 1.0 / 6;
    for (int b = 0; b < 8; ++b)
    {
        const double g = p.get(bellOf(c, b) + 1);
        if (g == 0)
            continue;
        const double d = std::fabs(std::log2(p.get(bellOf(c, b)) / f));
        if (d <= bd)
        {
            bd = d;
            best = b;
        }
    }
    return best;
}

static void learn(Runner& p, Room& room, int which)
{
    p.set(0, which);
    inRoom(p, room, which == 3 ? 24.0 : 12.0);
}

static std::string dump(Runner& p, int c)
{
    std::string s;
    for (int b = 0; b < 8; ++b)
        if (p.get(bellOf(c, b) + 1) != 0)
            s += " " + fmt(p.get(bellOf(c, b))) + "Hz/" + fmt(p.get(bellOf(c, b) + 1)) + "dB/Q" + fmt(p.get(bellOf(c, b) + 2));
    return s;
}

static void testLearn(const std::string& dir)
{
    const std::string path = dir + "/assisted_monitor_correction.jsfx";
    ysfx_t* fx = load(path);
    if (!fx)
        return;
    JsfxRunner p(fx);
    Room room;
    room.l = roomLeft();
    room.r = roomRight();
    learn(p, room, 1);
    std::printf("     left bells:%s; low end %g Hz\n", dump(p, 0).c_str(), p.get(58));
    check(p.get(0) == 0, "Learn returns to Off after the pass");
    check(p.get(6) == 2, "Mode goes to Mute after Learn");
    check(p.get(8) == 1 && p.get(9) == 0, "one position on the left, none on the right");
    int b63 = bellNear(p, 0, 63), b125 = bellNear(p, 0, 125);
    check(b63 >= 0 && p.get(bellOf(0, b63) + 1) <= -6,
          "the +10 dB mode at 63 Hz gets a cut of 6 dB or more" + (b63 >= 0 ? " (" + fmt(p.get(bellOf(0, b63) + 1)) + " dB)" : std::string(" (none)")));
    check(b125 >= 0 && p.get(bellOf(0, b125) + 1) <= -3,
          "the +6 dB mode at 125 Hz gets a cut of 3 dB or more" + (b125 >= 0 ? " (" + fmt(p.get(bellOf(0, b125) + 1)) + " dB)" : std::string(" (none)")));
    bool nullFilled = false, boostLow = false, rightTouched = false;
    for (int b = 0; b < 8; ++b)
    {
        const double f = p.get(bellOf(0, b)), g = p.get(bellOf(0, b) + 1);
        if (f >= 78 && f <= 104 && g > 1)
            nullFilled = true;
        if (f < p.get(58) && g > 0)
            boostLow = true;
        if (p.get(bellOf(1, b) + 1) != 0)
            rightTouched = true;
    }
    check(!nullFilled, "the narrow null at 90 Hz is not boosted");
    check(p.get(58) >= 30 && p.get(58) <= 60, "the speaker's low end reads 30-60 Hz (" + fmt(p.get(58)) + ")");
    check(!boostLow, "nothing is boosted under the low end");
    check(!rightTouched, "the right speaker's bells stay at 0 dB");

    // played: the modes come within 3 dB of the level at 1 kHz
    p.set(6, 0);
    const double ref = sineGain(p, 1000) + room.l.db(1000);
    double worst = 0, before = 0;
    for (double f : { 63.0, 125.0 })
    {
        worst = std::max(worst, std::fabs(sineGain(p, f) + room.l.db(f) - ref));
        before = std::max(before, std::fabs(room.l.db(f) - room.l.db(1000)));
    }
    check(worst <= 3, "corrected, the modes are within 3 dB of 1 kHz (" + fmt(worst) + " dB, " + fmt(before) + " dB before)");

    // a second pass, with the 63 Hz mode at +4 dB: the average is between the two
    const double g1 = b63 >= 0 ? p.get(bellOf(0, b63) + 1) : 0;
    Room room2;
    room2.l = roomLeft(4);
    room2.r = roomRight();
    learn(p, room2, 1);
    const int b63b = bellNear(p, 0, 63);
    const double g2 = b63b >= 0 ? p.get(bellOf(0, b63b) + 1) : 0;
    check(p.get(8) == 2, "a second pass counts two positions");
    check(g2 > g1 && g2 < -1, "the averaged cut at 63 Hz is smaller than the first (" + fmt(g1) + " -> " + fmt(g2) + " dB)");

    // Learn Off during a pass stops it and keeps the correction
    p.set(6, 0);
    p.set(0, 2);
    inRoom(p, room, 3.0);
    p.set(0, 0);
    inRoom(p, room, 10.0);
    check(p.get(9) == 0 && p.get(8) == 2 && p.get(6) == 0, "Learn Off during a pass changes nothing");

    // Clear
    p.set(0, 4);
    inRoom(p, room, 0.1);
    bool zero = p.get(0) == 0 && p.get(8) == 0 && p.get(9) == 0;
    for (int c = 0; c < 2; ++c)
        for (int b = 0; b < 8; ++b)
            zero = zero && p.get(bellOf(c, b) + 1) == 0;
    check(zero, "Clear removes every bell and position and returns to Off");
}

static void testRefusals(const std::string& dir)
{
    const std::string path = dir + "/assisted_monitor_correction.jsfx";
    {
        ysfx_t* fx = load(path);
        if (!fx)
            return;
        JsfxRunner p(fx);
        Room room;
        room.l = roomLeft();
        room.r = roomRight();
        room.silent = true;
        learn(p, room, 1);
        check(p.get(0) == 0 && p.get(8) == 0 && p.get(6) == 0, "no microphone: the pass is refused, Mode unchanged");
    }
    {
        ysfx_t* fx = load(path);
        if (!fx)
            return;
        JsfxRunner p(fx);
        Room room;
        room.l = roomLeft();
        room.r = roomRight();
        room.extra = 100;
        learn(p, room, 1);
        check(p.get(0) == 0 && p.get(8) == 0, "a clipping microphone: the pass is refused");
    }
    {
        // Both, then a plugin loaded again with the same sliders starts a new average
        ysfx_t* fx = load(path);
        if (!fx)
            return;
        JsfxRunner p(fx);
        Room room;
        room.l = roomLeft();
        room.r = roomRight();
        learn(p, room, 3);
        std::printf("     right bells:%s; low end %g Hz\n", dump(p, 1).c_str(), p.get(59));
        const int b50 = bellNear(p, 1, 50);
        check(p.get(8) == 1 && p.get(9) == 1, "Both measures both speakers");
        // the mode sits on the speaker's roll-off: it stands about 5 dB over 1 kHz there
        check(b50 >= 0 && p.get(bellOf(1, b50) + 1) <= -2.5,
              "the right speaker's 50 Hz mode (" + fmt(room.r.db(50) - room.r.db(1000)) + " dB over 1 kHz) gets its own cut");
        p.set(6, 0);
        const double rr = std::fabs(sineGain(p, 50, 1) + room.r.db(50) - sineGain(p, 1000, 1) - room.r.db(1000));
        check(rr <= 3, "corrected, the right speaker at 50 Hz is within 3 dB of 1 kHz (" + fmt(rr) + " dB)");
        std::vector<double> keep(kSliders);
        for (int i = 0; i < kSliders; ++i)
            keep[i] = p.get(i);
        ysfx_t* fx2 = load(path);
        JsfxRunner p2(fx2);
        for (int i = 0; i < kSliders; ++i)
            p2.set(i, keep[i]);
        learn(p2, room, 1);
        check(p2.get(8) == 1, "after loading again, the next Learn starts a new average");
    }
    {
        // a noisy room: white noise at -50 dBFS on the microphone
        ysfx_t* fx = load(path);
        if (!fx)
            return;
        JsfxRunner p(fx);
        Room room;
        room.l = roomLeft();
        room.r = roomRight();
        room.noiseAmp = 0.0055;
        learn(p, room, 1);
        const int b63 = bellNear(p, 0, 63);
        std::printf("     noisy room, left bells:%s\n", dump(p, 0).c_str());
        check(p.get(8) == 1 && b63 >= 0 && p.get(bellOf(0, b63) + 1) <= -5, "in a noisy room (-50 dBFS) the 63 Hz mode still gets its cut");
    }
    {
        // transparent at Amount 0, Target Flat
        ysfx_t* fx = load(path);
        if (!fx)
            return;
        JsfxRunner p(fx);
        Room room;
        room.l = roomLeft();
        room.r = roomRight();
        learn(p, room, 1);
        p.set(6, 0);
        p.set(4, 0);
        const double g = std::max(std::fabs(sineGain(p, 63)), std::fabs(sineGain(p, 2000)));
        check(g < 0.001, "Amount 0 with Target Flat is transparent (" + fmt(g) + " dB)");
    }
}

static void testGfx(const std::string& dir)
{
    ysfx_t* a = load(dir + "/assisted_monitor_correction.jsfx");
    ysfx_t* b = load(dir + "/gfx/assisted_monitor_correction_gfx.jsfx");
    if (!a || !b)
        return;
    JsfxRunner pa(a), pb(b);
    Room ra, rb;
    ra.l = rb.l = roomLeft();
    ra.r = rb.r = roomRight();
    learn(pa, ra, 3);
    learn(pb, rb, 3);
    int diff = 0;
    for (int i = 0; i < kSliders; ++i)
        diff += pa.get(i) != pb.get(i);
    check(diff == 0, "the GFX version learns the same values (" + std::to_string(diff) + " differ)");
}

static void testNative(const std::string& dir)
{
    ysfx_t* fx = load(dir + "/assisted_monitor_correction.jsfx");
    if (!fx)
        return;
    JsfxRunner j(fx);
    NativeRunner nat;
    Room rj, rn;
    rj.l = rn.l = roomLeft();
    rj.r = rn.r = roomRight();
    j.set(0, 3);
    nat.set(0, 3);
    std::vector<double> oj = inRoom(j, rj, 24.0), on = inRoom(nat, rn, 24.0);
    double md = 0;
    for (size_t i = 0; i < oj.size(); ++i)
        md = std::max(md, std::fabs(oj[i] - on[i]));
    check(md <= 1e-5, "native: the sweeps match the JSFX (max diff " + std::to_string(md) + ")");
    int diff = 0;
    std::string which;
    for (int i = 0; i < kSliders; ++i)
        if (j.get(i) != nat.get(i))
        {
            ++diff;
            which += " slider" + std::to_string(i + 1) + " " + std::to_string(j.get(i)) + "/" + std::to_string(nat.get(i));
        }
    check(diff == 0, "native: learns the same values as the JSFX (" + std::to_string(diff) + " differ" + which + ")");
    // and sounds the same with them: noise through Mode Correct, Range Full, Target Warm
    for (Runner* r : { static_cast<Runner*>(&j), static_cast<Runner*>(&nat) })
    {
        r->set(6, 0);
        r->set(2, 1);
        r->set(1, 2);
    }
    uint32_t seed = 777;
    double il[kBlock], ir[kBlock], a[kBlock], b[kBlock], c[kBlock], d[kBlock];
    md = 0;
    for (int blk = 0; blk < int(kSr / kBlock); ++blk)
    {
        for (uint32_t i = 0; i < kBlock; ++i)
        {
            seed = uint32_t((uint64_t(seed) * 16807) % 2147483647);
            il[i] = double(float((double(seed) / 2147483647.0 * 2 - 1) * 0.3));
            ir[i] = double(float(il[i] * 0.5));
        }
        j.run(il, ir, a, b, kBlock);
        nat.run(il, ir, c, d, kBlock);
        for (uint32_t i = 0; i < kBlock; ++i)
            md = std::max(md, std::max(std::fabs(a[i] - c[i]), std::fabs(b[i] - d[i])));
    }
    check(md <= 1e-5, "native: the correction sounds the same (max diff " + std::to_string(md) + ")");
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf(stderr, "usage: %s <dir>\n", argv[0]);
        return 2;
    }
    const std::string dir = argv[1];
    testLearn(dir);
    testRefusals(dir);
    testGfx(dir);
    testNative(dir);
    std::printf("monitor_correction_test: %d failed\n", g_fail);
    return g_fail ? 1 : 0;
}
