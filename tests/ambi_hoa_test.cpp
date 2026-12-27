// NULL JSFX - checks the Ambisonics plugins up to third order (Ambi HOA).
// SPDX-License-Identifier: MIT
//
// usage: ambi_hoa_test <dir with the ambi_hoa_*.jsfx, ambi_*.jsfx and gfx/>
//
// Ambi HOA Encoder:
//   - the 16 channels of a source at 50 directions, Order 3, Spread 0, against the real SN3D
//     spherical harmonics computed here another way (associated Legendre functions by their
//     recurrence, no Condon-Shortley phase), within 1e-12;
//   - Order 1 and 2 leave the channels above the order silent;
//   - Order 1 equals NULL Ambi Encoder to the bit (Mono and Stereo, Width, Spread, Output, moving);
//   - Spread keeps the N3D energy of a plane wave at (Order + 1)^2 at every order;
//   - the 24 virtual speakers of Ambi HOA Binaural are a spherical 7-design: the harmonics of
//     degree 1 to 7 sum to 0 over them, so the products of two harmonics up to degree 3 average
//     to their integral (orthogonality, 1e-12).
// Ambi HOA Binaural:
//   - Order 1 equals NULL Ambi Binaural within 1e-12 on the same first-order input (Basic and
//     max-rE, Room, Head Size);
//   - a plane wave's feeds sum to W at every order and decoder;
//   - head tracking: 7- and 14-bit CC on Omni and on channel 3 give the expected angles (the
//     middle value is 0, CC on another channel is ignored), Invert flips them, Centre takes the
//     pose as straight ahead and goes back to Off;
//   - Tracking Off with a stream of CC renders the same as no MIDI (bit for bit), and MIDI passes;
//   - a head turned by h (yaw, then pitch and roll too) hears a source at a where a still head
//     hears it at a - h: the rendered output after the glide matches within 1e-9 at Order 3;
//   - the decoder rebuilds glide: a head jump of 90 degrees makes no step larger than the
//     signal's own.
// GFX versions: tolerance 0 against the plain JSFX at 44.1, 48 and 96 kHz through every control.
// Ambi HOA Rotator:
//   - 200 rotations and mirrors of a plane wave at Order 3 equal the plane wave from the turned
//     direction (1e-12); every degree keeps its energy while the rotation moves;
//   - Order 1 equals NULL Ambi Rotator (1e-12); the channels above the order are silent;
//   - N3D in and out; a tracked yaw turns the field the other way; the tracked rotation into
//     Ambi HOA Binaural equals the Binaural tracking the same pose;
//   - Tracking Off with CC = no MIDI (bit for bit), MIDI passes, Centre goes back to Off (also for
//     Ambi Rotator, whose head tracking equals Ambi HOA Rotator's at Order 1).
// Ambi HOA Decoder:
//   - Order 1 equals NULL Ambi Decoder on every layout (1e-12), pins 13 to 16 silent but in 9.1.6;
//   - over 1000 directions at ear level and above, Order 3 max-rE: the energy within 3 dB and the
//     rE azimuth within 10 degrees up to 30 degrees up, on 7.1.4 and 9.1.6 (the measured spread
//     is printed); 9.1.6 puts a source at -60 on Lw (pin 15) and one high at 90 on Rtm (pin 14).
// Native DSP (with -DNULL_HOA_NATIVE): the same within 1e-5 (MIDI at block start, as the JSFX).
// Exit code 0 when every check passes.
//
// build: g++ -O2 -std=c++17 [-DNULL_HOA_NATIVE -I native/common -I native/plugins/ambi_hoa_encoder
//            -I native/plugins/ambi_hoa_binaural -I native/plugins/ambi_hoa_rotator
//            -I native/plugins/ambi_hoa_decoder -I native/plugins/ambi_rotator] -I <ysfx>/include tests/ambi_hoa_test.cpp
//            libysfx.a -lpthread -ldl

#include <ysfx.h>

#ifdef NULL_HOA_NATIVE
#include "AmbiHoaEncoderDSP.hpp"
#include "AmbiHoaBinauralDSP.hpp"
#include "AmbiHoaEncoderSliders.hpp"
#include "AmbiHoaBinauralSliders.hpp"
#include "AmbiHoaRotatorDSP.hpp"
#include "AmbiHoaRotatorSliders.hpp"
#include "AmbiHoaDecoderDSP.hpp"
#include "AmbiHoaDecoderSliders.hpp"
#include "AmbiRotatorDSP.hpp"
#include "AmbiRotatorSliders.hpp"
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

static int g_fail = 0;
static const double kPi = 3.141592653589793;

static void check(bool ok, const std::string& what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok)
        ++g_fail;
}

static std::string fmt(double v, const char* f = "%.3g")
{
    char b[48];
    std::snprintf(b, sizeof(b), f, v);
    return b;
}

static ysfx_t* load(const std::string& path, double sr, uint32_t block = 64)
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
    ysfx_set_block_size(fx, block);
    ysfx_init(fx);
    return fx;
}

// @slider runs before the first block: one block of silence there
static void settle(ysfx_t* fx)
{
    std::vector<ysfx_real> z(64 * 16);
    std::vector<const ysfx_real*> pi(16);
    std::vector<ysfx_real*> po(16);
    std::vector<std::vector<ysfx_real>> o(16, std::vector<ysfx_real>(64));
    for (int c = 0; c < 16; ++c)
    {
        pi[c] = z.data() + 64 * c;
        po[c] = o[c].data();
    }
    ysfx_process_double(fx, pi.data(), po.data(), 16, 16, 64);
}

static double var(ysfx_t* fx, const char* name)
{
    ysfx_real* v = ysfx_find_var(fx, name);
    return v ? *v : NAN;
}

// ---- the harmonics, computed another way ------------------------------------------------------

static double fact(int n) { double f = 1; for (int i = 2; i <= n; ++i) f *= i; return f; }

// P_l^m(x) without the Condon-Shortley phase, m >= 0
static double legendre(int l, int m, double x)
{
    double pmm = 1, s = std::sqrt(std::max(0.0, 1 - x * x));
    for (int i = 1; i <= m; ++i)
        pmm *= (2 * i - 1) * s;
    if (l == m)
        return pmm;
    double pm1 = x * (2 * m + 1) * pmm;
    if (l == m + 1)
        return pm1;
    double pl = 0;
    for (int ll = m + 2; ll <= l; ++ll)
    {
        pl = (x * (2 * ll - 1) * pm1 - (ll + m - 1) * pmm) / (ll - m);
        pmm = pm1;
        pm1 = pl;
    }
    return pl;
}

// the SN3D harmonic of ACN channel c at azimuth az, elevation el (degrees, the suite's azimuth:
// negative to the left)
static double sn3d(int c, double az, double el)
{
    const int l = int(std::floor(std::sqrt(double(c)))), m = c - l * l - l, am = std::abs(m);
    const double phi = -az * kPi / 180, th = el * kPi / 180;
    const double n = std::sqrt((m == 0 ? 1.0 : 2.0) * fact(l - am) / fact(l + am));
    const double p = legendre(l, am, std::sin(th));
    return n * p * (m >= 0 ? std::cos(am * phi) : std::sin(am * phi));
}

// ---- runners ------------------------------------------------------------------------------------

struct Midi { uint32_t at; uint8_t b0, b1, b2; };

// a plugin with nin inputs and nout outputs, run in blocks with MIDI at block start
struct Runner {
    virtual ~Runner() {}
    virtual void set(int i, double v) = 0;
    virtual double get(int i) = 0;
    // one block of n samples: in[c][k], out[c][k]; the MIDI goes in before it
    virtual void block(const std::vector<std::vector<double>>& in, std::vector<std::vector<double>>& out,
                       size_t off, uint32_t n, const std::vector<Midi>& midi, std::vector<Midi>* midiOut) = 0;
};

