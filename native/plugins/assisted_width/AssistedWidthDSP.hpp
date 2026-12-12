/*
 * NULL JSFX - Assisted Width: the DSP of assisted_width.jsfx in double, in the EEL2 order
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * The side (L-R)/2 is split in three bands by two Butterworth low-passes (each band the rest of
 * the one before), each band gets its gain, and the mid (L+R)/2 passes as it is. Learn runs the
 * shared analysis (AssistedLearn.hpp) and, beside it, the mid and side power of each band and the
 * L/R correlation of every window; after 15 s of signal, or when Learn is turned off after
 * 0.5 s, it writes the side-to-mid ratios and the correlation into its own sliders 10-13 (and
 * the source, voicing and pitch into 15-18, Source when Auto Source is On), then sets Learn back
 * to Off, as the JSFX does in its code. Learn Reference writes the reference's mid and high
 * ratios into 24-25 and turns Use Reference on. All buffers are members: nothing is allocated.
 */

#pragma once

#include "AssistedLearn.hpp"
#include "AssistedRefFile.hpp"
#include "AssistedTargets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace nullassistedwidth {

static constexpr int kNumValues = 26; // slider1..slider26 of assisted_width.jsfx (slider27, the
// Reference File, is the plugin's "referencefile" state: AssistedRefFile.hpp)

class AssistedWidthProcessor {
public:
    // s[i] is slider i+1 (the JSFX's doubles)
    double s[kNumValues] = { 0, 4, 0, 100, 0, 0, 0, 0, 0, -20, -12, -9, 0.7, 0, 4, -1, 0, 0, 0, 0, 0, 0, 0, -9, -6 , 0 };

    // the JSFX's @init
    void setSampleRate(double sr)
    {
        fSr = sr;
        fFeeding = false;
        fOn = fRef = false;
        fPrev = fRprev = 0;
        fL1 = fL2 = fH1 = fH2 = 0;
        fLearn.setup(sr);
        update();
    }

    // the JSFX's update()
    void update()
    {
        using namespace nullassisted;
        fSrc = s[19] >= 1 ? kSources - 1 + int(s[19]) : std::max(0, std::min(kSources - 1, int(s[1])));
        fTgt = s[18] >= 1 ? kTargets - 1 + int(s[18]) : std::max(0, std::min(kTargets - 1, int(s[2])));
        const double amt = s[3] / 100;
        fMf = std::max(20.0, std::min(1000.0, kWdMono[fSrc] * std::pow(2.0, s[5])));
        lowpass(fMf, fLo);
        lowpass(kWdHighSplit, fHi);
        fGlo = std::max(0.0, 1 - amt);
        fUref = s[21] >= 0.5 && s[22] >= 0.5;
        const double tm = fUref ? s[23] : kWdMid[fTgt];
        const double th = fUref ? s[24] : kWdHigh[fTgt];
        fGmd = s[8] >= 0.5 ? band(tm, s[10], amt) + s[4] : s[4];
        fGhd = s[8] >= 0.5 ? band(th, s[11], amt) + s[4] : s[4];
        fGm = std::pow(10.0, fGmd / 20);
        fGh = std::pow(10.0, fGhd / 20);
        fOut = std::pow(10.0, s[7] / 20);
    }

    // the JSFX's @block. Returns true when the sliders changed (Learn or Learn Reference finished).
    bool block()
    {
        bool changed = false;
        if (s[0] >= 0.5 && fPrev < 0.5)
        {
            if (fRef)
            {
                s[20] = 0;
                changed = true;
            }
            fRef = false;
            fFeeding = false;
            start();
        }
        if (s[20] >= 0.5 && fRprev < 0.5 && !fOn)
        {
            fRef = true;
            start();
            // (4.3) Reference From File: the Reference File plays through the same analysis,
            // kRefStep samples per block (the JSFX reads it at once in @block); unreadable or too
            // short to learn from, it gives up and turns Learn Reference off
            if (s[25] >= 0.5)
            {
                fFeeding = fFile && fFeed.open(*fFile, fSr);
                if (!fFeeding)
                    changed = endFeed() || changed;
            }
        }
        if (fFeeding)
            changed = feed() || changed;
        if ((fRef ? s[20] : s[0]) < 0.5 && fOn)
        {
            fFeeding = false;
            if (fLearn.windows() >= 10)
            {
                finish();
                changed = true;
            }
            else
            {
                fOn = false;
                fRef = false;
            }
        }
        fPrev = s[0] >= 0.5 ? 1 : 0;
        fRprev = s[20] >= 0.5 ? 1 : 0;
        return changed;
    }

