/*
 * NULL JSFX - Assisted Monitor Correction: the DSP of assisted_monitor_correction.jsfx in double,
 * in the EEL2 order
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Learn Left, Right or Both plays a logarithmic sweep on that speaker (silence before and after)
 * and listens to the microphone on the inputs; the sent and the heard signal go through the same
 * bank of 1/12-octave band-passes, and each band's heard over sent energy (less the noise of the
 * first silence) is the response. Passes of a speaker are averaged; from the average, fixed rules
 * (AssistedTargets.hpp, "monitor") fit eight bells per channel, which Learn writes into its own
 * sliders 9-60 before it sets Learn (slider 1) back to Off and Mode (slider 7) to Mute, as the JSFX
 * does in its code. Playing: ten biquads per channel (the bells, then the Target's two shelves),
 * at the level that keeps the largest boost from clipping. All buffers are members: nothing is
 * allocated.
 */

#pragma once

#include "AssistedTargets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace nullassistedmc {

static constexpr int kNumValues = 60; // slider1..slider60 of assisted_monitor_correction.jsfx
static constexpr int kMaxBands = 128;

// slider index (from 0) of bell b (0-7) of channel c: frequency; +1 gain, +2 Q
inline constexpr int bellSlider(int c, int b) { return 10 + c * 24 + b * 3; }

class AssistedMonitorCorrectionProcessor {
public:
    // s[i] is slider i+1 (the JSFX's doubles)
    double s[kNumValues];

    AssistedMonitorCorrectionProcessor()
    {
        const double def[10] = { 0, 0, 0, 3, 100, -20, 0, 0, 0, 0 };
        for (int i = 0; i < 10; ++i)
            s[i] = def[i];
        for (int c = 0; c < 2; ++c)
            for (int b = 0; b < 8; ++b)
            {
                s[bellSlider(c, b)] = 100;
                s[bellSlider(c, b) + 1] = 0;
                s[bellSlider(c, b) + 2] = 1;
            }
        s[58] = 0;
        s[59] = 0;
    }

    // the JSFX's @init
    void setSampleRate(double sr)
    {
        using namespace nullassisted;
        fSr = sr;
        std::memset(fFc, 0, sizeof(fFc));
        std::memset(fB0, 0, sizeof(fB0));
        std::memset(fA1, 0, sizeof(fA1));
        std::memset(fA2, 0, sizeof(fA2));
        std::memset(fRz1, 0, sizeof(fRz1));
        std::memset(fRz2, 0, sizeof(fRz2));
        std::memset(fMz1, 0, sizeof(fMz1));
        std::memset(fMz2, 0, sizeof(fMz2));
        std::memset(fEr, 0, sizeof(fEr));
        std::memset(fEm, 0, sizeof(fEm));
        std::memset(fEn, 0, sizeof(fEn));
        std::memset(fSum, 0, sizeof(fSum));
        std::memset(fResp, 0, sizeof(fResp));
        std::memset(fEf, 0, sizeof(fEf));
        std::memset(fEb, 0, sizeof(fEb));
        std::memset(fD, 0, sizeof(fD));
        std::memset(fD0, 0, sizeof(fD0));
        std::memset(fBf, 0, sizeof(fBf));
        std::memset(fBg, 0, sizeof(fBg));
        std::memset(fBq, 0, sizeof(fBq));
        std::memset(fLend, 0, sizeof(fLend));
        std::memset(fN, 0, sizeof(fN));
        std::memset(fCf, 0, sizeof(fCf));
        std::memset(fZ, 0, sizeof(fZ));
        std::memset(fMag, 0, sizeof(fMag));
        const double q = std::sqrt(std::pow(2.0, 1 / kMcBandsPerOctave)) / (std::pow(2.0, 1 / kMcBandsPerOctave) - 1);
        fNv = 0;
        for (int k = 0; k < int(kMcBands) && k < kMaxBands; ++k)
        {
            const double f = kMcLowest * std::pow(2.0, double(k) / kMcBandsPerOctave);
            fFc[k] = f;
            if (f <= 0.45 * sr)
            {
                const double w = 2 * M_PI * (f / sr);
                const double al = std::sin(w) / (2 * q);
                fB0[k] = al / (1 + al);
                fA1[k] = (-2 * std::cos(w)) / (1 + al);
                fA2[k] = (1 - al) / (1 + al);
                fNv = k + 1;
            }
        }
        const double fhi = std::min(20000.0, 0.45 * sr);
        fLnr = std::log(fhi / kMcLowest);
        fSlen = std::floor(kMcSweep * sr);
        fNpre = std::floor(kMcPreroll * sr);
        fNtail = std::floor(kMcTail * sr);
        fNfade = std::floor(kMcFade * (sr / 1000));
        fOn = false;
        fPrev = 0;
        fStat = 0;
        fPh = 0;
        fT = 0;
        fCh = 0;
        fBoth = false;
        fG = 1;
        update();
    }

