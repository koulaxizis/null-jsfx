/*
 * NULL JSFX - Assisted Feedback Suppressor, framework-independent DSP core
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Port of DATA/Effects/null_jsfx/assisted_feedback_suppressor.jsfx in double, in the EEL2 order.
 * The audio goes through up to 36 peaking biquads with negative gain (transposed direct form II):
 * slots 0-11 the fixed notches (both channels), 12-23 the live notches of the left channel (of
 * both with Link Linked), 24-35 those of the right channel (Link Dual Mono); no latency. Every hop
 * (N/8 samples) the last N samples of the notched signal get a Hann window and an FFT (the plain
 * radix-2 one of Feedback Finder: EEL2's fft computes the same transform); hits are local maxima
 * between the limits, within 30 dB of the loudest bin and Sensitivity dB above their 1/3-octave
 * mean; a hit joins the candidate whose first bin is within one bin of it; a candidate hit for
 * Hold time whose level did not fall by more than 1 dB (Music: rose 6 dB/s) rings, and the
 * loudest such, within 12 dB of the loudest bin, acts: it deepens the notch of its kind that is
 * near by 3 dB, or takes a new notch at -6 dB. Learn makes fixed notches and writes them into the
 * hidden sliders s[12..36] when it stops; Live makes live notches that lift after Lift time.
 * EEL2's fuzzy == (1e-5) is kept where the JSFX compares two values for equality.
 */

#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace nullafs {

static constexpr int kNumValues = 37;   // slider1..slider37
static constexpr int kSlots = 36;       // notch slots
static constexpr int kMaxN = 16384;     // FFT size above 132.3 kHz
static constexpr int kRing = 65536;
static constexpr int kCand = 16;        // candidates a channel
static constexpr int kHits = kMaxN / 4 + 16;

// the sliders' defaults, as the JSFX header
static const double kDefaults[kNumValues] = { 0, 1, 0, 12, -12, 1, 3, 80, 12000, 0, 0, 0, 0,
                                               0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                                               0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };

inline bool eelEq(double a, double b) noexcept { return std::fabs(a - b) < 0.00001; }
// EEL2's %: whole numbers, 0 for a divisor below 1
inline double eelMod(double a, double b) noexcept
{
    const unsigned d = unsigned(std::fabs(b));
    return d ? double(unsigned(std::fabs(a)) % d) : 0.0;
}

// what the interface draws; written by the audio thread, read by the UI
struct View {
    float spec[2][kMaxN / 2 + 1] = {};
    float freq[kSlots] = {}, depth[kSlots] = {}, target[kSlots] = {}; // Hz, playing and target depth (dB)
    std::atomic<int> n { 4096 };
    std::atomic<int> frames { 0 };
    std::atomic<float> sampleRate { 48000.0f };
    std::atomic<float> df { 11.71875f };
    std::atomic<int> learning { 0 };
    std::atomic<int> hold { 0 };   // the HOLD lamp: a new fixed notch in the last 2 s
    std::atomic<int> dual { 0 };
    std::atomic<int> writes { 0 }; // the plugin wrote its sliders (Learn stopped, Clear)
};

class FeedbackSuppressor {
public:
    FeedbackSuppressor()
        : fRing(2 * kRing), fWin(kMaxN), fRe(kMaxN), fIm(kMaxN), fTwR(kMaxN / 2), fTwI(kMaxN / 2), fDb(kMaxN / 2 + 1),
          fCs(kMaxN / 2 + 2), fSpec(2 * (kMaxN / 2 + 1)), fHk(kHits), fHp(kHits)
    {
    }

    void setView(View* v) noexcept { fView = v; }