struct JsfxRunner : Runner {
    ysfx_t* fx;
    explicit JsfxRunner(ysfx_t* f) : fx(f) {}
    ~JsfxRunner() override { ysfx_free(fx); }
    void set(int i, double v) override { ysfx_slider_set_value(fx, uint32_t(i), v); }
    double get(int i) override { return ysfx_slider_get_value(fx, uint32_t(i)); }
    void block(const std::vector<std::vector<double>>& in, std::vector<std::vector<double>>& out,
               size_t off, uint32_t n, const std::vector<Midi>& midi, std::vector<Midi>* midiOut) override
    {
        for (const Midi& m : midi)
        {
            uint8_t d[3] = { m.b0, m.b1, m.b2 };
            ysfx_midi_event_t e {};
            e.bus = 0;
            e.offset = 0;
            e.size = 3;
            e.data = d;
            ysfx_send_midi(fx, &e);
        }
        const size_t ni = in.size(), no = out.size();
        std::vector<std::vector<ysfx_real>> bi(ni, std::vector<ysfx_real>(n)), bo(no, std::vector<ysfx_real>(n));
        std::vector<const ysfx_real*> pi(ni);
        std::vector<ysfx_real*> po(no);
        for (size_t c = 0; c < ni; ++c)
        {
            for (uint32_t k = 0; k < n; ++k)
                bi[c][k] = in[c][off + k];
            pi[c] = bi[c].data();
        }
        for (size_t c = 0; c < no; ++c)
            po[c] = bo[c].data();
        ysfx_process_double(fx, pi.data(), po.data(), uint32_t(ni), uint32_t(no), n);
        for (size_t c = 0; c < no; ++c)
            for (uint32_t k = 0; k < n; ++k)
                out[c][off + k] = bo[c][k];
        ysfx_midi_event_t e;
        while (ysfx_receive_midi(fx, &e))
            if (midiOut && e.size == 3)
                midiOut->push_back({ e.offset, e.data[0], e.data[1], e.data[2] });
    }
};

// runs a whole signal; at[k] steps (sample, slider, value) and MIDI (sample) go in before the
// block that starts at or after their time
struct Step { size_t at; int slider; double value; };

static std::vector<std::vector<double>> render(Runner& r, const std::vector<std::vector<double>>& in, size_t nout,
                                                uint32_t block, const std::vector<Step>& steps = {},
                                                const std::vector<Midi>& midi = {}, std::vector<Midi>* midiOut = nullptr)
{
    const size_t len = in[0].size();
    std::vector<std::vector<double>> out(nout, std::vector<double>(len));
    size_t si = 0, mi = 0;
    for (size_t off = 0; off < len; off += block)
    {
        const uint32_t n = uint32_t(std::min<size_t>(block, len - off));
        for (; si < steps.size() && steps[si].at <= off; ++si)
            r.set(steps[si].slider, steps[si].value);
        std::vector<Midi> m;
        for (; mi < midi.size() && midi[mi].at < off + n; ++mi)
            m.push_back(midi[mi]);
        r.block(in, out, off, n, m, midiOut);
    }
    return out;
}

static double maxDiff(const std::vector<std::vector<double>>& a, const std::vector<std::vector<double>>& b, size_t nc = 0)
{
    double d = 0;
    const size_t n = nc ? nc : std::min(a.size(), b.size());
    for (size_t c = 0; c < n; ++c)
        for (size_t k = 0; k < a[c].size(); ++k)
            d = std::max(d, std::fabs(a[c][k] - b[c][k]));
    return d;
}

static double peak(const std::vector<std::vector<double>>& a)
{
    double p = 0;
    for (const auto& c : a)
        for (double v : c)
            p = std::max(p, std::fabs(v));
    return p;
}

// test signals: two noises with a little colour, from a Park-Miller generator
static std::vector<double> noise(size_t n, uint32_t seed)
{
    std::vector<double> x(n);
    uint64_t s = seed ? seed : 1;
    double lp = 0;
    for (size_t k = 0; k < n; ++k)
    {
        s = s * 16807 % 2147483647;
        const double w = double(s) / 2147483647.0 * 2 - 1;
        lp += 0.3 * (w - lp);
        x[k] = 0.5 * (0.6 * w + 0.4 * lp);
    }
    return x;
}

// a plane wave of the mono signal x from (az, el), up to order ord, SN3D, 16 channels
static std::vector<std::vector<double>> planeWave(const std::vector<double>& x, double az, double el, int ord)
{
    std::vector<std::vector<double>> b(16, std::vector<double>(x.size()));
    for (int c = 0; c < (ord + 1) * (ord + 1); ++c)
    {
        const double g = sn3d(c, az, el);
        for (size_t k = 0; k < x.size(); ++k)
            b[c][k] = g * x[k];
    }
    return b;
}

// ---- CC streams ---------------------------------------------------------------------------------

// the head's pose as a tracker sends it: yaw, pitch, roll in degrees on channel ch (0-15)
static void pose(std::vector<Midi>& m, uint32_t at, int ch, bool hi, double y, double p, double r,
                 int ycc = 16, int pcc = 17, int rcc = 18)
{
    auto one = [&](int cc, double a, double half) {
        if (hi)
        {
            int v = int(std::lround(a / half * 8192 + 8192));
            v = std::max(0, std::min(16383, v));
            m.push_back({ at, uint8_t(0xB0 | ch), uint8_t(cc), uint8_t(v >> 7) });
            m.push_back({ at, uint8_t(0xB0 | ch), uint8_t(cc + 32), uint8_t(v & 127) });
        }
        else
        {
            int v = int(std::lround(a / half * 64 + 64));
            v = std::max(0, std::min(127, v));
            m.push_back({ at, uint8_t(0xB0 | ch), uint8_t(cc), uint8_t(v) });
        }
    };
    one(ycc, y, 180);
    one(pcc, p, 90);
    one(rcc, r, 180);
}

// the angle a CC value stands for, as the plugin reads it
static double ccAngle(double a, double half, bool hi)
{
    if (hi)
    {
        const int v = std::max(0, std::min(16383, int(std::lround(a / half * 8192 + 8192))));
        return (v - 8192) / 8192.0 * half;
    }
    const int v = std::max(0, std::min(127, int(std::lround(a / half * 64 + 64))));
    return (v - 64) / 64.0 * half;
}

#ifdef NULL_HOA_NATIVE
struct NativeEncoder : Runner {
    nullhe::AmbiHoaEncoder dsp;
    double s[nullhe::kNumSliders];
    explicit NativeEncoder(double sr)
    {
        for (int i = 0; i < nullhe::kNumSliders; ++i)
            s[i] = DISTRHO::sliderDecimal(nullhe::kSliders[i].def);
        dsp.setSampleRate(sr);
        dsp.setParams(s);
    }
    void set(int i, double v) override { s[i] = v; dsp.setParams(s); }
    double get(int i) override { return s[i]; }
    void block(const std::vector<std::vector<double>>& in, std::vector<std::vector<double>>& out,
               size_t off, uint32_t n, const std::vector<Midi>&, std::vector<Midi>*) override
    {
        double o[16];
        for (uint32_t k = 0; k < n; ++k)
        {
            dsp.processSample(in[0][off + k], in[1][off + k], o);
            for (int c = 0; c < 16; ++c)
                out[c][off + k] = o[c];
        }
    }
};

struct NativeBinaural : Runner {
    nullhb::AmbiHoaBinaural dsp;
    double s[nullhb::kNumSliders];
    explicit NativeBinaural(double sr)
    {
        for (int i = 0; i < nullhb::kNumSliders; ++i)
            s[i] = DISTRHO::sliderDecimal(nullhb::kSliders[i].def);
        dsp.setSampleRate(sr);
        dsp.setParams(s);
    }
    void set(int i, double v) override { s[i] = v; dsp.setParams(s); }
    double get(int i) override { return s[i]; }
    void block(const std::vector<std::vector<double>>& in, std::vector<std::vector<double>>& out,
               size_t off, uint32_t n, const std::vector<Midi>& midi, std::vector<Midi>*) override
    {
        for (const Midi& m : midi)
            dsp.midi(m.b0, m.b1, m.b2);
        // Centre, as the JSFX's @block: once, then back to Off
        const bool centre = s[12] >= 0.5;
        s[12] = 0;
        dsp.blockStart(centre);
        std::vector<const double*> pi(16);
        std::vector<double> l(n), r(n);
        std::vector<std::vector<double>> bi(16, std::vector<double>(n));
        for (int c = 0; c < 16; ++c)
        {
            for (uint32_t k = 0; k < n; ++k)
                bi[c][k] = in[c][off + k];
            pi[c] = bi[c].data();
        }
        dsp.process(pi.data(), l.data(), r.data(), n);
        for (uint32_t k = 0; k < n; ++k)
        {
            out[0][off + k] = l[k];
            out[1][off + k] = r[k];
        }
    }
};