    // the JSFX's update(): the biquads, the whole curve and the level from the sliders
    void update()
    {
        using namespace nullassisted;
        fTgt = std::max(0, std::min(kMcTargets - 1, int(std::floor(s[1] + 0.5))));
        const bool full = s[2] >= 0.5;
        const double amt = s[4] / 100;
        fMode = int(std::floor(s[6] + 0.5));
        read();
        for (int c = 0; c < 2; ++c)
        {
            for (int b = 0; b < 8; ++b)
            {
                const int i = c * 8 + b;
                double g = std::min(fBg[i] * amt, s[3]);
                if (b >= int(kMcLowBells) && !full)
                    g = 0;
                peak(fCf[c * 10 + b], fBf[i], g, fBq[i]);
            }
            shelf(fCf[c * 10 + 8], kMcLowShelfHz[fTgt], kMcLowShelfDb[fTgt], false);
            shelf(fCf[c * 10 + 9], kMcHighShelfHz[fTgt], kMcHighShelfDb[fTgt], true);
        }
        double mx = 0;
        for (int c = 0; c < 2; ++c)
            for (int k = 0; k < fNv; ++k)
            {
                const double w = 2 * M_PI * (fFc[k] / fSr);
                double m = 0;
                for (int i = 0; i < 10; ++i)
                    m += bqdb(fCf[c * 10 + i], w);
                fMag[c * kMaxBands + k] = m;
                mx = std::max(mx, m);
            }
        fPre = -mx;
        fG = std::pow(10.0, (s[7] - mx) / 20);
    }

    // the JSFX's @block. Returns true when the sliders changed (Clear).
    bool block()
    {
        bool changed = false;
        const int l = int(std::floor(s[0] + 0.5));
        int lnow = l;
        if (l == 4)
        {
            std::memset(fSum, 0, sizeof(fSum));
            for (int k = 0; k < 16; ++k)
            {
                fBf[k] = 100;
                fBg[k] = 0;
                fBq[k] = 1;
            }
            fN[0] = fN[1] = 0;
            fLend[0] = fLend[1] = 0;
            write(0);
            write(1);
            fOn = false;
            fPh = 0;
            fStat = 0;
            s[0] = 0;
            lnow = 0;
            update();
            changed = true;
        }
        else if (l >= 1 && fPrev == 0 && !fOn)
        {
            fBoth = l == 3;
            fCh = l == 2 ? 1 : 0;
            passStart();
            fOn = true;
        }
        else if (l == 0 && fOn)
        {
            fOn = false;
            fPh = 0;
            fStat = 4;
        }
        fPrev = lnow;
        return changed;
    }