    // @init (null_init)
    void setSampleRate(double sr) noexcept
    {
        fSr = sr;
        fN = sr > 132300 ? 16384 : sr > 66150 ? 8192 : 4096;
        fNb = fN / 2 + 1;
        fHop = fN / 8;
        fDf = sr / fN;
        fNorm = 16.0 / (double(fN) * fN);
        fRc = std::exp(-fHop / (sr * 0.3));
        for (int i = 0; i < fN; ++i)
            fWin[i] = 0.5 - 0.5 * std::cos(2.0 * 3.141592653589793 * i / fN);
        for (int k = 0; k < fN / 2; ++k)
        {
            fTwR[k] = std::cos(-2.0 * 3.141592653589793 * k / fN);
            fTwI[k] = std::sin(-2.0 * 3.141592653589793 * k / fN);
        }
        std::fill(fRing.begin(), fRing.end(), 0.0);
        std::fill(fDb.begin(), fDb.end(), 0.0);
        std::fill(fCs.begin(), fCs.end(), 0.0);
        std::fill(fSpec.begin(), fSpec.end(), 0.0);
        std::memset(fCon, 0, sizeof(fCon));
        std::memset(fCb0, 0, sizeof(fCb0));
        std::memset(fCbin, 0, sizeof(fCbin));
        std::memset(fCn, 0, sizeof(fCn));
        std::memset(fCm, 0, sizeof(fCm));
        std::memset(fCl0, 0, sizeof(fCl0));
        std::memset(fCnew, 0, sizeof(fCnew));
        std::memset(fCls, 0, sizeof(fCls));
        std::memset(fCw, 0, sizeof(fCw));
        std::memset(fNf, 0, sizeof(fNf));
        std::memset(fNt, 0, sizeof(fNt));
        std::memset(fNc, 0, sizeof(fNc));
        std::memset(fNl, 0, sizeof(fNl));
        std::memset(fNr, 0, sizeof(fNr));
        std::memset(fCf, 0, sizeof(fCf));
        std::memset(fZ, 0, sizeof(fZ));
        fWp = 0;
        fHc = 0;
        fUc = 0;
        fHold = 0;
        fLearn = false;
        fLprev = false;
        fLivePrev = -1;
        fLinkPrev = -1;
        if (fView)
        {
            fView->n.store(fN, std::memory_order_relaxed);
            fView->sampleRate.store(float(sr), std::memory_order_relaxed);
            fView->df.store(float(fDf), std::memory_order_relaxed);
        }
    }

    // a transport start (null_tr): REAPER resets the plugin at Play, Record and a render. The
    // filters and the analysis start again and the live notches go, as after loading; the fixed
    // notches stay, from the sliders s or, during a ring-out, as far as Learn has set them
    void transportStart(const double* s) noexcept
    {
        const bool l = fLearn, lp = fLprev;
        const double h = fHold;
        double nf[12], nt[12], nc[12], nl[12];
        for (int i = 0; i < 12; ++i)
        {
            nf[i] = fNf[i];
            nt[i] = fNt[i];
            nc[i] = fNc[i];
            nl[i] = fNl[i];
        }
        setSampleRate(fSr);
        fLearn = l;
        fLprev = lp;
        fHold = h;
        if (l)
            for (int i = 0; i < 12; ++i)
            {
                fNf[i] = nf[i];
                fNt[i] = nt[i];
                fNc[i] = nc[i];
                fNl[i] = nl[i];
            }
        setParams(s);
        for (int i = 0; i < 12; ++i)
            if (!eelEq(fNc[i], 0))
                coefs(i);
    }