struct NativeRotator : Runner {
    nullhr::AmbiHoaRotator dsp;
    double s[nullhr::kNumSliders];
    explicit NativeRotator(double sr)
    {
        for (int i = 0; i < nullhr::kNumSliders; ++i)
            s[i] = DISTRHO::sliderDecimal(nullhr::kSliders[i].def);
        dsp.setSampleRate(sr);
        dsp.setParams(s);
    }
    void set(int i, double v) override { s[i] = v; dsp.setParams(s); }
    double get(int i) override { return s[i]; }
    void block(const std::vector<std::vector<double>>& in, std::vector<std::vector<double>>& out,
               size_t off, uint32_t n, const std::vector<Midi>& midi, std::vector<Midi>*) override
    {
        for (const Midi& m : midi)
            dsp.midi(m.b0, m.b1, m.b2);
        const bool centre = s[15] >= 0.5;
        s[15] = 0;
        dsp.blockStart(centre);
        std::vector<std::vector<double>> bi(16, std::vector<double>(n)), bo(16, std::vector<double>(n));
        std::vector<const double*> pi(16);
        std::vector<double*> po(16);
        for (int c = 0; c < 16; ++c)
        {
            for (uint32_t k = 0; k < n; ++k)
                bi[c][k] = in[c][off + k];
            pi[c] = bi[c].data();
            po[c] = bo[c].data();
        }
        dsp.process(pi.data(), po.data(), n);
        for (int c = 0; c < 16; ++c)
            for (uint32_t k = 0; k < n; ++k)
                out[c][off + k] = bo[c][k];
    }
};

struct NativeDecoder : Runner {
    nullhd::AmbiHoaDecoder dsp;
    double s[nullhd::kNumSliders];
    explicit NativeDecoder(double sr)
    {
        for (int i = 0; i < nullhd::kNumSliders; ++i)
            s[i] = DISTRHO::sliderDecimal(nullhd::kSliders[i].def);
        dsp.setSampleRate(sr);
        dsp.setParams(s);
    }
    void set(int i, double v) override { s[i] = v; dsp.setParams(s); }
    double get(int i) override { return s[i]; }
    void block(const std::vector<std::vector<double>>& in, std::vector<std::vector<double>>& out,
               size_t off, uint32_t n, const std::vector<Midi>&, std::vector<Midi>*) override
    {
        std::vector<std::vector<double>> bi(16, std::vector<double>(n)), bo(16, std::vector<double>(n));
        std::vector<const double*> pi(16);
        std::vector<double*> po(16);
        for (int c = 0; c < 16; ++c)
        {
            for (uint32_t k = 0; k < n; ++k)
                bi[c][k] = in[c][off + k];
            pi[c] = bi[c].data();
            po[c] = bo[c].data();
        }
        dsp.process(pi.data(), po.data(), n);
        for (int c = 0; c < 16; ++c)
            for (uint32_t k = 0; k < n; ++k)
                out[c][off + k] = bo[c][k];
    }
};

struct NativeFoaRotator : Runner {
    nullar::AmbiRotator dsp;
    double s[nullar::kNumSliders];
    explicit NativeFoaRotator(double sr)
    {
        for (int i = 0; i < nullar::kNumSliders; ++i)
            s[i] = DISTRHO::sliderDecimal(nullar::kSliders[i].def);
        dsp.setSampleRate(sr);
        apply();
    }
    void apply()
    {
        dsp.setTracking(s[7], s[8], s[9], s[10], s[11], s[12], s[13]);
        dsp.setParams(s[0], s[1], s[2], s[3], s[4], s[5], s[6]);
    }
    void set(int i, double v) override { s[i] = v; apply(); }
    double get(int i) override { return s[i]; }
    void block(const std::vector<std::vector<double>>& in, std::vector<std::vector<double>>& out,
               size_t off, uint32_t n, const std::vector<Midi>& midi, std::vector<Midi>*) override
    {
        for (const Midi& m : midi)
            dsp.midi(m.b0, m.b1, m.b2);
        const bool centre = s[14] >= 0.5;
        s[14] = 0;
        dsp.blockStart(centre);
        std::vector<std::vector<double>> bi(4, std::vector<double>(n)), bo(4, std::vector<double>(n));
        std::vector<const double*> pi(4);
        std::vector<double*> po(4);
        for (int c = 0; c < 4; ++c)
        {
            for (uint32_t k = 0; k < n; ++k)
                bi[c][k] = in[c][off + k];
            pi[c] = bi[c].data();
            po[c] = bo[c].data();
        }
        dsp.process(pi.data(), po.data(), n);
        for (int c = 0; c < 4; ++c)
            for (uint32_t k = 0; k < n; ++k)
                out[c][off + k] = bo[c][k];
    }
};
#endif

// ---- the checks ---------------------------------------------------------------------------------

static void encoderChecks(const std::string& dir)
{
    const std::string hoa = dir + "/ambi_hoa_encoder.jsfx", foa = dir + "/ambi_encoder.jsfx";
    const double sr = 48000;
    // the harmonics at 50 directions: a constant input, no glide (the first @slider)
    {
        double worst = 0;
        uint32_t seed = 7;
        for (int d = 0; d < 50; ++d)
        {
            seed = uint32_t(uint64_t(seed) * 16807 % 2147483647);
            const double az = double(seed % 36000) / 100 - 180;
            seed = uint32_t(uint64_t(seed) * 16807 % 2147483647);
            const double el = std::asin(double(seed % 20001) / 10000 - 1) * 180 / kPi;
            ysfx_t* f = load(hoa, sr);
            if (!f) return;
            JsfxRunner r(f);
            r.set(1, 0);   // Mono: half of each input
            r.set(2, az);
            r.set(3, el);
            ysfx_slider_set_value(f, 2, std::round(az));
            ysfx_slider_set_value(f, 3, std::round(el));
            ysfx_init(f);
            std::vector<std::vector<double>> in(2, std::vector<double>(64, 1.0));
            auto out = render(r, in, 16, 64);
            for (int c = 0; c < 16; ++c)
                worst = std::max(worst, std::fabs(out[c][63] - sn3d(c, std::round(az), std::round(el))));
        }
        check(worst < 1e-12, "Encoder: 16 harmonics at 50 directions against SN3D (max error " + fmt(worst) + ")");
    }
    // the channels above the order are silent
    for (int ord : { 1, 2 })
    {
        ysfx_t* f = load(hoa, sr);
        if (!f) return;
        JsfxRunner r(f);
        ysfx_slider_set_value(f, 0, ord);
        ysfx_slider_set_value(f, 2, 37);
        ysfx_slider_set_value(f, 3, 21);
        ysfx_init(f);
        std::vector<std::vector<double>> in { noise(4800, 3), noise(4800, 5) };
        auto out = render(r, in, 16, 64, { { 1000, 2, -120 }, { 2000, 5, 40 } });
        double hi = 0, lo = 0;
        for (int c = 0; c < 16; ++c)
            for (double v : out[c])
                (c < (ord + 1) * (ord + 1) ? lo : hi) = std::max(c < (ord + 1) * (ord + 1) ? lo : hi, std::fabs(v));
        check(hi == 0 && lo > 0.01, "Encoder Order " + std::to_string(ord) + ": the channels above it are silent");
    }
    // Order 1 = Ambi Encoder to the bit, through every control
    {
        ysfx_t* a = load(hoa, sr);
        ysfx_t* b = load(foa, sr);
        if (!a || !b) return;
        ysfx_slider_set_value(a, 0, 1);
        ysfx_init(a);
        JsfxRunner ra(a), rb(b);
        std::vector<std::vector<double>> in { noise(48000, 11), noise(48000, 13) };
        // HOA slider i + 1 = FOA slider i
        const std::vector<Step> sf { { 4000, 1, 30 }, { 9000, 2, 25 }, { 14000, 3, 120 }, { 19000, 4, 35 },
                                     { 24000, 0, 0 }, { 29000, 5, -6 }, { 34000, 1, -170 }, { 40000, 4, 100 } };
        std::vector<Step> sh;
        for (const Step& s : sf)
            sh.push_back({ s.at, s.slider + 1, s.value });
        auto oa = render(ra, in, 16, 64, sh), ob = render(rb, in, 4, 64, sf);
        double hi = 0;
        for (int c = 4; c < 16; ++c)
            for (double v : oa[c])
                hi = std::max(hi, std::fabs(v));
        const double d = maxDiff(oa, ob, 4);
        check(d == 0 && hi == 0, "Encoder Order 1 = Ambi Encoder to the bit (difference " + fmt(d) + ")");
    }
    // Spread keeps the N3D energy (Order + 1)^2
    {
        double worst = 0;
        for (int ord = 1; ord <= 3; ++ord)
            for (double sp : { 0.0, 25.0, 60.0, 100.0 })
            {
                ysfx_t* f = load(hoa, sr);
                if (!f) return;
                JsfxRunner r(f);
                ysfx_slider_set_value(f, 0, ord);
                ysfx_slider_set_value(f, 1, 0);
                ysfx_slider_set_value(f, 2, 50);
                ysfx_slider_set_value(f, 3, -20);
                ysfx_slider_set_value(f, 5, sp);
                ysfx_init(f);
                std::vector<std::vector<double>> in(2, std::vector<double>(64, 1.0));
                auto out = render(r, in, 16, 64);
                double e = 0;
                for (int c = 0; c < 16; ++c)
                {
                    const int l = int(std::floor(std::sqrt(double(c))));
                    e += out[c][63] * out[c][63] * (2 * l + 1);
                }
                worst = std::max(worst, std::fabs(e - (ord + 1) * (ord + 1)));
            }
        check(worst < 1e-12, "Encoder Spread: N3D energy (Order + 1)^2 at every order (max error " + fmt(worst) + ")");
    }
}