    // the JSFX's @sample over a block; returns true when a pass ended and wrote its sliders
    bool process(const float* inL, const float* inR, float* outL, float* outR, uint32_t frames)
    {
        bool changed = false;
        for (uint32_t i = 0; i < frames; ++i)
        {
            double l = inL[i], r = inR[i];
            if (tick(l, r))
                changed = true;
            outL[i] = float(l);
            outR[i] = float(r);
        }
        return changed;
    }

    // one sample in place; returns true when a pass ended
    bool tick(double& spl0, double& spl1)
    {
        using namespace nullassisted;
        bool changed = false;
        if (fOn)
        {
            double x = 0;
            if (fPh == 2)
            {
                const double e = fT < fNfade ? 0.5 - 0.5 * std::cos(M_PI * (fT / fNfade))
                                 : fT >= fSlen - fNfade ? 0.5 - 0.5 * std::cos(M_PI * ((fSlen - fT) / fNfade))
                                                        : 1.0;
                x = fLv * e * std::sin(2 * M_PI * fSph);
                fSph += (kMcLowest * std::exp(fLnr * (fT / fSlen))) / fSr;
                fSph -= std::floor(fSph);
            }
            const double m = (spl0 + spl1) * 0.5;
            if (std::fabs(m) >= 0.999)
                fClip = true;
            for (int k = 0; k < fNv; ++k)
            {
                double y = fB0[k] * x + fRz1[k];
                fRz1[k] = fRz2[k] - fA1[k] * y;
                fRz2[k] = -(fB0[k] * x + fA2[k] * y);
                if (fPh >= 2)
                    fEr[k] += y * y;
                y = fB0[k] * m + fMz1[k];
                fMz1[k] = fMz2[k] - fA1[k] * y;
                fMz2[k] = -(fB0[k] * m + fA2[k] * y);
                if (fPh >= 2)
                    fEm[k] += y * y;
                else
                    fEn[k] += y * y;
            }
            spl0 = fCh == 0 ? x : 0;
            spl1 = fCh == 1 ? x : 0;
            fT += 1;
            if (fPh == 1 && fT >= fNpre)
            {
                fPh = 2;
                fT = 0;
            }
            else if (fPh == 2 && fT >= fSlen)
            {
                fPh = 3;
                fT = 0;
            }
            else if (fPh == 3 && fT >= fNtail)
            {
                passEnd();
                changed = true;
            }
        }
        else if (fMode == 2)
        {
            spl0 = 0;
            spl1 = 0;
        }
        else if (fMode == 1)
        {
            spl0 *= fG;
            spl1 *= fG;
        }
        else
        {
            for (int c = 0; c < 2; ++c)
            {
                double x = c == 0 ? spl0 : spl1;
                for (int i = 0; i < 10; ++i)
                {
                    const double* p = fCf[c * 10 + i];
                    double* z = fZ[c * 10 + i];
                    const double y = p[0] * x + z[0];
                    z[0] = (p[1] * x - p[3] * y) + z[1];
                    z[1] = p[2] * x - p[4] * y;
                    x = y;
                }
                (c == 0 ? spl0 : spl1) = x * fG;
            }
        }
        return changed;
    }