    // @slider, from the sliders s (the JSFX's doubles)
    void setParams(const double* s) noexcept
    {
        std::memcpy(fS, s, sizeof(fS));
        fLive = int(std::floor(s[1] + 0.5));
        fMusic = s[2] >= 0.5;
        fSens = s[3];
        fMax = std::min(-3.0, s[4]);
        fBw = s[5] < 0.5 ? 0.2 : s[5] < 1.5 ? 0.1 : s[5] < 2.5 ? 0.05 : 0.025;
        fQ = std::sqrt(std::pow(2.0, fBw)) / (std::pow(2.0, fBw) - 1);
        fHw = std::pow(2.0, fBw / 2) - 1;
        const int lt = int(std::floor(s[6] + 0.5));
        fLiftN = lt == 1 ? 10 * fSr : lt == 2 ? 30 * fSr : lt == 3 ? 60 * fSr : lt == 4 ? 300 * fSr : 0;
        fLo = s[7];
        fHi = std::max(s[7], s[8]);
        fDual = s[10] >= 0.5;
        fOut = std::pow(10.0, s[11] / 20);
        fHoldN = std::max(4.0, std::floor((fMusic ? 1 : 0.5) * fSr / fHop + 0.5));
        fHoldL = std::max(4.0, std::floor(0.4 * fSr / fHop + 0.5));
        if (!fLearn)
            read();
        if (fLive != fLivePrev || int(fDual) != fLinkPrev)
        {
            if ((fLive == 0 && fLivePrev >= 0) || (int(fDual) != fLinkPrev && fLinkPrev >= 0))
            {
                clearLive(0);
                clearLive(1);
            }
            fLivePrev = fLive;
            fLinkPrev = int(fDual);
        }
        if (fView)
            fView->dual.store(fDual ? 1 : 0, std::memory_order_relaxed);
    }

    // @block: Learn and Clear. Writes into s what the JSFX writes into its sliders; returns true
    // when it did (Learn stopped, Clear)
    bool block(double* s) noexcept
    {
        bool wrote = false;
        std::memcpy(fS, s, sizeof(fS));
        const bool l = s[0] >= 0.5;
        if (l && !fLprev)
        {
            for (int i = 0; i < 12; ++i)
                fNt[i] = 0;
            clearCand();
            fLearn = true;
        }
        else if (!l && fLprev)
        {
            fLearn = false;
            write(s);
            wrote = true;
        }
        fLprev = l;
        const int cl = int(std::floor(s[9] + 0.5));
        if (cl >= 1)
        {
            clearLive(0);
            clearLive(1);
            clearCand();
            if (cl == 2)
            {
                for (int i = 0; i < 12; ++i)
                    fNt[i] = 0;
                if (!fLearn)
                    write(s);
            }
            s[9] = 0;
            fS[9] = 0;
            wrote = true;
        }
        fOn = fLearn || fLive == 1;
        fHn = fLearn ? fHoldL : fHoldN;
        fHm = std::floor(fHn / 2);
        fHq = std::floor(fHn / 4);
        if (fView)
            fView->learning.store(fLearn ? 1 : 0, std::memory_order_relaxed);
        if (wrote && fView)
            fView->writes.fetch_add(1, std::memory_order_release);
        return wrote;
    }

    void process(const float* inL, const float* inR, float* outL, float* outR, uint32_t frames) noexcept
    {
        for (uint32_t i = 0; i < frames; ++i)
        {
            double a = inL[i], b = inR[i];
            tick(a, b);
            outL[i] = float(a);
            outR[i] = float(b);
        }
        publish();
    }

    void process(const double* inL, const double* inR, double* outL, double* outR, uint32_t frames) noexcept
    {
        for (uint32_t i = 0; i < frames; ++i)
        {
            double a = inL[i], b = inR[i];
            tick(a, b);
            outL[i] = a;
            outR[i] = b;
        }
        publish();
    }

    double freq(int k) const noexcept { return fNf[k]; }
    double target(int k) const noexcept { return fNt[k]; }
    double current(int k) const noexcept { return fNc[k]; }
    const double* coef(int k) const noexcept { return fCf + k * 5; }