static void designCheck(const std::string& dir)
{
    // the speakers as the Binaural lays them out at Order 3
    ysfx_t* f = load(dir + "/ambi_hoa_binaural.jsfx", 48000);
    if (!f) return;
    settle(f);
    const int n = int(var(f, "ah_n"));
    std::vector<double> x(24), y(24), z(24);
    ysfx_read_vmem(f, uint32_t(var(f, "VX")), x.data(), 24);
    ysfx_read_vmem(f, uint32_t(var(f, "VY")), y.data(), 24);
    ysfx_read_vmem(f, uint32_t(var(f, "VZ")), z.data(), 24);
    ysfx_free(f);
    // the sum of each harmonic of degree 1-7 (by the addition theorem: the sum of P_l(u_i . u_j))
    double worst = 0, mind = 9;
    for (int l = 1; l <= 7; ++l)
    {
        double s = 0;
        for (int i = 0; i < n; ++i)
            for (int j = 0; j < n; ++j)
                s += legendre(l, 0, std::max(-1.0, std::min(1.0, x[i] * x[j] + y[i] * y[j] + z[i] * z[j])));
        worst = std::max(worst, std::fabs(s));
    }
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < i; ++j)
            mind = std::min(mind, std::hypot(x[i] - x[j], std::hypot(y[i] - y[j], z[i] - z[j])));
    // orthogonality of the SN3D harmonics up to degree 3 on the 24 points
    double orth = 0;
    for (int a = 0; a < 16; ++a)
        for (int b = 0; b < 16; ++b)
        {
            double s = 0;
            for (int i = 0; i < n; ++i)
            {
                const double az = -std::atan2(y[i], x[i]) * 180 / kPi, el = std::asin(z[i]) * 180 / kPi;
                s += sn3d(a, az, el) * sn3d(b, az, el);
            }
            const int l = int(std::floor(std::sqrt(double(a))));
            orth = std::max(orth, std::fabs(s / n - (a == b ? 1.0 / (2 * l + 1) : 0.0)));
        }
    check(n == 24 && worst < 1e-10 && mind > 0.6, "Binaural: 24 distinct points (closest " + fmt(mind) + ") form a 7-design (" + fmt(worst) + ")");
    check(orth < 1e-12, "Binaural: SN3D harmonics up to degree 3 orthogonal on the design (" + fmt(orth) + ")");
}

static std::vector<std::vector<double>> foaInput(size_t len)
{
    // a first-order field: two plane waves and a diffuse part
    auto a = planeWave(noise(len, 21), 40, 10, 1), b = planeWave(noise(len, 23), -130, -25, 1);
    std::vector<double> d = noise(len, 29);
    for (int c = 0; c < 4; ++c)
        for (size_t k = 0; k < len; ++k)
            a[c][k] += b[c][k] + (c ? 0.1 : 0.3) * d[(k + 37 * c) % len];
    return a;
}

static std::vector<std::vector<double>> hoaInput(size_t len)
{
    auto a = planeWave(noise(len, 31), 70, 20, 3), b = planeWave(noise(len, 33), -15, -40, 3);
    auto c = planeWave(noise(len, 35), 160, 60, 3);
    for (int ch = 0; ch < 16; ++ch)
        for (size_t k = 0; k < len; ++k)
            a[ch][k] += b[ch][k] + 0.5 * c[ch][k];
    return a;
}

