/*
 * NULL JSFX - Assisted De-Esser: the DSP of assisted_deesser.jsfx in double, in the EEL2 order
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Learn runs the shared analysis (AssistedLearn.hpp) and, beside it, the level of each kept
 * window in seven third-octave bands from 3.15 to 12.5 kHz. After 15 s of signal, or when Learn
 * is turned off after 0.5 s, it finds the band where the sibilant windows are loudest, and writes that frequency, the level of the loud sibilants and of the voiced
 * windows there into its own sliders 10-12 (and the source, voicing and pitch into 14-17, Source
 * when Auto Source is On), then sets Learn back to Off, as the JSFX does in its code. The
 * de-esser (a band-pass detector on the mono sum, a power envelope, and a bell cut made by taking
 * part of each channel's band-pass away) is worked out from the sliders and the rule tables
 * (AssistedTargets.hpp) in update(). All buffers are members: nothing is allocated.
 */

#pragma once

#include "AssistedLearn.hpp"
#include "AssistedTargets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace nullassisteddeesser {

static constexpr int kNumValues = 19; // slider1..slider19 of assisted_deesser.jsfx
static constexpr int kBands = 7;

class AssistedDeesserProcessor {
public:
    // s[i] is slider i+1 (the JSFX's doubles)
    double s[kNumValues] = { 0, 0, 0, 100, 0, 0, 0, 0, 0, 0, -30, -42, 0, 0, -1, 0, 0, 0, 0 };

    // the JSFX's @init
    void setSampleRate(double sr)
    {
        fSr = sr;
        fOn = false;
        fPrev = 0;
        fP = 0;
        fGr = 0;
        fCz1l = fCz2l = fCz1r = fCz2r = fDz1 = fDz2 = 0;
        for (int i = 0; i < kBands; ++i)
            bandpass(nullassisted::kDsBands[i], 4.318473046963146, fFc[i]);
        fLearn.setup(sr);
        update();
    }

    // the JSFX's update(): the de-esser from the sliders and the tables
    void update()
    {
        using namespace nullassisted;
        fSrc = s[18] >= 1 ? kSources - 1 + int(s[18]) : std::max(0, std::min(kSources - 1, int(s[1])));
        fTgt = s[17] >= 1 ? kTargets - 1 + int(s[17]) : std::max(0, std::min(kTargets - 1, int(s[2])));
        const double amt = s[3] / 100;
        fF = std::max(kDsFreqMin, std::min(kDsFreqMax, (s[9] > 0 ? s[9] : kDsFreq[fSrc]) * std::pow(2.0, s[4] / 12)));
        const double ex = std::max(0.0, s[10] - s[11]);
        fThr = s[11] + (kDsShare[fTgt] * ex - s[5]);
        fRange = kDsRange[fTgt] * amt;
        fSlope = 1 - 1 / kDsRatio[fSrc];
        fActive = fRange > 0.05;
        bandpass(fF, kDsQ[fSrc], fC);
        fAtc = 1 - std::exp(-1 / (kDsAttackMs * (fSr / 1000)));
        fRtc = 1 - std::exp(-1 / (kDsReleaseMs * (fSr / 1000)));
        fOut = std::pow(10.0, s[7] / 20);
    }

    // the JSFX's @block: Learn turned on starts, turned off early finishes or gives up.
    // Returns true when the sliders changed (Learn finished).
    bool block()
    {
        bool changed = false;
        if (s[0] >= 0.5 && fPrev < 0.5)
            start();
        if (s[0] < 0.5 && fOn)
        {
            if (fLearn.windows() >= 10)
            {
                finish();
                changed = true;
            }
            else
                fOn = false;
        }
        fPrev = s[0] >= 0.5 ? 1 : 0;
        return changed;
    }

    // the JSFX's @sample over a block; returns true when Learn finished in it (no reference input)
    bool process(const float* inL, const float* inR, float* outL, float* outR, uint32_t frames,
                 const float* = nullptr, const float* = nullptr)
    {
        bool changed = false;
        for (uint32_t i = 0; i < frames; ++i)
        {
            const double l = inL[i], r = inR[i];
            if (fOn && listen(l, r))
                changed = true;
            if (fActive)
            {
                const double m = (l + r) * 0.5;
                const double y = fC.b0 * m + fDz1;
                fDz1 = -fC.a1 * y + fDz2;
                fDz2 = -fC.b0 * m - fC.a2 * y;
                const double x = y * y;
                fP += (x - fP) * (x > fP ? fAtc : fRtc);
                const double lvl = 10 * std::log10(std::max(fP, 0.0000000001));
                fGr = std::min(fRange, std::max(0.0, (lvl - fThr) * fSlope));
            }
            else
                fGr = 0;
            const double g = 1 - std::pow(10.0, -fGr / 20);
            const double yl = fC.b0 * l + fCz1l;
            fCz1l = -fC.a1 * yl + fCz2l;
            fCz2l = -fC.b0 * l - fC.a2 * yl;
            const double yr = fC.b0 * r + fCz1r;
            fCz1r = -fC.a1 * yr + fCz2r;
            fCz2r = -fC.b0 * r - fC.a2 * yr;
            if (s[6] >= 0.5)
            {
                outL[i] = float(yl * g * fOut);
                outR[i] = float(yr * g * fOut);
            }
            else
            {
                outL[i] = float((l - yl * g) * fOut);
                outR[i] = float((r - yr * g) * fOut);
            }
        }
        return changed;
    }