    // for the interface
    bool learning() const { return fOn; }
    int channel() const { return fCh; }
    bool both() const { return fBoth; }
    int status() const { return fStat; } // 0 none, 1 learned, 2 no microphone, 3 clipping, 4 stopped
    // 0..1 of the whole Learn (Both: two passes)
    double progress() const
    {
        const double pass = fNpre + fSlen + fNtail;
        const double done = (fPh == 1 ? fT : fPh == 2 ? fNpre + fT : fPh == 3 ? fNpre + fSlen + fT : 0) / pass;
        return fBoth ? (fCh == 0 ? done * 0.5 : 0.5 + done * 0.5) : done;
    }
    double preamp() const { return fPre; }
    int bands() const { return fNv; }
    double bandHz(int k) const { return fFc[k]; }
    int positions(int c) const { return int(fN[c]); }
    double response(int c, int k) const { return fResp[c * kMaxBands + k]; }
    double curve(int c, int k) const { return fMag[c * kMaxBands + k]; }
    // the level (dB) of channel c's whole curve at f (Hz), at the current sample rate
    double curveAt(int c, double f) const
    {
        const double w = 2 * M_PI * (std::min(f, 0.45 * fSr) / fSr);
        double m = 0;
        for (int i = 0; i < 10; ++i)
            m += bqdb(fCf[c * 10 + i], w);
        return m;
    }

private:
    static double bqdb(const double* c, double w)
    {
        const double c1 = std::cos(w), c2 = std::cos(2 * w);
        const double nu = c[0] * c[0] + c[1] * c[1] + c[2] * c[2] + 2 * (c[0] * c[1] + c[1] * c[2]) * c1 + 2 * c[0] * c[2] * c2;
        const double de = 1 + c[3] * c[3] + c[4] * c[4] + 2 * (c[3] + c[3] * c[4]) * c1 + 2 * c[4] * c2;
        return 10 * std::log10(std::max(nu, 1e-30) / std::max(de, 1e-30));
    }

    static double belldb(double x, double g, double q)
    {
        const double a = std::pow(10.0, g / 40);
        const double u = (1 - x * x) * (1 - x * x);
        const double p = x * (a / q);
        const double r = x / (a * q);
        return 10 * std::log10((u + p * p) / (u + r * r));
    }

    void peak(double* p, double f, double g, double q) const
    {
        const double a = std::pow(10.0, g / 40);
        const double w = 2 * M_PI * (std::min(f, 0.45 * fSr) / fSr);
        const double al = std::sin(w) / (2 * q);
        const double cw = std::cos(w);
        const double a0 = 1 + al / a;
        p[0] = (1 + al * a) / a0;
        p[1] = (-2 * cw) / a0;
        p[2] = (1 - al * a) / a0;
        p[3] = (-2 * cw) / a0;
        p[4] = (1 - al / a) / a0;
    }

    void shelf(double* p, double f, double g, bool high) const
    {
        const double a = std::pow(10.0, g / 40);
        const double w = 2 * M_PI * (std::min(f, 0.45 * fSr) / fSr);
        const double cw = std::cos(w);
        const double sa = 2 * std::sqrt(a) * (std::sin(w) * 0.7071067811865476);
        double b0, b1, b2, a0, a1, a2;
        if (high)
        {
            b0 = a * (((a + 1) + ((a - 1) * cw)) + sa);
            b1 = -2 * a * ((a - 1) + ((a + 1) * cw));
            b2 = a * (((a + 1) + ((a - 1) * cw)) - sa);
            a0 = ((a + 1) - ((a - 1) * cw)) + sa;
            a1 = 2 * ((a - 1) - ((a + 1) * cw));
            a2 = ((a + 1) - ((a - 1) * cw)) - sa;
        }
        else
        {
            b0 = a * (((a + 1) - ((a - 1) * cw)) + sa);
            b1 = 2 * a * ((a - 1) - ((a + 1) * cw));
            b2 = a * (((a + 1) - ((a - 1) * cw)) - sa);
            a0 = ((a + 1) + ((a - 1) * cw)) + sa;
            a1 = -2 * ((a - 1) + ((a + 1) * cw));
            a2 = ((a + 1) + ((a - 1) * cw)) - sa;
        }
        p[0] = b0 / a0;
        p[1] = b1 / a0;
        p[2] = b2 / a0;
        p[3] = a1 / a0;
        p[4] = a2 / a0;
    }

    void read()
    {
        for (int c = 0; c < 2; ++c)
            for (int b = 0; b < 8; ++b)
            {
                fBf[c * 8 + b] = s[bellSlider(c, b)];
                fBg[c * 8 + b] = s[bellSlider(c, b) + 1];
                fBq[c * 8 + b] = s[bellSlider(c, b) + 2];
            }
    }