static void binauralChecks(const std::string& dir)
{
    const std::string hoa = dir + "/ambi_hoa_binaural.jsfx", foa = dir + "/ambi_binaural.jsfx";
    // Order 1 = Ambi Binaural within 1e-12
    for (double sr : { 44100.0, 96000.0 })
    {
        ysfx_t* a = load(hoa, sr);
        ysfx_t* b = load(foa, sr);
        if (!a || !b) return;
        ysfx_slider_set_value(a, 0, 1);
        ysfx_init(a);
        JsfxRunner ra(a), rb(b);
        const size_t len = size_t(sr);
        auto in = foaInput(len);
        std::vector<std::vector<double>> in4(in.begin(), in.begin() + 4);
        std::vector<std::vector<double>> in16 = in4;
        in16.resize(16, std::vector<double>(len));
        const size_t q = len / 5;
        const std::vector<Step> sf { { q, 0, 0 }, { 2 * q, 2, 70 }, { 3 * q, 1, 15.5 }, { 4 * q, 3, -4 } };
        std::vector<Step> sh;
        for (const Step& s : sf)
            sh.push_back({ s.at, s.slider + 1, s.value });
        auto oa = render(ra, in16, 2, 64, sh), ob = render(rb, in4, 2, 64, sf);
        const double d = maxDiff(oa, ob);
        if (getenv("HOA_DEBUG"))
            for (size_t k = 0; k < len; ++k)
                if (std::fabs(oa[0][k] - ob[0][k]) > 1e-9) { std::printf("first diff at %zu: %g %g\n", k, oa[0][k], ob[0][k]); break; }
        check(d < 1e-12 && peak(ob) > 0.05, "Binaural Order 1 = Ambi Binaural at " + fmt(sr / 1000, "%g") + " kHz (difference " + fmt(d) + ")");
    }
    // the feeds of a plane wave sum to W
    {
        double worst = 0;
        for (int ord = 1; ord <= 3; ++ord)
            for (int dec = 0; dec <= 1; ++dec)
            {
                ysfx_t* f = load(hoa, 48000);
                if (!f) return;
                ysfx_slider_set_value(f, 0, ord);
                ysfx_slider_set_value(f, 1, dec);
                ysfx_init(f);
                settle(f);
                const int n = int(var(f, "ah_n"));
                std::vector<double> tm(384);
                ysfx_read_vmem(f, uint32_t(var(f, "TM")), tm.data(), 384);
                for (double az : { 0.0, 33.0, -120.0 })
                    for (double el : { 0.0, 50.0, -70.0 })
                    {
                        double s = 0;
                        for (int i = 0; i < n; ++i)
                            for (int c = 0; c < 16; ++c)
                                s += tm[i * 16 + c] * (c < (ord + 1) * (ord + 1) ? sn3d(c, az, el) : 0);
                        worst = std::max(worst, std::fabs(s - 1));
                    }
                ysfx_free(f);
            }
        check(worst < 1e-12, "Binaural: a plane wave's feeds sum to W at every order and decoder (" + fmt(worst) + ")");
    }
    // the tracker's angles
    {
        double worst = 0;
        bool ignored = true, centred = true;
        for (int hi = 0; hi <= 1; ++hi)
            for (int chs = 0; chs <= 1; ++chs)
            {
                ysfx_t* f = load(hoa, 48000);
                if (!f) return;
                ysfx_slider_set_value(f, 5, 1);
                ysfx_slider_set_value(f, 6, chs ? 3 : 0);
                ysfx_slider_set_value(f, 10, hi);
                ysfx_init(f);
                JsfxRunner r(f);
                std::vector<std::vector<double>> in(16, std::vector<double>(64 * 40));
                std::vector<Midi> m;
                const double poses[4][3] = { { 30, -10, 5 }, { -150, 45, -90 }, { 179, 89, 179 }, { -180, -90, -180 } };
                for (int p = 0; p < 4; ++p)
                    pose(m, 0, chs ? 2 : 5, hi, poses[p][0], poses[p][1], poses[p][2]);
                // another channel: ignored when Tracking Channel is 3
                pose(m, 0, 7, hi, 90, 0, 0);
                for (int p = 0; p < 4; ++p)
                {
                    render(r, std::vector<std::vector<double>>(16, std::vector<double>(64 * 2)), 2, 64, {},
                           std::vector<Midi>(m.begin() + p * (hi ? 6 : 3), m.begin() + (p + 1) * (hi ? 6 : 3)));
                    const double e[3] = { ccAngle(poses[p][0], 180, hi), ccAngle(poses[p][1], 90, hi), ccAngle(poses[p][2], 180, hi) };
                    worst = std::max({ worst, std::fabs(var(f, "ah_ty") - e[0]), std::fabs(var(f, "ah_tp") - e[1]),
                                       std::fabs(var(f, "ah_tr") - e[2]) });
                }
                const double before = var(f, "ah_ty");
                render(r, std::vector<std::vector<double>>(16, std::vector<double>(64)), 2, 64, {},
                       std::vector<Midi>(m.end() - (hi ? 6 : 3), m.end()));
                if (chs ? var(f, "ah_ty") != before : var(f, "ah_ty") == before)
                    ignored = false;
                // Centre, then Invert All
                ysfx_slider_set_value(f, 12, 1);
                render(r, std::vector<std::vector<double>>(16, std::vector<double>(64)), 2, 64);
                if (var(f, "ah_ty") != 0 || var(f, "ah_tp") != 0 || var(f, "ah_tr") != 0 || ysfx_slider_get_value(f, 12) != 0)
                    centred = false;
                ysfx_slider_set_value(f, 12, 0);
                ysfx_slider_set_value(f, 11, 3);
                std::vector<Midi> m2;
                pose(m2, 0, chs ? 2 : 5, hi, 0, 0, 0);
                render(r, std::vector<std::vector<double>>(16, std::vector<double>(64)), 2, 64, {}, m2);
                // the centre is the last pose that counted; Invert All: -(0 - centre)
                const double cy = chs ? ccAngle(-180, 180, hi) : ccAngle(90, 180, hi);
                const double cp = chs ? ccAngle(-90, 90, hi) : 0.0;
                const double cr = chs ? ccAngle(-180, 180, hi) : 0.0;
                if (std::fabs(var(f, "ah_ty") - cy) > 1e-12 || std::fabs(var(f, "ah_tp") - cp) > 1e-12
                    || std::fabs(var(f, "ah_tr") - cr) > 1e-12)
                    centred = false;
            }
        check(worst < 1e-12, "Binaural tracking: 7- and 14-bit CC, Omni and channel 3, give the angles (" + fmt(worst) + ")");
        check(ignored, "Binaural tracking: CC on another channel is ignored, on Omni it counts");
        check(centred, "Binaural tracking: Centre takes the pose as straight ahead and goes back to Off; Invert All flips");
    }
    // Tracking Off renders the same as no MIDI, and the MIDI passes
    {
        ysfx_t* a = load(hoa, 48000);
        ysfx_t* b = load(hoa, 48000);
        if (!a || !b) return;
        JsfxRunner ra(a), rb(b);
        auto in = hoaInput(24000);
        std::vector<Midi> m, got;
        for (uint32_t t = 0; t < 24000; t += 300)
            pose(m, t, 0, true, std::sin(t * 0.001) * 120, 20, -10);
        auto oa = render(ra, in, 2, 64, {}, m, &got), ob = render(rb, in, 2, 64);
        check(maxDiff(oa, ob) == 0 && got.size() == m.size(), "Binaural: Tracking Off with CC = no MIDI, bit for bit; " + std::to_string(got.size()) + " of " + std::to_string(m.size()) + " messages pass");
    }
    // a turned head hears the source turned the other way
    {
        double worst = 0, pk = 0;
        const double turns[3][3] = { { 50, 0, 0 }, { -100, 0, 0 }, { 35, 20, -15 } };
        for (const auto& t : turns)
        {
            const double hy = ccAngle(t[0], 180, true), hp = ccAngle(t[1], 90, true), hr = ccAngle(t[2], 180, true);
            const size_t len = 9600;
            std::vector<double> x = noise(len, 41);
            // the source the still head hears: the direction H^T u of the source at u
            const double az = 60, el = 15;
            const double ta = -az * kPi / 180, pa = el * kPi / 180;
            const double u[3] = { std::cos(ta) * std::cos(pa), std::sin(ta) * std::cos(pa), std::sin(pa) };
            const double cy = std::cos(-hy * kPi / 180), sy = std::sin(-hy * kPi / 180), cp = std::cos(hp * kPi / 180),
                         sp = std::sin(hp * kPi / 180), cr = std::cos(hr * kPi / 180), sr = std::sin(hr * kPi / 180);
            const double H[3][3] = { { cy * cp, cy * sp * sr - sy * cr, -cy * sp * cr - sy * sr },
                                     { sy * cp, sy * sp * sr + cy * cr, -sy * sp * cr + cy * sr },
                                     { sp, -cp * sr, cp * cr } };
            double v[3];
            for (int i = 0; i < 3; ++i)
                v[i] = H[0][i] * u[0] + H[1][i] * u[1] + H[2][i] * u[2];
            const double az2 = -std::atan2(v[1], v[0]) * 180 / kPi, el2 = std::asin(v[2]) * 180 / kPi;
            ysfx_t* a = load(hoa, 48000);
            ysfx_t* b = load(hoa, 48000);
            if (!a || !b) return;
            ysfx_slider_set_value(a, 5, 1);
            ysfx_slider_set_value(a, 3, 0);
            ysfx_slider_set_value(b, 3, 0);
            ysfx_init(a);
            ysfx_init(b);
            JsfxRunner ra(a), rb(b);
            std::vector<Midi> m;
            pose(m, 0, 0, true, t[0], t[1], t[2]);
            auto oa = render(ra, planeWave(x, az, el, 3), 2, 64, {}, m);
            auto ob = render(rb, planeWave(x, az2, el2, 3), 2, 64);
            // after the glide and the ear delays' 20 ms
            for (int c = 0; c < 2; ++c)
                for (size_t k = 4800; k < len; ++k)
                {
                    worst = std::max(worst, std::fabs(oa[c][k] - ob[c][k]));
                    pk = std::max(pk, std::fabs(ob[c][k]));
                }
        }
        check(worst < 1e-9 && pk > 0.05, "Binaural: a head turned by h hears the source at a - h (yaw, and yaw pitch roll; " + fmt(worst) + ")");
    }
    // a head jump glides
    {
        ysfx_t* f = load(hoa, 48000);
        if (!f) return;
        ysfx_slider_set_value(f, 5, 1);
        ysfx_slider_set_value(f, 3, 0);
        ysfx_init(f);
        JsfxRunner r(f);
        const size_t len = 9600;
        std::vector<double> x(len);
        for (size_t k = 0; k < len; ++k)
            x[k] = 0.5 * std::sin(2 * kPi * 200 * k / 48000.0);
        std::vector<Midi> m;
        pose(m, 4800, 0, true, 90, 0, 0);
        auto o = render(r, planeWave(x, 0, 0, 3), 2, 64, {}, m);
        double step = 0, base = 0;
        for (int c = 0; c < 2; ++c)
            for (size_t k = 2401; k < len; ++k)
                (k >= 4800 && k < 4900 ? step : base) = std::max(k >= 4800 && k < 4900 ? step : base, std::fabs(o[c][k] - o[c][k - 1]));
        check(step < 1.5 * base, "Binaural: a head jump of 90 degrees glides (largest step " + fmt(step) + ", the signal's own " + fmt(base) + ")");
    }
}