    // for the interface
    bool learning() const { return fOn; }
    double progress() const { return std::min(1.0, fLearn.windows() / 300.0); }
    double heard() const { return fLearn.windows() * 0.05; }
    double reduction() const { return fGr; }
    bool active() const { return fActive; }
    double frequency() const { return fF; }
    double threshold() const { return fThr; }
    double range() const { return fRange; }
    double ratio() const { return 1 / (1 - fSlope); }
    // the bell's gain (dB) at f for a cut of gr dB (the GFX's curve)
    double curve(double f, double gr) const
    {
        const double w = 2 * M_PI * (f / fSr);
        // |H| of the band-pass at w, then of x - bp * (1 - g)
        const double cw = std::cos(w), c2 = std::cos(2 * w), sw = std::sin(w), s2 = std::sin(2 * w);
        const double nr = fC.b0 * (1 - c2), ni = fC.b0 * s2;
        const double dr = 1 + fC.a1 * cw + fC.a2 * c2, di = -(fC.a1 * sw + fC.a2 * s2);
        const double den = dr * dr + di * di;
        const double hr = (nr * dr + ni * di) / den, hi = (ni * dr - nr * di) / den;
        const double k = 1 - std::pow(10.0, -gr / 20);
        const double yr = 1 - hr * k, yi = -hi * k;
        return 10 * std::log10(std::max(yr * yr + yi * yi, 1e-12));
    }

private:
    struct Bp { double b0 = 0, a1 = 0, a2 = 0; };

    // a band-pass (RBJ, 0 dB at its centre) at f Hz and Q q (b1 = 0, b2 = -b0)
    void bandpass(double f, double q, Bp& o) const
    {
        const double w = 2 * M_PI * (std::min(f, 0.45 * fSr) / fSr);
        const double al = std::sin(w) / (2 * q);
        o.b0 = al / (1 + al);
        o.a1 = -2 * (std::cos(w) / (1 + al));
        o.a2 = (1 - al) / (1 + al);
    }

    void start()
    {
        std::fill(&fFz[0][0], &fFz[0][0] + 2 * kBands, 0.0);
        std::fill(fFw, fFw + kBands, 0.0);
        fWn = 0;
        fLearn.start();
        fOn = true;
    }

    static double round1(double v) { return std::floor(v * 10 + 0.5) / 10; }

    double pct(double p, double total) const
    {
        double c = 0;
        int r = -1;
        for (int i = 0; i < 800; ++i)
        {
            c += fHist[i];
            if (r < 0 && c >= p * total)
                r = i;
        }
        return -80 + (std::max(0, r) + 0.5) / 10;
    }

    void histAdd(double db) { fHist[std::max(0, std::min(799, int(std::floor((db + 80) * 10))))] += 1; }

    // one sample of the JSFX's learn analysis; returns true when Learn finished
    bool listen(double l, double r)
    {
        const double m = (l + r) * 0.5;
        for (int i = 0; i < kBands; ++i)
        {
            const double y = fFc[i].b0 * m + fFz[i][0];
            fFz[i][0] = -fFc[i].a1 * y + fFz[i][1];
            fFz[i][1] = -fFc[i].b0 * m - fFc[i].a2 * y;
            fFw[i] += y * y;
        }
        const int k = fLearn.windows();
        fLearn.sample(l, r);
        fWn += 1;
        if (fWn >= fLearn.windowLength())
        {
            // the shared analysis closed a window; when it kept it, the bands go beside it
            if (fLearn.windows() > k)
                for (int i = 0; i < kBands; ++i)
                    fBd[i][k] = 10 * std::log10(std::max(fFw[i] / fWn, 0.0000000001));
            std::fill(fFw, fFw + kBands, 0.0);
            fWn = 0;
            if (fLearn.windows() >= 300)
            {
                finish();
                return true;
            }
        }
        return false;
    }