    void write(int c)
    {
        s[8 + c] = std::min(99.0, fN[c]);
        s[58 + c] = std::max(0.0, std::min(1000.0, std::floor(fLend[c] + 0.5)));
        for (int b = 0; b < 8; ++b)
        {
            s[bellSlider(c, b)] = fBf[c * 8 + b];
            s[bellSlider(c, b) + 1] = fBg[c * 8 + b];
            s[bellSlider(c, b) + 2] = fBq[c * 8 + b];
        }
    }

    void passStart()
    {
        std::memset(fRz1, 0, sizeof(fRz1));
        std::memset(fRz2, 0, sizeof(fRz2));
        std::memset(fMz1, 0, sizeof(fMz1));
        std::memset(fMz2, 0, sizeof(fMz2));
        std::memset(fEr, 0, sizeof(fEr));
        std::memset(fEm, 0, sizeof(fEm));
        std::memset(fEn, 0, sizeof(fEn));
        fT = 0;
        fPh = 1;
        fSph = 0;
        fClip = false;
        fLv = std::pow(10.0, s[5] / 20);
    }

    void passEnd()
    {
        using namespace nullassisted;
        const int c = fCh;
        const double sc = (fSlen + fNtail) / fNpre;
        double mid = 0, nm = 0;
        for (int k = 0; k < fNv; ++k)
        {
            fEm[k] = std::max(fEm[k] - fEn[k] * sc, kMcNoiseShare * fEm[k]);
            fEm[k] = fEr[k] > 0 ? fEm[k] / fEr[k] : 0;
            if (fFc[k] >= kMcMidLo && fFc[k] <= kMcMidHi)
            {
                mid += 10 * std::log10(std::max(fEm[k], 1e-30));
                nm += 1;
            }
        }
        mid = nm > 0 ? mid / nm : -300;
        if (fClip)
            fStat = 3;
        else if (mid < kMcMinSignal)
            fStat = 2;
        else
        {
            fStat = 1;
            if (std::fabs(fN[c] - s[8 + c]) > 0.5)
            {
                std::memset(fSum + c * kMaxBands, 0, sizeof(double) * kMaxBands);
                fN[c] = 0;
            }
            const double r = std::pow(10.0, -mid / 10);
            for (int k = 0; k < fNv; ++k)
                fSum[c * kMaxBands + k] += fEm[k] * r;
            fN[c] += 1;
            fit(c);
        }
        if (fStat == 1 && fBoth && c == 0)
        {
            fCh = 1;
            passStart();
        }
        else
        {
            fOn = false;
            fPh = 0;
            fPrev = 0;
            s[0] = 0;
            if (fStat == 1)
                s[6] = 2;
            update();
        }
    }