// one run through every control of a plugin: the GFX at 0 and the native DSP within 1e-5
// ---- Ambi HOA Rotator, Ambi HOA Decoder, Ambi Rotator's head tracking --------------------------

// Ambi Rotator's rotation of a direction for yaw, pitch, roll in degrees (row-major)
static void rotm(double yw, double pt, double rl, double R[9])
{
    const double cy = std::cos(-yw * kPi / 180), sy = std::sin(-yw * kPi / 180);
    const double cp = std::cos(pt * kPi / 180), sp = std::sin(pt * kPi / 180);
    const double cr = std::cos(rl * kPi / 180), sr = std::sin(rl * kPi / 180);
    R[0] = cy * cp; R[1] = cy * sp * sr - sy * cr; R[2] = -cy * sp * cr - sy * sr;
    R[3] = sy * cp; R[4] = sy * sp * sr + cy * cr; R[5] = -sy * sp * cr + cy * sr;
    R[6] = sp; R[7] = -cp * sr; R[8] = cp * cr;
}

static void dirOf(double az, double el, double v[3])
{
    const double t = -az * kPi / 180, p = el * kPi / 180;
    v[0] = std::cos(t) * std::cos(p); v[1] = std::sin(t) * std::cos(p); v[2] = std::sin(p);
}

static void azel(const double v[3], double& az, double& el)
{
    az = -std::atan2(v[1], v[0]) * 180 / kPi;
    el = std::asin(std::max(-1.0, std::min(1.0, v[2]))) * 180 / kPi;
}

static uint32_t pm(uint32_t& s) { s = uint32_t(uint64_t(s) * 16807 % 2147483647); return s; }

// one run of a plugin with constant input: the last sample of each output
static std::vector<double> steady(const std::string& path, double sr, const std::vector<std::pair<int, double>>& sl,
                                  const std::vector<double>& in, size_t nout, const std::vector<Midi>& midi = {},
                                  size_t len = 2048)
{
    ysfx_t* f = load(path, sr);
    if (!f) return {};
    JsfxRunner r(f);
    for (auto& p : sl)
        ysfx_slider_set_value(f, uint32_t(p.first), p.second);
    ysfx_init(f);
    std::vector<std::vector<double>> x(in.size());
    for (size_t c = 0; c < in.size(); ++c)
        x[c].assign(len, in[c]);
    auto out = render(r, x, nout, 64, {}, midi);
    std::vector<double> o(nout);
    for (size_t c = 0; c < nout; ++c)
        o[c] = out[c][len - 1];
    return o;
}

static std::vector<double> pwConst(double az, double el)
{
    std::vector<double> b(16);
    for (int c = 0; c < 16; ++c)
        b[c] = sn3d(c, az, el);
    return b;
}

