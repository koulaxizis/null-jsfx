/*
 * NULL JSFX - Voice Keys, framework-independent DSP core
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Port of DATA/Effects/null_jsfx/voice_keys.jsfx, computed in double in the EEL2 order: a word
 * (a file mixed to mono, or the built-in sung "ah-ee-oh") played as a melody by 8 voices.
 * Grains of the word, two of its periods long (one in Robot) with a Hann window and centred on
 * a whole number of its periods, are laid at the key's period (pitch-synchronous overlap-add);
 * up to 48 grains, read linearly. The word's period is measured once, by autocorrelation of its
 * loudest 2048 frames (findPeriod, the JSFX's find_period). Character picks the grains' reading
 * rate (Chipmunk, Giant), random times and places (Whisper), an 8-band vocoder (Vocoder) and an
 * effect after the voices: a comb (Robot), a chorus (Choir), a clip in a band (Radio).
 */

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace nullvk {

static constexpr double kPi = 3.141592653589793; // EEL2 $pi
static constexpr int kVoices = 8;                 // NV
static constexpr int kGrains = 48;                // NG
static constexpr int kMaxEvents = 256;
static constexpr size_t kMaxValues = 4194304;     // SMAX
static constexpr int kOverview = 512;             // OVN of the GFX version

struct MidiEv {
    uint32_t offset;
    uint8_t st, d1, d2;
};

// the waveform the display draws: the peak of each of kOverview parts
inline void makeOverview(const double* buf, double nfr, float* ov)
{
    const int n = int(nfr);
    for (int j = 0; j < kOverview; ++j)
    {
        const int a = int(std::floor(double(j) * (nfr / kOverview)));
        const int b = std::max(a + 1, int(std::floor(double(j + 1) * (nfr / kOverview))));
        double m = 0;
        for (int i = a; i < std::min(b, n); ++i)
            m = std::max(m, std::fabs(buf[size_t(i)]));
        ov[j] = float(m);
    }
}

// find_period of the JSFX: the word's period in frames (fsr: its rate)
inline double findPeriod(const double* x, double nfr, double fsr)
{
    const double lo = std::floor(fsr / 500);
    const double hi = std::ceil(fsr / 70);
    double n = 2048;
    double s0 = 0, best = -1;
    const double nb = std::floor(nfr / n);
    for (double b = 0; b < nb; b += 1)
    {
        double e = 0;
        double i = b * n;
        for (int k = 0; k < int(n / 4); ++k)
        {
            e += x[size_t(i)] * x[size_t(i)];
            i += 4;
        }
        if (e > best)
        {
            best = e;
            s0 = b * n;
        }
    }
    n = std::min(n, nfr - s0 - hi - 1);
    double per = fsr / 150;
    if (n > 256)
    {
        double r = 0;
        for (double i = s0; i < s0 + n; i += 1)
            r += x[size_t(i)] * x[size_t(i)];
        if (r > 0)
        {
            std::vector<double> ac(size_t(hi - lo + 1), 0.0);
            double mx = 0;
            for (double l = lo; l <= hi; l += 1)
            {
                double s = 0;
                for (double i = s0; i < s0 + n; i += 1)
                    s += x[size_t(i)] * x[size_t(i + l)];
                ac[size_t(l - lo)] = s;
                if (s > mx)
                    mx = s;
            }
            if (mx / r > 0.3)
            {
                double l = lo;
                while (l <= hi && ac[size_t(l - lo)] < 0.85 * mx)
                    l += 1;
                while (l < hi && ac[size_t(l + (1 - lo))] > ac[size_t(l - lo)])
                    l += 1;
                per = l;
            }
        }
    }
    return per;
}

// a file's values (interleaved, nch channels) mixed to mono in place, as the JSFX does
inline void mixToMono(std::vector<double>& d, int nch)
{
    if (nch <= 1)
        return;
    const size_t nfr = d.size() / size_t(nch);
    for (size_t i = 0; i < nfr; ++i)
    {
        double s = 0;
        for (int c = 0; c < nch; ++c)
            s += d[i * size_t(nch) + size_t(c)];
        d[i] = s / nch;
    }
    d.resize(nfr);
}

class VoiceKeys {
public:
    struct Voice {
        double on = 0, note = 0, gain = 0, env = 0, st = 0, cnt = 0, tpos = 0, ph = 0, age = 0;
        double voc[80] = {};
    };
    struct Grain {
        double on = 0, pos = 0, t = 0, len = 0, gain = 0;
        int voice = 0;
    };

    // @init at a new rate (null_init, and null_tr's reset): the voices, grains and effects stop,
    // the generator starts again, the built-in word is made at this rate
    void setSampleRate(double sr)
    {
        fSr = sr;
        killAll();
        fxClear();
        fSeed = 12345.0;
        fBend = 0;
        for (int k = 0; k < 8; ++k)
        {
            bq(0, 200 * std::pow(1.6936, double(k)), 4);
            fVbc[k][0] = fB0; fVbc[k][1] = fB1; fVbc[k][2] = fB2; fVbc[k][3] = fA1; fVbc[k][4] = fA2;
        }
        bq(1, 600, 1);
        fRh[0] = fB0; fRh[1] = fB1; fRh[2] = fB2; fRh[3] = fA1; fRh[4] = fA2;
        bq(2, 2500, 1.4);
        fRl[0] = fB0; fRl[1] = fB1; fRl[2] = fB2; fRl[3] = fA1; fRl[4] = fA2;
        bq(0, 1400, 1);
        fRb[0] = fB0; fRb[1] = fB1; fRb[2] = fB2; fRb[3] = fA1; fRb[4] = fA2;
        fEnvK = 1 - std::exp(-1 / (0.005 * sr));
        fCmbD = std::floor(0.005 * sr);
        fChoInc = 1 / sr;
        makeBuiltin();
        fBuiltinPer = findPeriod(fBuiltin.data(), double(fBuiltin.size()), fSr);
        if (!fFileOk)
            useBuiltin();
        derive();
    }

    // a new word (mono, at fileRate, its period measured), or none (empty): the voices stop,
    // the file plays (else the built-in word). The vector is swapped in; the old data comes
    // back in it, to be freed off the audio thread.
    void setSample(std::vector<double>& data, double fileRate, double period)
    {
        killAll();
        fFile.swap(data);
        if (fileRate > 0 && fFile.size() >= 4096)
        {
            fFileOk = true;
            fBuf = fFile.data();
            fFsr = fileRate;
            fNfr = double(fFile.size());
            fPer = period;
        }
        else
        {
            fFileOk = false;
            useBuiltin();
        }
        derive();
    }

    // slider2..slider12 (the JSFX @slider, without the file)
    void setParams(const double* v)
    {
        for (int i = 0; i < 11; ++i)
            fS[i] = v[i];
        derive();
    }

    void beginBlock(const MidiEv* ev, uint32_t count)
    {
        fMqN = std::min<uint32_t>(count, kMaxEvents);
        std::copy(ev, ev + fMqN, fMq);
        fMqI = 0;
        fSi = 0;
    }

    void process(float* outL, float* outR, uint32_t frames)
    {
        for (uint32_t s = 0; s < frames; ++s)
        {
            while (fMqI < fMqN && fMq[fMqI].offset <= fSi)
            {
                const int st = fMq[fMqI].st & 0xF0;
                const double n = fMq[fMqI].d1, v = fMq[fMqI].d2;
                if (st == 0x90 && v > 0)
                    noteOn(n, v / 127.0);
                else if (st == 0x80 || st == 0x90)
                    noteOff(n);
                else if (st == 0xE0)
                {
                    fBend = (v * 128 + (n - 8192)) / 8192;
                    fBendSt = fBend * fS[9];
                }
                else if (st == 0xB0)
                {
                    if (n == 123)
                        releaseAll();
                    else if (n == 120)
                        killAll();
                }
                ++fMqI;
            }
            ++fSi;

            double out = 0;
            for (int i = 0; i < kVoices; ++i)
            {
                Voice& vb = fV[i];
                if (vb.on == 0)
                    continue;
                if (vb.st == 1)
                {
                    vb.env += fAttInc;
                    if (vb.env >= 1)
                    {
                        vb.env = 1;
                        vb.st = 2;
                    }
                }
                else if (vb.st == 3)
                {
                    vb.env *= fRelC;
                    if (vb.env < 0.0001)
                        vb.on = 0;
                }
                if (vb.on == 0)
                    continue;
                const double tp = period(vb);
                if (fVocoder)
                {
                    const double sw = 1 - 2 * vb.ph;
                    vb.ph += 1 / tp;
                    vb.ph -= std::floor(vb.ph);
                    const double md = rd(vb.tpos);
                    double vo = 0;
                    for (int k = 0; k < 8; ++k)
                    {
                        const double* cb = fVbc[k];
                        double* vk = vb.voc + k * 10;
                        double y = cb[0] * md + cb[1] * vk[0] + (cb[2] * vk[1] - cb[3] * vk[2] - cb[4] * vk[3]);
                        vk[1] = vk[0]; vk[0] = md; vk[3] = vk[2]; vk[2] = y;
                        vk[8] += (std::fabs(y) - vk[8]) * fEnvK;
                        y = cb[0] * sw + cb[1] * vk[4] + (cb[2] * vk[5] - cb[3] * vk[6] - cb[4] * vk[7]);
                        vk[5] = vk[4]; vk[4] = sw; vk[7] = vk[6]; vk[6] = y;
                        vo += y * vk[8];
                    }
                    const double x = vb.env * vb.gain;
                    out += vo * x * 12;
                }
                else
                {
                    vb.cnt -= 1;
                    if (vb.cnt <= 0)
                    {
                        const double r = spawn(i, tp);
                        vb.cnt += fWhisper ? tp * (0.2 + 1.6 * r) : tp;
                    }
                }
                vb.tpos += fTInc;
                if (vb.tpos >= fTEnd)
                {
                    if (fLoop)
                        vb.tpos = fP0;
                    else
                        vb.on = 0;
                }
            }

            for (Grain& g : fG)
            {
                if (g.on == 0)
                    continue;
                const Voice& vb = fV[g.voice];
                const double w = 0.5 - 0.5 * std::cos(2 * kPi * (g.t / g.len));
                double a = w * vb.env;
                a *= vb.gain;
                a *= g.gain;
                out += rd(g.pos) * a;
                g.pos += fGRate;
                g.t += 1;
                if (g.t >= g.len)
                    g.on = 0;
            }

            out *= fOg;
            double ol = out, orr = out;
            if (fChr == 1)
            {
                // Robot: a metallic comb, 5 ms, feedback 0.6
                double x = fCmbW - fCmbD;
                if (x < 0)
                    x += 2048;
                const double y = out + 0.6 * fCmb[size_t(x)];
                fCmb[size_t(fCmbW)] = y;
                fCmbW += 1;
                if (fCmbW >= 2048)
                    fCmbW = 0;
                ol = orr = y;
            }
            else if (fChr == 5)
            {
                // Choir: three moving taps (voices a little out of tune), two to each side
                fCho[size_t(fChoW)] = out;
                fChoT += fChoInc;
                const double d1 = 0.015 + 0.005 * std::sin(2 * kPi * 0.31 * fChoT);
                const double d2 = 0.023 + 0.005 * std::sin(2 * kPi * 0.47 * fChoT + 2);
                const double d3 = 0.031 + 0.005 * std::sin(2 * kPi * 0.63 * fChoT + 4);
                const double t1 = tap(fChoW - d1 * fSr);
                const double t2 = tap(fChoW - d2 * fSr);
                const double t3 = tap(fChoW - d3 * fSr);
                fChoW += 1;
                if (fChoW >= 16384)
                    fChoW = 0;
                ol = 0.5 * out + 0.7 * t1 + 0.4 * t2;
                orr = 0.5 * out + 0.7 * t3 + 0.4 * t2;
            }
            else if (fChr == 6)
            {
                // Radio: a 600 Hz high-pass, a hard-driven clip, then a 2.5 kHz low-pass with a
                // peak and a band-pass at 1.4 kHz (they take away the clip's highs and lows too)
                const double y = fRh[0] * out + fRh[1] * fRh1 + (fRh[2] * fRh2 - fRh[3] * fRh3 - fRh[4] * fRh4);
                fRh2 = fRh1; fRh1 = out; fRh4 = fRh3; fRh3 = y;
                double x = y * 6;
                x = x / (1 + std::fabs(x));
                const double z = fRl[0] * x + fRl[1] * fRl1 + (fRl[2] * fRl2 - fRl[3] * fRl3 - fRl[4] * fRl4);
                fRl2 = fRl1; fRl1 = x; fRl4 = fRl3; fRl3 = z;
                const double b = fRb[0] * z + fRb[1] * fRb1 + (fRb[2] * fRb2 - fRb[3] * fRb3 - fRb[4] * fRb4);
                fRb2 = fRb1; fRb1 = z; fRb4 = fRb3; fRb3 = b;
                ol = orr = b;
            }
            outL[s] = float(ol);
            outR[s] = float(orr);
        }
    }

    // for the display
    bool fileOk() const { return fFileOk; }
    double fileRate() const { return fFsr; }
    double frames() const { return fNfr; }
    double wordPeriod() const { return fPer; }
    double start() const { return fP0; }
    const std::vector<double>& builtin() const { return fBuiltin; }
    const Voice& voice(int i) const { return fV[i]; }

private:
    void derive()
    {
        fChr = int(fS[0] + 0.5);
        fRobot = fChr == 1;
        fWhisper = fChr == 2;
        fVocoder = fChr == 7;
        double fmr = fChr == 3 ? 1.7 : fChr == 4 ? 0.6 : 1;
        double x = fS[2] / 12;
        fmr *= std::pow(2.0, x);
        fBaseR = fFsr / fSr;
        fGRate = fBaseR * fmr;
        x = fS[1] / 100;
        fTInc = fBaseR * x;
        x = fS[3] / 100;
        fP0 = x * (fNfr - 1);
        fLoop = fS[4] >= 0.5;
        x = fS[5] / 1000;
        x *= fSr;
        fAttInc = 1 / std::max(1.0, x);
        x = fS[6] / 1000;
        x *= fSr;
        fRelC = std::exp(-6.907755278982137 / std::max(1.0, x));
        fTrans = fS[7];
        fVs = fS[8] / 100;
        fBendSt = fBend * fS[9];
        fOg = std::pow(10.0, fS[10] / 20);
        fTEnd = fNfr - 1 - 2 * fPer;
        fTEnd = std::max(fP0 + 1, fTEnd);
    }

    // an RBJ biquad (bq of the JSFX): type 0 band-pass at Q, 1 high-pass, 2 low-pass
    void bq(int type, double f, double q)
    {
        f = std::min(f, 0.45 * fSr);
        const double w0 = 2 * kPi * (f / fSr);
        const double cs = std::cos(w0);
        const double sn = std::sin(w0);
        const double al = sn / (2 * q);
        const double a0 = 1 + al;
        if (type == 0)
        {
            fB0 = al / a0; fB1 = 0; fB2 = -al / a0;
        }
        else if (type == 1)
        {
            fB0 = (1 + cs) / 2 / a0; fB1 = -(1 + cs) / a0; fB2 = fB0;
        }
        else
        {
            fB0 = (1 - cs) / 2 / a0; fB1 = (1 - cs) / a0; fB2 = fB0;
        }
        fA1 = -2 * (cs / a0);
        fA2 = (1 - al) / a0;
    }

    // make_builtin of the JSFX
    void makeBuiltin()
    {
        const double sr = fSr;
        const double nfr = std::floor(1.2 * sr);
        const double tp = 2 * kPi;
        fBuiltin.assign(size_t(nfr), 0.0);
        double ph = 0, p1 = 0, p2 = 0, p3 = 0, q1 = 0, q2 = 0, q3 = 0;
        const double at = std::floor(0.04 * sr);
        const double rl = std::floor(0.2 * sr);
        double pk = 0;
        for (double i = 0; i < nfr; i += 1)
        {
            const double t = i / sr;
            const double k = t / 1.2;
            double f1, f2, f3, x;
            if (k < 0.5)
            {
                x = k * 2;
                f1 = 800 + (300 - 800) * x; f2 = 1200 + (2300 - 1200) * x; f3 = 2500 + (3000 - 2500) * x;
            }
            else
            {
                x = k * 2 - 1;
                f1 = 300 + (500 - 300) * x; f2 = 2300 + (900 - 2300) * x; f3 = 3000 + (2400 - 3000) * x;
            }
            f1 = std::min(f1, 0.45 * sr); f2 = std::min(f2, 0.45 * sr); f3 = std::min(f3, 0.45 * sr);
            double vb = tp * 5.5;
            vb *= t;
            vb = std::sin(vb);
            vb *= 0.015;
            const double f0 = 130 * (1 + vb);
            x = f0 / sr;
            ph += x;
            ph -= std::floor(ph);
            const double s = 1 - 2 * ph;
            auto res = [&](double bw, double f, double& p, double& q) {
                const double r = std::exp(-kPi * (bw / sr));
                double c = tp * f;
                c /= sr;
                c = std::cos(c);
                double a1 = 2 * r;
                a1 *= c;
                const double a2 = r * r;
                const double y = (1 - r) * s;
                const double b = y + (a1 * p - a2 * q);
                q = p;
                p = b;
                return b;
            };
            const double b1 = res(90, f1, p1, q1);
            const double b2 = res(110, f2, p2, q2);
            const double b3 = res(140, f3, p3, q3);
            double y = b1 + 0.6 * b2;
            y += 0.3 * b3;
            double e = 1;
            if (i < at)
                e = i / at;
            const double n = nfr - i;
            if (n < rl)
                e = n / rl;
            y *= e;
            fBuiltin[size_t(i)] = y;
            pk = std::max(pk, std::fabs(y));
        }
        if (pk > 0)
        {
            const double x = 0.5 / pk;
            for (double& v : fBuiltin)
                v *= x;
        }
    }

    void useBuiltin()
    {
        fBuf = fBuiltin.data();
        fFsr = fSr;
        fNfr = double(fBuiltin.size());
        fPer = fBuiltinPer;
    }

    // rd: the word at frame p, read linearly (silent outside it)
    double rd(double p) const
    {
        const double i = std::floor(p);
        const double f = p - i;
        const double a = i >= 0 && i < fNfr ? fBuf[size_t(i)] : 0.0;
        const double b = i + 1 >= 0 && i + 1 < fNfr ? fBuf[size_t(i + 1)] : 0.0;
        return a + (b - a) * f;
    }

    // a chorus tap at x samples into the delay line
    double tap(double x) const
    {
        if (x < 0)
            x += 16384;
        const double i = std::floor(x);
        const double j = std::fmod(i + 1, 16384.0);
        return fCho[size_t(i)] + (fCho[size_t(j)] - fCho[size_t(i)]) * (x - i);
    }

    double rnd()
    {
        fSeed *= 16807.0;
        fSeed -= std::floor(fSeed / 2147483647.0) * 2147483647.0;
        return fSeed / 2147483647.0;
    }

    // v_period of the JSFX: the key's period in samples
    double period(const Voice& vb) const
    {
        double x = vb.note + fTrans;
        x += fBendSt;
        x -= 69;
        x /= 12;
        return fSr / (440 * std::pow(2.0, x));
    }

    double spawn(int vi, double tp)
    {
        const double r1 = rnd(), r2 = rnd();
        Grain* gb = nullptr;
        for (Grain& g : fG)
            if (g.on == 0)
            {
                gb = &g;
                break;
            }
        if (!gb)
            return r2;
        const Voice& vb = fV[vi];
        const double span = fRobot ? fPer : 2 * fPer;
        double x = vb.tpos / fPer;
        x = std::floor(x + 0.5);
        double s = x * fPer - span / 2;
        if (fWhisper)
            s += (r1 * 2 - 1) * fPer;
        double len = span / fGRate;
        len = std::max(4.0, std::floor(len));
        gb->pos = s;
        gb->t = 0;
        gb->len = len;
        x = len / (2 * tp);
        gb->gain = fRobot || fWhisper ? 1 / std::sqrt(x) : std::sqrt(std::max(1.0, x));
        gb->voice = vi;
        gb->on = 1;
        return r2;
    }

    void noteOn(double n, double v)
    {
        int bv = -1, bo = 0;
        double ba = -1;
        for (int i = 0; i < kVoices; ++i)
        {
            Voice& vb = fV[i];
            vb.age += 1;
            if (bv < 0 && vb.on == 0)
                bv = i;
            if (vb.age > ba)
            {
                ba = vb.age;
                bo = i;
            }
        }
        if (bv < 0)
            bv = bo;
        Voice& vb = fV[bv];
        vb.on = 1;
        vb.note = n;
        vb.gain = 1 - fVs + fVs * v;
        vb.env = 0;
        vb.st = 1;
        vb.cnt = 0;
        vb.tpos = fP0;
        vb.ph = 0;
        vb.age = 0;
        std::memset(vb.voc, 0, sizeof(vb.voc));
    }

    void noteOff(double n)
    {
        for (Voice& vb : fV)
            if (vb.on != 0 && std::fabs(vb.note - n) < 0.00001 && vb.st < 3)
                vb.st = 3;
    }

    void releaseAll()
    {
        for (Voice& vb : fV)
            if (vb.on != 0)
                vb.st = 3;
    }

    void killAll()
    {
        for (Voice& v : fV)
            v = Voice();
        for (Grain& g : fG)
            g = Grain();
    }

    void fxClear()
    {
        std::memset(fCmb, 0, sizeof(fCmb));
        std::fill(fCho.begin(), fCho.end(), 0.0);
        fCmbW = fChoW = 0;
        fRh1 = fRh2 = fRh3 = fRh4 = fRl1 = fRl2 = fRl3 = fRl4 = 0;
        fRb1 = fRb2 = fRb3 = fRb4 = 0;
        fChoT = 0;
    }

    double fSr = 48000.0;
    double fS[11] = { 0, 100, 0, 0, 0, 5, 200, 0, 70, 2, 0 };
    int fChr = 0;
    bool fRobot = false, fWhisper = false, fVocoder = false, fLoop = false;
    double fBaseR = 1, fGRate = 1, fTInc = 1, fP0 = 0, fAttInc = 1, fRelC = 0, fTrans = 0, fVs = 0.7, fOg = 1;
    double fBend = 0, fBendSt = 0, fTEnd = 1;
    double fSeed = 12345.0;
    double fB0 = 0, fB1 = 0, fB2 = 0, fA1 = 0, fA2 = 0;
    double fVbc[8][5] = {}, fRh[5] = {}, fRl[5] = {}, fRb[5] = {};
    double fEnvK = 0, fCmbD = 0, fChoInc = 0;
    double fCmb[2048] = {};
    std::vector<double> fCho = std::vector<double>(16384, 0.0);
    double fCmbW = 0, fChoW = 0, fChoT = 0;
    double fRh1 = 0, fRh2 = 0, fRh3 = 0, fRh4 = 0, fRl1 = 0, fRl2 = 0, fRl3 = 0, fRl4 = 0, fRb1 = 0, fRb2 = 0, fRb3 = 0, fRb4 = 0;
    Voice fV[kVoices];
    Grain fG[kGrains];
    std::vector<double> fFile, fBuiltin;
    const double* fBuf = nullptr;
    bool fFileOk = false;
    double fFsr = 48000.0, fNfr = 0, fPer = 320, fBuiltinPer = 320;
    MidiEv fMq[kMaxEvents];
    uint32_t fMqN = 0, fMqI = 0, fSi = 0;
};

} // namespace nullvk