    // @sample
    void tick(double& spl0, double& spl1) noexcept
    {
        fUc += 1;
        if (fUc >= 32)
        {
            fUc = 0;
            const double step = 3.0 * 32 / (0.05 * fSr);
            for (int i = 0; i < kSlots; ++i)
                if (!eelEq(fNc[i], fNt[i]))
                {
                    fNc[i] = fNc[i] > fNt[i] ? std::max(fNt[i], fNc[i] - step) : std::min(fNt[i], fNc[i] + step);
                    if (eelEq(fNc[i], 0))
                        fZ[i * 4] = fZ[i * 4 + 1] = fZ[i * 4 + 2] = fZ[i * 4 + 3] = 0;
                    else
                        coefs(i);
                }
            if (fHold > 0)
                fHold = std::max(0.0, fHold - 32);
        }

        double x = spl0;
        for (int i = 0; i < 24; ++i)
            if (fNc[i] < 0)
            {
                const double* p = fCf + i * 5;
                double* z = fZ + i * 4;
                const double y = p[0] * x + z[0];
                z[0] = p[1] * x - p[3] * y + z[1];
                z[1] = p[2] * x - p[4] * y;
                x = y;
            }
        const double x0 = x;
        x = spl1;
        for (int i = 0; i < 24; ++i)
        {
            const int c = fDual && i >= 12 ? i + 12 : i;
            if (fNc[c] < 0)
            {
                const double* p = fCf + c * 5;
                double* z = fZ + c * 4 + 2;
                const double y = p[0] * x + z[0];
                z[0] = p[1] * x - p[3] * y + z[1];
                z[1] = p[2] * x - p[4] * y;
                x = y;
            }
        }
        const double x1 = x;

        if (fDual)
        {
            fRing[fWp] = x0;
            fRing[kRing + fWp] = x1;
        }
        else
            fRing[fWp] = (x0 + x1) * 0.5;
        fWp += 1;
        if (fWp >= kRing)
            fWp = 0;
        fHc += 1;
        if (fHc >= fHop)
        {
            fHc = 0;
            frame(0);
            lift(0);
            if (fDual)
            {
                frame(1);
                lift(1);
            }
            ++fFrames;
        }
        spl0 = x0 * fOut;
        spl1 = x1 * fOut;
    }

private:
    void coefs(int s) noexcept
    {
        const double f = std::max(10.0, std::min(fNf[s], 0.45 * fSr));
        const double q = std::min(fQ, f / 3);
        const double A = std::pow(10.0, fNc[s] / 40);
        const double w = 2 * 3.141592653589793 * f / fSr;
        const double cw = std::cos(w);
        const double al = std::sin(w) / (2 * q);
        const double a0 = 1 + al / A;
        double* p = fCf + s * 5;
        p[0] = (1 + al * A) / a0;
        p[1] = (-2 * cw) / a0;
        p[2] = (1 - al * A) / a0;
        p[3] = (-2 * cw) / a0;
        p[4] = (1 - al / A) / a0;
    }

    int freeSlot(int a, int n) const noexcept
    {
        int b = -1;
        for (int s = a; s < a + n; ++s)
            if (b < 0 && eelEq(fNt[s], 0) && eelEq(fNc[s], 0))
                b = s;
        for (int s = a; s < a + n; ++s)
            if (b < 0 && eelEq(fNt[s], 0))
                b = s;
        return b;
    }

    void act(int c, double f) noexcept
    {
        const int a = fLearn ? 0 : 12 + 12 * c, n = 12;
        // a live notch over a fixed one goes only as deep as Max Depth allows the two together
        double lim = fMax;
        if (!fLearn)
        {
            double fd = 0;
            for (int s = 0; s < 12; ++s)
                if (fNt[s] < 0 && std::fabs(f - fNf[s]) <= std::max(1.5, fNf[s] * fHw))
                    fd = std::min(fd, fNt[s]);
            lim = std::min(0.0, fMax - fd);
        }
        if (lim > -1)
            return;
        int b = -1;
        double bd = 1000000;
        for (int s = a; s < a + n; ++s)
            if (fNt[s] < 0)
            {
                const double hw = std::max(1.5, fNf[s] * fHw);
                const double d = std::fabs(f - fNf[s]);
                if (d <= hw && d < bd)
                {
                    bd = d;
                    b = s;
                }
            }
        if (b >= 0)
            fNt[b] = std::max(lim, fNt[b] - 3);
        else
        {
            b = freeSlot(a, n);
            if (b < 0 && !fLearn)
            {
                double w = -1000;
                b = a;
                for (int s = a; s < a + n; ++s)
                    if (fNt[s] > w || (eelEq(fNt[s], w) && fNl[s] > fNl[b]))
                    {
                        w = fNt[s];
                        b = s;
                    }
                fNc[b] = 0;
            }
            if (b >= 0)
            {
                fNf[b] = f;
                fNt[b] = std::max(lim, -6.0);
                if (fLearn)
                    fHold = std::floor(2 * fSr);
            }
        }
        if (b >= 0)
        {
            fNl[b] = 0;
            fNr[b] = 0;
        }
    }