    void finish()
    {
        using namespace nullassisted;
        fLearn.finish(int(s[1]));
        const int nw = fLearn.windows();
        const double* lv = fLearn.levels();
        const double* hi = fLearn.highs();
        const double* f0 = fLearn.pitches();
        const double g = fLearn.relGate(lv, nw);
        // the sibilant windows (1), the voiced ones (2), the rest of the kept ones (3)
        double ns = 0, nv = 0;
        for (int i = 0; i < nw; ++i)
        {
            fWs[i] = lv[i] < g ? 0 : f0[i] > 0 ? 2 : hi[i] >= kLearnConsHigh ? 1 : 3;
            if (fWs[i] == 1)
                ns += 1;
            if (fWs[i] == 2)
                nv += 1;
        }
        if (ns < 3)
        {
            // the brightest tenth of the kept windows instead
            std::fill(fHist, fHist + 800, 0.0);
            double k = 0;
            for (int i = 0; i < nw; ++i)
                if (fWs[i] > 0)
                {
                    histAdd(10 * std::log10(std::max(hi[i], 0.00000001)));
                    k += 1;
                }
            const double th = pct(0.9, k);
            ns = nv = 0;
            for (int i = 0; i < nw; ++i)
                if (fWs[i] > 0)
                {
                    fWs[i] = 10 * std::log10(std::max(hi[i], 0.00000001)) >= th ? 1 : f0[i] > 0 ? 2 : 3;
                    if (fWs[i] == 1)
                        ns += 1;
                    if (fWs[i] == 2)
                        nv += 1;
                }
        }
        // too few voiced windows: the rest of the kept ones count as voiced
        if (nv < 3)
        {
            nv = 0;
            for (int i = 0; i < nw; ++i)
                if (fWs[i] >= 2)
                {
                    fWs[i] = 2;
                    nv += 1;
                }
        }
        if (ns > 0)
        {
            // the mean band levels of the sibilants, and the band where they are loudest
            double sc[kBands];
            for (int b = 0; b < kBands; ++b)
            {
                double a = 0;
                for (int i = 0; i < nw; ++i)
                    if (fWs[i] == 1)
                        a += fBd[b][i];
                sc[b] = a / ns;
            }
            int best = 0;
            for (int b = 1; b < kBands; ++b)
                if (sc[b] > sc[best])
                    best = b;
            double off = 0;
            if (best > 0 && best < kBands - 1)
            {
                const double a = sc[best - 1], bv = sc[best], c = sc[best + 1];
                const double den = a - 2 * bv + c;
                off = den < 0 ? std::max(-0.5, std::min(0.5, 0.5 * ((a - c) / den))) : 0.0;
            }
            s[9] = std::max(0.0, std::min(16000.0, std::floor(kDsBands[best] * std::pow(2.0, off / 3) + 0.5)));
            // the loud sibilants and the voiced windows in that band
            std::fill(fHist, fHist + 800, 0.0);
            for (int i = 0; i < nw; ++i)
                if (fWs[i] == 1)
                    histAdd(fBd[best][i]);
            s[10] = round1(std::max(-80.0, std::min(0.0, pct(0.9, ns))));
            if (nv > 0)
            {
                std::fill(fHist, fHist + 800, 0.0);
                for (int i = 0; i < nw; ++i)
                    if (fWs[i] == 2)
                        histAdd(fBd[best][i]);
                s[11] = round1(std::max(-80.0, std::min(0.0, pct(0.5, nv))));
            }
            else
                s[11] = round1(std::max(-80.0, s[10] - 12));
        }
        s[13] = fLearn.src;
        s[14] = std::floor(100 * fLearn.voiced + 0.5);
        s[15] = std::max(0.0, std::min(1000.0, std::floor(fLearn.f0 + 0.5)));
        s[16] = std::max(0.0, std::min(1000.0, std::floor(fLearn.f0lo + 0.5)));
        // Auto Source; a Source Detail of another source goes back to General
        if (s[12] >= 0.5)
        {
            s[1] = fLearn.src;
            if (s[18] >= 1 && kSourceParent[kSources - 1 + int(s[18])] != fLearn.src)
                s[18] = 0;
        }
        s[8] = 1;
        s[0] = 0;
        fOn = false;
        fPrev = 0;
        update();
    }

    nullassisted::AssistedLearn fLearn;
    double fSr = 48000;
    bool fOn = false, fActive = false;
    double fPrev = 0;
    int fSrc = 0, fTgt = 0;
    double fF = 6500, fThr = -36, fRange = 6, fSlope = 0.75, fAtc = 0, fRtc = 0, fOut = 1;
    Bp fC, fFc[kBands];
    double fP = 0, fGr = 0;
    double fCz1l = 0, fCz2l = 0, fCz1r = 0, fCz2r = 0, fDz1 = 0, fDz2 = 0;
    double fFz[kBands][2] = {}, fFw[kBands] = {}, fWn = 0;
    double fBd[kBands][nullassisted::AssistedLearn::kMaxWindows] = {};
    int fWs[nullassisted::AssistedLearn::kMaxWindows] = {};
    double fHist[800] = {};
};

} // namespace nullassisteddeesser