    // the JSFX's @sample over a block; refL/refR: pins 3/4 (the reference), or null
    bool process(const float* inL, const float* inR, float* outL, float* outR, uint32_t frames,
                 const float* refL = nullptr, const float* refR = nullptr)
    {
        bool changed = false;
        for (uint32_t i = 0; i < frames; ++i)
        {
            const double l = inL[i], r = inR[i];
            if (fOn && !fFeeding)
            {
                const double a = fRef ? (refL ? double(refL[i]) : 0.0) : l;
                const double b = fRef ? (refR ? double(refR[i]) : 0.0) : r;
                if (listen(a, b))
                    changed = true;
            }
            const double m = (l + r) * 0.5;
            const double sd = (l - r) * 0.5;
            const double lo = fLo.b0 * sd + fL1;
            fL1 = fLo.b1 * sd - fLo.a1 * lo + fL2;
            fL2 = fLo.b0 * sd - fLo.a2 * lo;
            const double x = sd - lo;
            const double md = fHi.b0 * x + fH1;
            fH1 = fHi.b1 * x - fHi.a1 * md + fH2;
            fH2 = fHi.b0 * x - fHi.a2 * md;
            const double hi = x - md;
            const double so = (fGlo * lo + fGm * md) + fGh * hi;
            if (s[6] >= 0.5)
            {
                outL[i] = float(so * fOut);
                outR[i] = float(-so * fOut);
            }
            else
            {
                outL[i] = float((m + so) * fOut);
                outR[i] = float((m - so) * fOut);
            }
        }
        return changed;
    }

    // for the interface
    bool learning() const { return fOn; }
    bool learningReference() const { return fOn && fRef; }
    double progress() const { return std::min(1.0, fLearn.windows() / 300.0); }
    double heard() const { return fLearn.windows() * 0.05; }
    double monoFreq() const { return fMf; }
    double lowGain() const { return fGlo; }
    double midDb() const { return fGmd; }
    double highDb() const { return fGhd; }
    bool usesReference() const { return fUref; }

    // (4.3) the Reference File that Learn Reference reads with Reference From on File
    // (AssistedRefFile.hpp); the plugin swaps a new file in only while feeding() is false
    void setReferenceFile(const nullassisted::RefFile* f) { fFile = f; }
    bool feeding() const { return fFeeding; }

private:
    // the next kRefStep samples of the Reference File; true when Learn Reference ended
    bool feed()
    {
        for (int k = 0; k < nullassisted::kRefStep; ++k)
        {
            double l, r;
            if (!fOn || !fFeed.next(l, r))
                return endFeed();
            listen(l, r);
        }
        return false;
    }

    // the file is over (or could not be read): finish with what was heard or give up, as when
    // Learn Reference is turned off early; Learn Reference goes back to Off
    bool endFeed()
    {
        fFeeding = false;
        if (fOn)
        {
            if (fLearn.windows() >= 10)
                finish();
            else
            {
                fOn = false;
                fRef = false;
            }
        }
        s[20] = 0;
        return true;
    }

    struct Lp { double b0 = 0, b1 = 0, a1 = 0, a2 = 0; };

    // a Butterworth low-pass (RBJ, Q 0.7071) at f Hz (b2 = b0)
    void lowpass(double f, Lp& o) const
    {
        const double w = 2 * M_PI * (std::min(f, 0.45 * fSr) / fSr);
        const double al = std::sin(w) / (2 * 0.7071067811865476), cs = std::cos(w);
        o.b0 = (1 - cs) / 2 / (1 + al);
        o.b1 = (1 - cs) / (1 + al);
        o.a1 = -2 * (cs / (1 + al));
        o.a2 = (1 - al) / (1 + al);
    }

    // the side gain (dB) of a band: toward the target t from the learned l, by Amount
    double band(double t, double l, double amt) const
    {
        using namespace nullassisted;
        double g = std::max(-kWdMaxCut, std::min(kWdMaxBoost[fSrc], (t - l) * amt));
        if (l < kWdMonoSm || s[12] < kWdMinCorr)
            g = std::min(g, 0.0);
        return g;
    }

    void start()
    {
        fWn = 0;
        fQml = fQmm = fQmh = fQsl = fQsm = fQsh = fQlr = fQll = fQrr = 0;
        fAm1 = fAm2 = fAm3 = fAm4 = fAs1 = fAs2 = fAs3 = fAs4 = 0;
        fLearn.start();
        fOn = true;
    }

    static double round1(double v) { return std::floor(v * 10 + 0.5) / 10; }
    static double sm(double s, double m)
    {
        return std::max(-60.0, std::min(12.0, round1(10 * std::log10(std::max(s, 1e-20) / std::max(m, 1e-20)))));
    }