    double prom(int k) const noexcept
    {
        const int h = std::max(3, int(std::floor(k * 0.12246204830937)));
        const int a = std::max(0, k - h), b = std::min(fNb - 1, k + h);
        return fDb[k] - (fCs[b + 1] - fCs[a]) / (b - a + 1);
    }

    // in-place iterative radix-2 FFT of fRe/fIm (length fN), natural order out
    void fft() noexcept
    {
        const int n = fN;
        for (int i = 1, j = 0; i < n; ++i)
        {
            int bit = n >> 1;
            for (; j & bit; bit >>= 1)
                j ^= bit;
            j ^= bit;
            if (i < j)
            {
                std::swap(fRe[i], fRe[j]);
                std::swap(fIm[i], fIm[j]);
            }
        }
        for (int len = 2; len <= n; len <<= 1)
        {
            const int stride = n / len;
            for (int k = 0; k < len / 2; ++k)
            {
                const double wr = fTwR[k * stride], wi = fTwI[k * stride];
                for (int i = k; i < n; i += len)
                {
                    const int j = i + len / 2;
                    const double tr = fRe[j] * wr - fIm[j] * wi, ti = fRe[j] * wi + fIm[j] * wr;
                    fRe[j] = fRe[i] - tr;
                    fIm[j] = fIm[i] - ti;
                    fRe[i] += tr;
                    fIm[i] += ti;
                }
            }
        }
    }