    void fit(int c)
    {
        using namespace nullassisted;
        const double n = fN[c];
        double* r = fResp + c * kMaxBands;
        const double* sm = fSum + c * kMaxBands;
        for (int k = 0; k < fNv; ++k)
            r[k] = 10 * std::log10(std::max(sm[k] / n, 1e-30));
        const int fine = int(kMcFine), broad = int(kMcBroad);
        for (int k = 0; k < fNv; ++k)
        {
            int lo = std::max(0, k - fine), hi = std::min(fNv - 1, k + fine);
            double a = 0;
            for (int j = lo; j <= hi; ++j)
                a += r[j];
            fEf[k] = a / double((hi - lo) + 1);
            lo = std::max(0, k - broad);
            hi = std::min(fNv - 1, k + broad);
            a = 0;
            for (int j = lo; j <= hi; ++j)
                a += r[j];
            fEb[k] = a / double((hi - lo) + 1);
        }
        int kc = 0;
        while (kc < fNv && fEb[kc] < kMcLowEnd)
            ++kc;
        if (kc >= fNv)
            kc = 0;
        fLend[c] = fFc[kc];
        const int kb = kc + int(std::floor(kMcBoostMargin * kMcBandsPerOctave + 0.5));
        for (int k = 0; k < fNv; ++k)
        {
            const double e = fEf[k], bb = fEb[k];
            double d = e > 0 ? -e : std::min(std::max(0.0, -bb), -e);
            if (k < kb)
                d = std::min(d, 0.0);
            d = std::max(kMcMaxCut, std::min(kMcMaxBoost, d));
            if (std::fabs(d) < kMcDeadband || fFc[k] > kMcFullHz)
                d = 0;
            fD[k] = d;
            fD0[k] = d;
        }
        for (int b = 0; b < 8; ++b)
        {
            const int i = c * 8 + b;
            double rlo, rhi, qlo, qhi;
            if (b < int(kMcLowBells))
            {
                rlo = 0; rhi = kMcLowHz; qlo = kMcLowQMin; qhi = kMcLowQMax;
            }
            else
            {
                rlo = kMcLowHz; rhi = kMcFullHz; qlo = kMcHighQMin; qhi = kMcHighQMax;
            }
            int k0 = -1;
            double a = 0;
            for (int k = 0; k < fNv; ++k)
                if (fFc[k] > rlo && fFc[k] <= rhi && fD[k] * fD0[k] > 0 && std::fabs(fD[k]) > a)
                {
                    a = std::fabs(fD[k]);
                    k0 = k;
                }
            if (k0 >= 0 && a >= kMcDeadband)
            {
                double g = fD[k0];
                int kl = k0;
                while (kl > 0 && fD[kl - 1] * g > 0 && std::fabs(fD[kl - 1]) >= 0.5 * std::fabs(g))
                    --kl;
                int kr = k0;
                while (kr < fNv - 1 && fD[kr + 1] * g > 0 && std::fabs(fD[kr + 1]) >= 0.5 * std::fabs(g))
                    ++kr;
                const double bw = double((kr - kl) + 1) / kMcBandsPerOctave;
                double q = 1 / (std::exp(0.5 * std::log(2.0) * bw) - std::exp(-0.5 * std::log(2.0) * bw));
                q = std::max(qlo, std::min(qhi, q));
                g = std::max(kMcMaxCut, std::min(kMcMaxBoost, g));
                const double f = std::floor(fFc[k0] * 10 + 0.5) / 10;
                g = std::floor(g * 100 + 0.5) / 100;
                q = std::floor(q * 100 + 0.5) / 100;
                fBf[i] = f;
                fBg[i] = g;
                fBq[i] = q;
                for (int k = 0; k < fNv; ++k)
                    fD[k] -= belldb(fFc[k] / f, g, q);
            }
            else
            {
                fBf[i] = 100;
                fBg[i] = 0;
                fBq[i] = 1;
            }
        }
        write(c);
    }

    double fSr = 48000;
    int fNv = 0;
    double fFc[kMaxBands], fB0[kMaxBands], fA1[kMaxBands], fA2[kMaxBands];
    double fRz1[kMaxBands], fRz2[kMaxBands], fMz1[kMaxBands], fMz2[kMaxBands];
    double fEr[kMaxBands], fEm[kMaxBands], fEn[kMaxBands];
    double fSum[2 * kMaxBands], fResp[2 * kMaxBands], fMag[2 * kMaxBands];
    double fEf[kMaxBands], fEb[kMaxBands], fD[kMaxBands], fD0[kMaxBands];
    double fBf[16], fBg[16], fBq[16], fLend[2], fN[2];
    double fCf[20][5], fZ[20][2];
    double fLnr = 0, fSlen = 0, fNpre = 0, fNtail = 0, fNfade = 0;
    double fT = 0, fSph = 0, fLv = 0, fG = 1, fPre = 0;
    int fPh = 0, fCh = 0, fStat = 0, fTgt = 0, fMode = 0, fPrev = 0;
    bool fOn = false, fBoth = false, fClip = false;
};

} // namespace nullassistedmc