static void rotatorChecks(const std::string& dir)
{
    const std::string hoa = dir + "/ambi_hoa_rotator.jsfx", foa = dir + "/ambi_rotator.jsfx";
    const double sr = 48000;
    // a plane wave from v, rotated (and mirrored), is the plane wave from A v
    {
        double worst = 0;
        uint32_t seed = 11;
        for (int t = 0; t < 200; ++t)
        {
            const double yw = double(pm(seed) % 361) - 180, pt = double(pm(seed) % 181) - 90;
            const double rl = double(pm(seed) % 361) - 180;
            const int mir = int(pm(seed) % 4);
            const double az = double(pm(seed) % 3600) / 10 - 180;
            const double el = std::asin(double(pm(seed) % 2001) / 1000 - 1) * 180 / kPi;
            double v[3], R[9], w[3];
            dirOf(az, el, v);
            if (mir == 1) v[1] = -v[1];
            if (mir == 2) v[0] = -v[0];
            if (mir == 3) v[2] = -v[2];
            rotm(yw, pt, rl, R);
            for (int i = 0; i < 3; ++i)
                w[i] = R[i * 3] * v[0] + R[i * 3 + 1] * v[1] + R[i * 3 + 2] * v[2];
            double a2, e2;
            azel(w, a2, e2);
            auto o = steady(hoa, sr, { { 1, yw }, { 2, pt }, { 3, rl }, { 4, double(mir) } }, pwConst(az, el), 16, {}, 128);
            if (o.empty()) return;
            for (int c = 0; c < 16; ++c)
                worst = std::max(worst, std::fabs(o[c] - sn3d(c, a2, e2)));
        }
        check(worst < 1e-12, "Rotator: 200 rotations and mirrors of a plane wave at Order 3 (max error " + fmt(worst) + ")");
    }
    // the energy of each degree stays (noise input, a moving rotation, after the glide of each step)
    {
        const size_t len = 24000;
        auto in = hoaInput(len);
        ysfx_t* f = load(hoa, sr);
        if (!f) return;
        JsfxRunner r(f);
        auto out = render(r, in, 16, 64, { { 0, 1, 33 }, { 0, 2, -21 }, { 0, 3, 77 }, { 8000, 1, -120 }, { 16000, 2, 60 } });
        double worst = 0;
        for (size_t k = 100; k < len; ++k)
        {
            if (k % 32 == 0 || (k >= 8000 && k < 8100) || (k >= 16000 && k < 16100)) continue;
            for (int l = 0; l <= 3; ++l)
            {
                double ei = 0, eo = 0;
                for (int c = l * l; c < (l + 1) * (l + 1); ++c)
                {
                    ei += in[size_t(c)][k] * in[size_t(c)][k];
                    eo += out[size_t(c)][k] * out[size_t(c)][k];
                }
                worst = std::max(worst, std::fabs(eo - ei) / (ei + 1e-30));
            }
        }
        check(worst < 1e-9, "Rotator: every degree keeps its energy (max relative error " + fmt(worst) + ")");
    }
    // Order 1 = Ambi Rotator; the channels above the order are silent
    {
        double worst = 0, above = 0;
        const double sets[][4] = { { 0, 0, 0, 0 }, { 40, 10, -30, 0 }, { -100, 45, 70, 1 }, { 170, -80, 5, 2 }, { 15, 30, 120, 3 } };
        auto in = pwConst(-50, 25);
        for (auto& s : sets)
        {
            auto a = steady(hoa, sr, { { 0, 1 }, { 1, s[0] }, { 2, s[1] }, { 3, s[2] }, { 4, s[3] }, { 7, -3 } }, in, 16, {}, 128);
            auto b = steady(foa, sr, { { 0, s[0] }, { 1, s[1] }, { 2, s[2] }, { 3, s[3] }, { 6, -3 } },
                            { in[0], in[1], in[2], in[3] }, 4, {}, 128);
            if (a.empty() || b.empty()) return;
            for (int c = 0; c < 4; ++c) worst = std::max(worst, std::fabs(a[c] - b[c]));
            for (int c = 4; c < 16; ++c) above = std::max(above, std::fabs(a[c]));
        }
        auto a2 = steady(hoa, sr, { { 0, 2 }, { 1, 60 } }, in, 16, {}, 128);
        for (int c = 9; c < 16; ++c) above = std::max(above, std::fabs(a2[c]));
        check(worst < 1e-12, "Rotator: Order 1 = Ambi Rotator (max difference " + fmt(worst) + ")");
        check(above == 0, "Rotator: the channels above Order 1 and 2 are silent");
    }
    // N3D: in N3D, out AmbiX reads it right; AmbiX in, N3D out writes sqrt(2l + 1)
    {
        auto in = pwConst(33, -12);
        std::vector<double> n3d(16);
        for (int c = 0; c < 16; ++c)
        {
            const int l = c < 1 ? 0 : c < 4 ? 1 : c < 9 ? 2 : 3;
            n3d[size_t(c)] = in[size_t(c)] * std::sqrt(2.0 * l + 1);
        }
        auto a = steady(hoa, sr, { { 5, 1 } }, n3d, 16, {}, 128);
        auto b = steady(hoa, sr, { { 6, 1 } }, in, 16, {}, 128);
        double da = 0, db = 0;
        for (int c = 0; c < 16; ++c)
        {
            da = std::max(da, std::fabs(a[size_t(c)] - in[size_t(c)]));
            db = std::max(db, std::fabs(b[size_t(c)] - n3d[size_t(c)]));
        }
        check(da < 1e-12 && db < 1e-12, "Rotator: N3D in and out (max error " + fmt(std::max(da, db)) + ")");
    }
    // head tracking: a tracked yaw h is the slider Yaw -h; the full pose, then Ambi HOA Binaural,
    // is Ambi HOA Binaural tracking the same pose
    {
        std::vector<Midi> m;
        pose(m, 0, 0, true, 30, 0, 0);
        auto in = pwConst(70, 15);
        auto a = steady(hoa, sr, { { 8, 1 } }, in, 16, m, 512);
        auto b = steady(hoa, sr, { { 1, -ccAngle(30, 180, true) } }, in, 16, {}, 512);
        double d = 0;
        for (int c = 0; c < 16; ++c) d = std::max(d, std::fabs(a[size_t(c)] - b[size_t(c)]));
        check(d < 1e-12, "Rotator: a tracked yaw turns the field the other way (max difference " + fmt(d) + ")");
    }
    {
        const size_t len = 9600;
        auto in = hoaInput(len);
        std::vector<Midi> m;
        pose(m, 0, 0, true, -50, 20, 35);
        ysfx_t* f = load(hoa, sr);
        ysfx_t* g = load(dir + "/ambi_hoa_binaural.jsfx", sr);
        ysfx_t* h = load(dir + "/ambi_hoa_binaural.jsfx", sr);
        if (!f || !g || !h) return;
        JsfxRunner rf(f), rg(g), rh(h);
        rf.set(8, 1);
        rh.set(5, 1);
        auto rot = render(rf, in, 16, 64, {}, m);
        auto a = render(rg, rot, 2, 64);
        auto b = render(rh, in, 2, 64, {}, m);
        double d = 0;
        for (int c = 0; c < 2; ++c)
            for (size_t k = 4800; k < len; ++k)
                d = std::max(d, std::fabs(a[size_t(c)][k] - b[size_t(c)][k]));
        check(d < 1e-9 && peak(a) > 0.01, "Rotator: tracked rotation into Ambi HOA Binaural = the Binaural tracking (max difference " + fmt(d) + ")");
    }
    // Tracking Off with CC = no MIDI, bit for bit; MIDI passes; Centre goes back to Off
    for (const std::string& p : { hoa, foa })
    {
        const bool isHoa = p == hoa;
        const size_t len = 9600;
        auto in = hoaInput(len);
        if (!isHoa) in.resize(4);
        std::vector<Midi> m;
        for (uint32_t t = 0; t < len; t += 640)
            pose(m, t, 0, true, std::sin(t * 0.001) * 120, 20, -30);
        ysfx_t* f = load(p, sr);
        ysfx_t* g = load(p, sr);
        if (!f || !g) return;
        JsfxRunner rf(f), rg(g);
        rf.set(1 - 1 + (isHoa ? 1 : 0), isHoa ? 25 : 25);
        rg.set(1 - 1 + (isHoa ? 1 : 0), 25);
        std::vector<Midi> mo;
        auto a = render(rf, in, isHoa ? 16 : 4, 64, {}, m, &mo);
        auto b = render(rg, in, isHoa ? 16 : 4, 64);
        const std::string nm = isHoa ? "Rotator" : "Ambi Rotator";
        check(maxDiff(a, b) == 0, nm + ": Tracking Off with CC = no MIDI");
        check(mo.size() == m.size(), nm + ": MIDI passes (" + std::to_string(mo.size()) + " of " + std::to_string(m.size()) + ")");
        const int centre = isHoa ? 15 : 14;
        rf.set(centre, 1);
        std::vector<std::vector<double>> z(in.size(), std::vector<double>(64));
        render(rf, z, isHoa ? 16 : 4, 64);
        check(rf.get(centre) == 0, nm + ": Centre goes back to Off");
    }
    // Ambi Rotator tracking: the same field as Ambi HOA Rotator at Order 1 tracking the same pose
    {
        std::vector<Midi> m;
        pose(m, 0, 0, true, 60, -25, 40);
        auto in = pwConst(-30, 10);
        auto a = steady(foa, sr, { { 7, 1 }, { 0, 20 }, { 3, 1 } }, { in[0], in[1], in[2], in[3] }, 4, m, 9600);
        auto b = steady(hoa, sr, { { 0, 1 }, { 8, 1 }, { 1, 20 }, { 4, 1 } }, in, 16, m, 9600);
        double d = 0;
        for (int c = 0; c < 4; ++c) d = std::max(d, std::fabs(a[size_t(c)] - b[size_t(c)]));
        check(d < 1e-9, "Ambi Rotator: head tracking = Ambi HOA Rotator at Order 1 (max difference " + fmt(d) + ")");
    }
}