    void frame(int c) noexcept
    {
        int p = fWp - fN;
        if (p < 0)
            p += kRing;
        const double* ring = fRing.data() + c * kRing;
        for (int i = 0; i < fN; ++i)
        {
            fRe[i] = ring[p] * fWin[i];
            fIm[i] = 0.0;
            p += 1;
            if (p >= kRing)
                p = 0;
        }
        fft();
        double* sp = fSpec.data() + c * (kMaxN / 2 + 1);
        fCs[0] = 0.0;
        for (int k = 0; k < fNb; ++k)
        {
            const double pw = (fRe[k] * fRe[k] + fIm[k] * fIm[k]) * fNorm;
            fDb[k] = 10.0 * std::log10(pw + 1e-20);
            fCs[k + 1] = fCs[k] + fDb[k];
            const double s = sp[k];
            sp[k] = pw > s ? pw : s * fRc + pw * (1.0 - fRc);
        }

        const int k0 = int(std::max(1.0, std::ceil(fLo / fDf)));
        const int k1 = int(std::min(double(fNb - 2), std::floor(fHi / fDf)));
        double mx = -1000.0;
        for (int k = k0; k <= k1; ++k)
            if (fDb[k] > mx)
                mx = fDb[k];

        int nh = 0;
        for (int k = k0; k <= k1; ++k)
            if (fDb[k] > fDb[k - 1] && fDb[k] >= fDb[k + 1] && fDb[k] >= mx - 30)
            {
                const double pr = prom(k);
                if (pr >= fSens)
                {
                    fHk[nh] = k;
                    fHp[nh] = pr;
                    nh += 1;
                }
            }
        for (int i = 1; i < nh; ++i)
        {
            const int k = fHk[i];
            const double pr = fHp[i];
            int j = i - 1;
            while (j >= 0 && fHp[j] < pr)
            {
                fHk[j + 1] = fHk[j];
                fHp[j + 1] = fHp[j];
                j -= 1;
            }
            fHk[j + 1] = k;
            fHp[j + 1] = pr;
        }

        const int cb = c * kCand;
        for (int t = 0; t < kCand; ++t)
            fCnew[cb + t] = 0;
        for (int i = 0; i < nh; ++i)
        {
            const int k = fHk[i];
            int best = -1;
            int bd = 2;
            for (int t = 0; t < kCand; ++t)
                if (fCon[cb + t] && fCnew[cb + t] == 0)
                {
                    const int d = std::abs(fCb0[cb + t] - k);
                    if (d < bd)
                    {
                        bd = d;
                        best = t;
                    }
                }
            if (best < 0)
            {
                for (int t = 0; best < 0 && t < kCand; ++t)
                    if (fCon[cb + t] == 0)
                        best = t;
                if (best < 0)
                {
                    double w = 1000000;
                    for (int t = 0; t < kCand; ++t)
                        if (fCnew[cb + t] == 0 && fCn[cb + t] < w)
                        {
                            w = fCn[cb + t];
                            best = t;
                        }
                }
                if (best >= 0)
                {
                    fCon[cb + best] = 1;
                    fCb0[cb + best] = k;
                    fCn[cb + best] = 0;
                }
            }
            if (best >= 0)
            {
                fCnew[cb + best] = 1;
                fCbin[cb + best] = k;
            }
        }

        int best = -1;
        double bl = -1000;
        for (int t = 0; t < kCand; ++t)
        {
            const int j = cb + t;
            if (!fCon[j])
                continue;
            if (fCnew[j])
            {
                fCm[j] = 0;
                const int k = fCbin[j];
                const double lv = fDb[k];
                fCn[j] += 1;
                if (eelEq(fCn[j], fHm))
                    fCl0[j] = lv;
                // Music: a ring grows in each quarter of Hold time
                if (eelEq(fCn[j], 1))
                {
                    fCls[j] = lv;
                    fCw[j] = 1000;
                }
                else if (eelMod(fCn[j] - 1, fHq) == 0)
                {
                    fCw[j] = std::min(fCw[j], (lv - fCls[j]) / (fHq * fHop / fSr));
                    fCls[j] = lv;
                }
                if (fCn[j] >= fHn)
                {
                    const double g = (lv - fCl0[j]) / ((fHn - fHm) * fHop / fSr);
                    const bool ok = fMusic && !fLearn ? fCw[j] >= 6 : g >= -1 / ((fHn - fHm) * fHop / fSr);
                    if (ok && lv >= mx - 12)
                    {
                        if (lv > bl)
                        {
                            bl = lv;
                            best = j;
                        }
                    }
                    else
                        fCn[j] = 0;
                }
            }
            else
            {
                fCm[j] += 1;
                if (fCm[j] >= 2)
                    fCon[j] = 0;
            }
        }
        if (best >= 0 && fOn)
        {
            const int k = fCbin[best];
            const double a = fDb[k - 1], b = fDb[k], cc = fDb[k + 1];
            const double den = a - 2 * b + cc;
            const double off = den < 0 ? std::max(-1.0, std::min(1.0, 0.5 * (a - cc) / den)) : 0.0;
            act(c, (k + off) * fDf);
            fCn[best] = 0;
        }
    }

    void lift(int c) noexcept
    {
        for (int s = 12 + 12 * c; s < 24 + 12 * c; ++s)
            if (fNt[s] < 0 && fLive == 1 && fLiftN > 0)
            {
                fNl[s] += fHop;
                if (fNl[s] >= fLiftN)
                {
                    fNr[s] += fHop;
                    if (fNr[s] >= fSr)
                    {
                        fNr[s] -= fSr;
                        fNt[s] = std::min(0.0, fNt[s] + 3);
                    }
                }
            }
    }