    // one sample of the JSFX's learn analysis; returns true when Learn finished
    bool listen(double a, double b)
    {
        const double m = (a + b) * 0.5;
        const double sd = (a - b) * 0.5;
        double y = fLo.b0 * m + fAm1;
        fAm1 = fLo.b1 * m - fLo.a1 * y + fAm2;
        fAm2 = fLo.b0 * m - fLo.a2 * y;
        double x = m - y;
        fQml += y * y;
        y = fHi.b0 * x + fAm3;
        fAm3 = fHi.b1 * x - fHi.a1 * y + fAm4;
        fAm4 = fHi.b0 * x - fHi.a2 * y;
        fQmm += y * y;
        y = x - y;
        fQmh += y * y;
        y = fLo.b0 * sd + fAs1;
        fAs1 = fLo.b1 * sd - fLo.a1 * y + fAs2;
        fAs2 = fLo.b0 * sd - fLo.a2 * y;
        x = sd - y;
        fQsl += y * y;
        y = fHi.b0 * x + fAs3;
        fAs3 = fHi.b1 * x - fHi.a1 * y + fAs4;
        fAs4 = fHi.b0 * x - fHi.a2 * y;
        fQsm += y * y;
        y = x - y;
        fQsh += y * y;
        fQlr += a * b;
        fQll += a * a;
        fQrr += b * b;
        const int k = fLearn.windows();
        fLearn.sample(a, b);
        fWn += 1;
        if (fWn >= fLearn.windowLength())
        {
            // the shared analysis closed a window; when it kept it, the bands go beside it
            if (fLearn.windows() > k)
            {
                fPml[k] = fQml; fPmm[k] = fQmm; fPmh[k] = fQmh;
                fPsl[k] = fQsl; fPsm[k] = fQsm; fPsh[k] = fQsh;
                fClr[k] = fQlr; fCll[k] = fQll; fCrr[k] = fQrr;
            }
            fQml = fQmm = fQmh = fQsl = fQsm = fQsh = fQlr = fQll = fQrr = 0;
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
        const int nw = fLearn.windows();
        const double* lv = fLearn.levels();
        const double g = fLearn.relGate(lv, nw);
        double ml = 0, mm = 0, mh = 0, sl = 0, smd = 0, sh = 0, lr = 0, ll = 0, rr = 0;
        for (int i = 0; i < nw; ++i)
            if (lv[i] >= g)
            {
                ml += fPml[i]; mm += fPmm[i]; mh += fPmh[i];
                sl += fPsl[i]; smd += fPsm[i]; sh += fPsh[i];
                lr += fClr[i]; ll += fCll[i]; rr += fCrr[i];
            }
        if (fRef)
        {
            s[23] = sm(smd, mm);
            s[24] = sm(sh, mh);
            s[22] = 1;
            s[21] = 1;
            s[20] = 0;
        }
        else
        {
            s[9] = sm(sl, ml);
            s[10] = sm(smd, mm);
            s[11] = sm(sh, mh);
            s[12] = ll > 0 && rr > 0 ? std::max(-1.0, std::min(1.0, std::floor(lr / std::sqrt(ll * rr) * 100 + 0.5) / 100)) : 1.0;
            fLearn.finish(int(s[1]));
            s[14] = fLearn.src;
            s[15] = std::floor(100 * fLearn.voiced + 0.5);
            s[16] = std::max(0.0, std::min(1000.0, std::floor(fLearn.f0 + 0.5)));
            s[17] = std::max(0.0, std::min(1000.0, std::floor(fLearn.f0lo + 0.5)));
            // Auto Source; a Source Detail of another source goes back to General
            if (s[13] >= 0.5)
            {
                s[1] = fLearn.src;
                if (s[19] >= 1 && kSourceParent[kSources - 1 + int(s[19])] != fLearn.src)
                    s[19] = 0;
            }
            s[8] = 1;
            s[0] = 0;
        }
        fOn = false;
        fRef = false;
        fPrev = 0;
        fRprev = 0;
        update();
    }

    static constexpr int kMax = nullassisted::AssistedLearn::kMaxWindows;
    nullassisted::AssistedLearn fLearn;
    double fSr = 48000;
    bool fOn = false, fRef = false, fUref = false;
    const nullassisted::RefFile* fFile = nullptr; // (4.3) the Reference File
    nullassisted::RefFeed fFeed;
    bool fFeeding = false;
    double fPrev = 0, fRprev = 0;
    int fSrc = 4, fTgt = 0;
    Lp fLo, fHi;
    double fMf = 120, fGlo = 0, fGmd = 0, fGhd = 0, fGm = 1, fGh = 1, fOut = 1;
    double fL1 = 0, fL2 = 0, fH1 = 0, fH2 = 0;
    double fWn = 0, fQml = 0, fQmm = 0, fQmh = 0, fQsl = 0, fQsm = 0, fQsh = 0, fQlr = 0, fQll = 0, fQrr = 0;
    double fAm1 = 0, fAm2 = 0, fAm3 = 0, fAm4 = 0, fAs1 = 0, fAs2 = 0, fAs3 = 0, fAs4 = 0;
    double fPml[kMax] = {}, fPmm[kMax] = {}, fPmh[kMax] = {}, fPsl[kMax] = {}, fPsm[kMax] = {}, fPsh[kMax] = {};
    double fClr[kMax] = {}, fCll[kMax] = {}, fCrr[kMax] = {};
};

} // namespace nullassistedwidth