static void decoderChecks(const std::string& dir)
{
    const std::string hoa = dir + "/ambi_hoa_decoder.jsfx", foa = dir + "/ambi_decoder.jsfx";
    const double sr = 48000;
    // Order 1 = Ambi Decoder on the 12 bed pins, pins 13 to 16 silent
    {
        double worst = 0, above = 0;
        for (int lay = 0; lay <= 4; ++lay)
            for (int dec = 0; dec <= 1; ++dec)
                for (double cen : { 100.0, 40.0 })
                {
                    auto in = pwConst(lay * 37.0 - 80, lay * 11.0 - 10);
                    auto a = steady(hoa, sr, { { 0, 1 }, { 1, double(lay) }, { 2, double(dec) }, { 3, cen }, { 4, -10 }, { 5, -2 } },
                                    in, 16, {}, 4096);
                    auto b = steady(foa, sr, { { 0, double(lay) }, { 1, double(dec) }, { 2, cen }, { 3, -10 }, { 4, -2 } },
                                    { in[0], in[1], in[2], in[3] }, 12, {}, 4096);
                    if (a.empty() || b.empty()) return;
                    for (int c = 0; c < 12; ++c) worst = std::max(worst, std::fabs(a[size_t(c)] - b[size_t(c)]));
                    for (int c = 12; c < 16; ++c) above = std::max(above, std::fabs(a[size_t(c)]));
                }
        check(worst < 1e-12, "Decoder: Order 1 = Ambi Decoder on every layout (max difference " + fmt(worst) + ")");
        check(above == 0, "Decoder: pins 13 to 16 silent but in 9.1.6");
    }
    // the energy and the rE direction over 1000 directions, Order 3 max-rE, on 7.1.4 and 9.1.6:
    // at ear level and above (the layouts have no speakers below)
    const double az[16] = { -30, 30, 0, 0, -90, 90, -150, 150, -45, 45, -135, 135, -90, 90, -60, 60 };
    const double el[16] = { 0, 0, 0, 0, 0, 0, 0, 0, 45, 45, 45, 45, 45, 45, 0, 0 };
    for (int lay : { 4, 5 })
    {
        const bool l916 = lay == 5;
        double az7[16];
        std::memcpy(az7, az, sizeof az7);
        if (!l916) { az7[4] = -90; az7[5] = 90; }
        double emin = 1e9, emax = -1e9, aerr = 0;
        uint32_t seed = 3;
        for (int d = 0; d < 1000; ++d)
        {
            const double a = double(pm(seed) % 3600) / 10 - 180;
            const double e = std::asin(double(pm(seed) % 1001) / 1000) * 180 / kPi * 0.95;
            auto o = steady(hoa, sr, { { 1, double(lay) } }, pwConst(a, e), 16, {}, 64);
            if (o.empty()) return;
            double en = 0, rv[3] = { 0, 0, 0 };
            for (int c = 0; c < 16; ++c)
            {
                if (c == 3) continue;
                const double g2 = o[size_t(c)] * o[size_t(c)];
                en += g2;
                double u[3];
                dirOf(az7[c], el[c], u);
                for (int i = 0; i < 3; ++i) rv[i] += g2 * u[i];
            }
            const double edb = 10 * std::log10(en);
            emin = std::min(emin, edb); emax = std::max(emax, edb);
            double ra, re;
            azel(rv, ra, re);
            double da = std::fabs(ra - a); da = std::min(da, 360 - da);
            if (e < 30) aerr = std::max(aerr, da);
            (void)re;
        }
        std::printf("  Decoder %s: energy %.2f to %.2f dB, rE azimuth error up to 30 deg up %.1f deg\n",
                    l916 ? "9.1.6" : "7.1.4", emin, emax, aerr);
        check(emax - emin < 3.0, std::string("Decoder ") + (l916 ? "9.1.6" : "7.1.4") + ": energy within 3 dB over 1000 directions");
        check(aerr < 10, std::string("Decoder ") + (l916 ? "9.1.6" : "7.1.4") + ": rE azimuth within 10 degrees near ear level");
    }
    // 9.1.6 uses the wides and the middle tops
    {
        auto o = steady(hoa, sr, { { 1, 5 } }, pwConst(-60, 0), 16, {}, 64);
        auto t = steady(hoa, sr, { { 1, 5 } }, pwConst(90, 65), 16, {}, 64);
        int bo = 0, bt = 0;
        for (int c = 0; c < 16; ++c)
        {
            if (std::fabs(o[size_t(c)]) > std::fabs(o[size_t(bo)])) bo = c;
            if (std::fabs(t[size_t(c)]) > std::fabs(t[size_t(bt)])) bt = c;
        }
        check(bo == 14 && bt == 13, "Decoder 9.1.6: a source at -60 is loudest on Lw, one at 90 up 65 on Rtm (pins " +
              std::to_string(bo + 1) + ", " + std::to_string(bt + 1) + ")");
    }
}

static void formsCheck(const std::string& dir, const std::string& name, int nin, int nout, const std::vector<Step>& steps,
                       const std::vector<Midi>& midi, std::function<Runner*(double)> native)
{
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        const size_t len = size_t(sr * 1.5);
        std::vector<std::vector<double>> in;
        if (nin == 2)
            in = { noise(len, 51), noise(len, 53) };
        else
        {
            in = hoaInput(len);
            in.resize(size_t(nin));
        }
        std::vector<Step> st;
        for (const Step& s : steps)
            st.push_back({ size_t(s.at * sr / 48000) / 64 * 64, s.slider, s.value });
        std::vector<Midi> md;
        for (const Midi& m : midi)
            md.push_back({ uint32_t(m.at * sr / 48000) / 64 * 64, m.b0, m.b1, m.b2 });
        ysfx_t* p = load(dir + "/" + name + ".jsfx", sr);
        if (!p) return;
        JsfxRunner rp(p);
        auto op = render(rp, in, size_t(nout), 64, st, md);
        ysfx_t* g = load(dir + "/gfx/" + name + "_gfx.jsfx", sr);
        if (g)
        {
            JsfxRunner rg(g);
            auto og = render(rg, in, size_t(nout), 64, st, md);
            const double d = maxDiff(op, og);
            check(d == 0, name + " GFX = plain at " + fmt(sr / 1000, "%g") + " kHz (difference " + fmt(d) + ")");
        }
        if (native)
        {
            Runner* n = native(sr);
            auto on = render(*n, in, size_t(nout), 64, st, md);
            delete n;
            const double d = maxDiff(op, on);
            check(d <= 1e-5 && peak(op) > 0.01, name + " native = plain at " + fmt(sr / 1000, "%g") + " kHz (difference " + fmt(d) + ")");
        }
    }
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::printf("usage: %s <dir with the ambi_hoa_*.jsfx>\n", argv[0]);
        return 2;
    }
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    const std::string dir = argv[1];
    encoderChecks(dir);
    designCheck(dir);
    binauralChecks(dir);
    rotatorChecks(dir);
    decoderChecks(dir);

    std::function<Runner*(double)> encN, binN;
#ifdef NULL_HOA_NATIVE
    encN = [](double sr) { return new NativeEncoder(sr); };
    binN = [](double sr) { return new NativeBinaural(sr); };
#endif
    formsCheck(dir, "ambi_hoa_encoder", 2, 16,
               { { 6000, 2, 45 }, { 12000, 3, 30 }, { 18000, 1, 0 }, { 24000, 5, 50 }, { 30000, 0, 2 },
                 { 36000, 4, 140 }, { 42000, 6, -3 }, { 48000, 0, 1 }, { 54000, 2, -170 }, { 60000, 0, 3 } },
               {}, encN);
    std::vector<Midi> md;
    for (uint32_t t = 0; t < 72000; t += 640)
        pose(md, t, 0, true, std::sin(t * 0.0001) * 150, std::sin(t * 0.00017) * 40, std::sin(t * 0.00023) * 60);
    formsCheck(dir, "ambi_hoa_binaural", 16, 2,
               { { 4800, 5, 1 }, { 12000, 1, 0 }, { 18000, 3, 60 }, { 24000, 2, 16 }, { 30000, 11, 2 },
                 { 36000, 0, 2 }, { 42000, 12, 1 }, { 48000, 10, 0 }, { 54000, 0, 1 }, { 60000, 4, -2 }, { 66000, 0, 3 } },
               md, binN);
    std::function<Runner*(double)> rotN, decN, foaN;
#ifdef NULL_HOA_NATIVE
    rotN = [](double sr) { return new NativeRotator(sr); };
    decN = [](double sr) { return new NativeDecoder(sr); };
    foaN = [](double sr) { return new NativeFoaRotator(sr); };
#endif
    formsCheck(dir, "ambi_hoa_rotator", 16, 16,
               { { 4800, 1, 45 }, { 9600, 2, -30 }, { 14400, 3, 100 }, { 19200, 4, 2 }, { 24000, 8, 1 }, { 30000, 5, 1 },
                 { 36000, 0, 2 }, { 42000, 15, 1 }, { 48000, 6, 1 }, { 54000, 0, 1 }, { 60000, 14, 3 }, { 66000, 0, 3 } },
               md, rotN);
    formsCheck(dir, "ambi_hoa_decoder", 16, 16,
               { { 6000, 1, 5 }, { 12000, 4, -12 }, { 18000, 2, 0 }, { 24000, 3, 40 }, { 30000, 0, 2 },
                 { 36000, 1, 2 }, { 42000, 5, -4 }, { 48000, 0, 1 }, { 54000, 1, 4 }, { 60000, 0, 3 } },
               {}, decN);
    formsCheck(dir, "ambi_rotator", 4, 4,
               { { 4800, 0, 45 }, { 9600, 1, -30 }, { 14400, 7, 1 }, { 19200, 3, 2 }, { 24000, 4, 1 }, { 30000, 14, 1 },
                 { 36000, 13, 2 }, { 42000, 2, 70 }, { 48000, 12, 0 }, { 54000, 7, 0 }, { 60000, 6, -2 } },
               md, foaN);

    std::printf(g_fail ? "%d check(s) failed\n" : "all checks passed\n", g_fail);
    return g_fail ? 1 : 0;
}