    void clearLive(int c) noexcept
    {
        for (int s = 12 + 12 * c; s < 24 + 12 * c; ++s)
        {
            fNt[s] = 0;
            fNl[s] = 0;
            fNr[s] = 0;
        }
    }

    void clearCand() noexcept
    {
        for (int t = 0; t < 2 * kCand; ++t)
        {
            fCon[t] = 0;
            fCn[t] = 0;
            fCm[t] = 0;
        }
    }

    // the fixed notches from the hidden sliders
    void read() noexcept
    {
        for (int s = 0; s < 12; ++s)
        {
            // an empty slot keeps its last frequency, so a notch that goes glides out where it was
            const double f = fS[12] >= 0.5 ? fS[13 + s] : 0;
            const double d = f > 0 ? std::max(-24.0, std::min(0.0, fS[25 + s])) : 0;
            fNt[s] = d < 0 ? d : 0;
            if (fNt[s] < 0)
                fNf[s] = f;
        }
    }

    // the fixed notches into the hidden sliders
    void write(double* s) noexcept
    {
        bool any = false;
        for (int k = 0; k < 12; ++k)
        {
            if (fNt[k] < 0)
                any = true;
            s[13 + k] = fNt[k] < 0 ? std::floor(fNf[k] * 10 + 0.5) / 10 : 0;
            s[25 + k] = fNt[k] < 0 ? std::floor(fNt[k] * 10 + 0.5) / 10 : 0;
        }
        s[12] = any ? 1 : 0;
        std::memcpy(fS, s, sizeof(fS));
        read();
    }

    void publish() noexcept
    {
        if (!fView)
            return;
        for (int c = 0; c < 2; ++c)
        {
            const double* sp = fSpec.data() + c * (kMaxN / 2 + 1);
            for (int k = 0; k < fNb; ++k)
                fView->spec[c][k] = float(sp[k]);
        }
        for (int k = 0; k < kSlots; ++k)
        {
            fView->freq[k] = float(fNf[k]);
            fView->depth[k] = float(fNc[k]);
            fView->target[k] = float(fNt[k]);
        }
        fView->hold.store(fHold > 0 ? 1 : 0, std::memory_order_relaxed);
        fView->frames.store(fFrames, std::memory_order_release);
    }

    View* fView = nullptr;
    double fS[kNumValues] = {};
    double fSr = 48000;
    int fN = 4096, fNb = 2049, fHop = 512;
    double fDf = 11.71875, fNorm = 0, fRc = 0;
    std::vector<double> fRing, fWin, fRe, fIm, fTwR, fTwI, fDb, fCs, fSpec;
    std::vector<int> fHk;
    std::vector<double> fHp;
    int fCon[2 * kCand] = {}, fCb0[2 * kCand] = {}, fCbin[2 * kCand] = {}, fCnew[2 * kCand] = {};
    double fCn[2 * kCand] = {}, fCm[2 * kCand] = {}, fCl0[2 * kCand] = {}, fCls[2 * kCand] = {}, fCw[2 * kCand] = {};
    double fNf[kSlots] = {}, fNt[kSlots] = {}, fNc[kSlots] = {}, fNl[kSlots] = {}, fNr[kSlots] = {};
    double fCf[kSlots * 5] = {}, fZ[kSlots * 4] = {};
    int fWp = 0, fHc = 0, fUc = 0, fFrames = 0;
    double fHold = 0;
    bool fLearn = false, fLprev = false, fOn = false, fMusic = false, fDual = false;
    int fLive = 1, fLivePrev = -1, fLinkPrev = -1;
    double fSens = 12, fMax = -12, fBw = 0.1, fQ = 14.4, fHw = 0.035, fLiftN = 0, fLo = 80, fHi = 12000, fOut = 1;
    double fHoldN = 24, fHoldL = 14, fHn = 24, fHm = 12, fHq = 6;
};

} // namespace nullafs
