/*
 * NULL JSFX - Assisted EQ: the DSP of assisted_eq.jsfx in double, in the EEL2 order
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Learn listens with 29 third-octave band-passes in 50 ms windows (only windows above
 * -60 dBFS RMS count). After 15 s of signal, or when Learn is turned off after 0.5 s, it writes
 * its measurements into its own sliders 9-16 and sets Learn (slider 1) back to Off, as the
 * JSFX does in its code; the plugin then stores them as its parameter values (learned()).
 * The EQ itself is ten RBJ stages (HPF, low shelf, mud, honk, presence, air shelf, LPF, three
 * learned resonances) worked out from the sliders and the rule tables (AssistedTargets.hpp) in
 * update(). Since 4.3 every window is kept and the relative gate, the sixth-octave bank and the
 * shared analysis (AssistedLearn.hpp) follow the JSFX (sliders 17-28).
 * All buffers are members: nothing is allocated.
 */

#pragma once

#include "AssistedLearn.hpp"
#include "AssistedRefFile.hpp"
#include "AssistedTargets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace nullassistedeq {

static constexpr int kNumValues = 39; // slider1..slider39 of assisted_eq.jsfx (slider40, the
// Reference File, is the plugin's "referencefile" state: AssistedRefFile.hpp)
static constexpr int kBands = 29;
static constexpr int kBands6 = 43;
static constexpr int kStages = 10;
static constexpr int kMaxWindows = 320;

class AssistedEqProcessor {
public:
    // s[i] is slider i+1 (the JSFX's doubles)
    double s[kNumValues] = { 0, 0, 0, 100, 0, 0, 0, 0, 0, 0, 0, 300, 0, 0, 0, 20,
                             0, 3, -1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                             0, 0, 0, 0, 0, 0, 0, 0 , 0 };

    void setSampleRate(double sr)
    {
        fSr = sr;
        fFeeding = false;
        for (int k = 0; k < kBands; ++k)
            fF[k] = 1000 * std::pow(10.0, double(k - 16) / 10);
        for (int k = 0; k < kBands6; ++k)
            fF6[k] = 1000 * std::pow(2.0, double(k - 24) / 6);
        fLearn.setup(sr);
        for (int i = 0; i < kStages; ++i)
            for (int j = 0; j < 4; ++j)
                fSt[i][j] = 0;
        fOn = false;
        fPrev = 0;
        fRef = false;
        fRprev = 0;
        update();
    }

    // the JSFX's update(): the EQ from the sliders and the tables
    void update()
    {
        using namespace nullassisted;
        // since 4.3 Extra Target and Source Detail, when set, stand in for Target and Source: fSx
        // picks the table entries, fSrc stays the source it belongs to
        fSx = s[29] >= 1 ? kSources - 1 + int(s[29]) : int(s[1]);
        fSrc = kSourceParent[fSx];
        fTgt = s[28] >= 1 ? kTargets - 1 + int(s[28]) : int(s[2]);
        const bool lr = s[8] >= 0.5;
        const double amt = s[3] / 100;
        fMreg[0] = s[9]; fMreg[1] = s[10]; fMreg[2] = s[12]; fMreg[3] = s[13]; fMreg[4] = s[14];
        // since 4.3 Use Reference: the learned reference's region levels are the target, in place of
        // the source's and the target's own (the target's filters stay)
        fUref = s[31] >= 0.5 && s[32] >= 0.5;
        for (int i = 0; i < 5; ++i)
            fRref[i] = s[33 + i];
        for (int i = 0; i < 5; ++i)
            fG[i] = amt * std::max(kEqMaxCut, std::min(kEqMaxBoost, (fUref ? 0.0 : kEqFlavor[fTgt][i]) + (lr ? corr(i, fMreg[i]) : 0.0)));
        if (lr && fSrc == 0 && s[21] >= kEqSibThr)
        {
            if (fG[3] > 0)
                fG[3] *= kEqSibScale;
            if (fG[4] > 0)
                fG[4] *= kEqSibScale;
        }
        fG[0] += s[4];
        fG[2] += s[5];
        fG[4] += s[6];
        const bool pitched = s[18] >= 30 && s[20] > 0 && (fSrc == 0 || fSrc == 2 || fSrc == 3);
        fHp = lr ? std::max(kEqSourceHpfLo[fSx], std::min(kEqSourceHpfHi[fSx], pitched ? 0.75 * s[20] : 0.7 * s[15])) : 0.0;
        if (fHp <= 20)
            fHp = 0;
        fHp = std::max(fHp, kEqTargetHpf[fTgt]);
        fLp = kEqTargetLpf[fTgt];
        fMf = lr ? s[11] : 300.0;
        set(0, fHp > 0 && amt > 0 ? 4 : 0, fHp, 0.7071, 0);
        set(1, 2, 100, 0.7071, fG[0]);
        set(2, 1, fMf, 1.2, fG[1]);
        set(3, 1, 1000, 1, fG[2]);
        set(4, 1, 3000, 0.8, fG[3]);
        set(5, 3, 10000, 0.7071, fG[4]);
        set(6, fLp > 0 && amt > 0 ? 5 : 0, fLp, 0.7071, 0);
        fRf[0] = s[22]; fRx[0] = s[23]; fRf[1] = s[24]; fRx[1] = s[25]; fRf[2] = s[26]; fRx[2] = s[27];
        for (int i = 0; i < 3; ++i)
        {
            const double g = lr ? res(i, amt) : 0.0;
            fResG[i] = g;
            set(7 + i, g < 0 ? 1 : 0, fRf[i], kEqResQ, g);
        }
        double sw = 0, sh = 0;
        for (int i = 0; i < kBands; ++i)
        {
            if (fF[i] < 0.45 * fSr)
            {
                const int r = i >= 4 && i <= 7 ? 0 : i >= 9 && i <= 13 ? 1 : i >= 15 && i <= 18 ? 2
                            : i >= 19 && i <= 23 ? 3 : i >= 25 ? 4 : -1;
                const double db = -4.5 * (std::log(fF[i] / 1000) / std::log(2.0)) + (lr && r >= 0 ? fMreg[r] : 0.0);
                const double w = std::pow(10.0, db / 10);
                sw += w;
                sh += w * mag2(fF[i]);
            }
        }
        fAuto = sh > 0 ? std::max(-12.0, std::min(12.0, -10 * std::log10(sh / sw))) : 0.0;
        fOut = std::pow(10.0, (s[7] + fAuto) / 20);
    }

    // the JSFX's @block: Learn turned on starts, turned off early finishes or gives up.
    // Returns true when the sliders changed (Learn finished).
    bool block()
    {
        bool changed = false;
        // Learn Reference (since 4.3) does the same with the reference on inputs 3/4; Learn cancels it
        if (s[0] >= 0.5 && fPrev < 0.5)
        {
            if (fRef)
            {
                s[30] = 0;
                changed = true;
            }
            fRef = false;
            fFeeding = false;
            start();
        }
        if (s[30] >= 0.5 && fRprev < 0.5 && !fOn)
        {
            fRef = true;
            start();
            // (4.3) Reference From File: the Reference File plays through the same analysis,
            // kRefStep samples per block (the JSFX reads it at once in @block); unreadable or too
            // short to learn from, it gives up and turns Learn Reference off
            if (s[38] >= 0.5)
            {
                fFeeding = fFile && fFeed.open(*fFile, fSr);
                if (!fFeeding)
                    changed = endFeed() || changed;
            }
        }
        if (fFeeding)
            changed = feed() || changed;
        if ((fRef ? s[30] : s[0]) < 0.5 && fOn)
        {
            fFeeding = false;
            if (fN >= 0.5 * fSr)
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
        fRprev = s[30] >= 0.5 ? 1 : 0;
        return changed;
    }

    // the JSFX's @sample over a block; returns true when Learn finished in it
    // (since 4.3) refL/refR: the reference on inputs 3/4, which Learn Reference listens to (none: silence)
    bool process(const float* inL, const float* inR, float* outL, float* outR, uint32_t frames,
                 const float* refL = nullptr, const float* refR = nullptr)
    {
        bool changed = false;
        for (uint32_t i = 0; i < frames; ++i)
        {
            double l = inL[i], r = inR[i];
            if (fOn && !fFeeding)
            {
                // Learn listens to the track, Learn Reference to inputs 3/4
                const double a = fRef ? (refL ? double(refL[i]) : 0.0) : l;
                const double b = fRef ? (refR ? double(refR[i]) : 0.0) : r;
                if (listen(a, b))
                    changed = true;
            }
            for (int st = 0; st < kStages; ++st)
            {
                const double* p = fCf[st];
                double* q = fSt[st];
                double y = p[0] * l + q[0];
                q[0] = p[1] * l - p[3] * y + q[1];
                q[1] = p[2] * l - p[4] * y;
                l = y;
                y = p[0] * r + q[2];
                q[2] = p[1] * r - p[3] * y + q[3];
                q[3] = p[2] * r - p[4] * y;
                r = y;
            }
            l *= fOut;
            r *= fOut;
            outL[i] = float(l);
            outR[i] = float(r);
        }
        return changed;
    }

    // |H|^2 of the whole EQ at frequency f
    double mag2(double f) const
    {
        const double w = 2 * M_PI * (f / fSr);
        const double c1 = std::cos(w), c2 = std::cos(2 * w);
        double m = 1;
        for (int st = 0; st < kStages; ++st)
        {
            const double* p = fCf[st];
            const double n = p[0] * p[0] + p[1] * p[1] + p[2] * p[2] + 2 * (p[0] * p[1] + p[1] * p[2]) * c1 + 2 * p[0] * p[2] * c2;
            const double d = 1 + p[3] * p[3] + p[4] * p[4] + 2 * (p[3] + p[3] * p[4]) * c1 + 2 * p[4] * c2;
            m *= n / d;
        }
        return m;
    }

    // for the interface
    bool learning() const { return fOn; }
    double progress() const { return fNeed > 0 ? std::min(1.0, fN / fNeed) : 0.0; }
    double heard() const { return fSr > 0 ? fN / fSr : 0.0; }
    double gain(int i) const { return fG[i]; }
    double mudFreq() const { return fMf; }
    double highPass() const { return fHp; }
    // the cut of learned resonance i (0 when none), and its frequency
    double resCut(int i) const { return fResG[i]; }
    double resFreq(int i) const { return fRf[i]; }
    double autoLevel() const { return fAuto; }
    double outGain() const { return fOut; }

    // (4.3) the Reference File that Learn Reference reads with Reference From on File
    // (AssistedRefFile.hpp); the plugin swaps a new file in only while feeding() is false
    void setReferenceFile(const nullassisted::RefFile* f) { fFile = f; }
    bool feeding() const { return fFeeding; }

private:
    // one sample of the JSFX's learn analysis (the track, the reference on inputs 3/4 or, since
    // 4.3, the Reference File); returns true when Learn finished
    bool listen(double a, double b)
    {
        fLearn.sample(a, b);
        const double m = (a + b) * 0.5;
        for (int k = 0; k < fNv; ++k)
        {
            const double y = fC0[k] * m + fZ1[k];
            fZ1[k] = fZ2[k] - fC1[k] * y;
            fZ2[k] = -fC0[k] * m - fC2[k] * y;
            fWa[k] += y * y;
        }
        for (int k = 0; k < fNv6; ++k)
        {
            const double y = fD0[k] * m + fY1[k];
            fY1[k] = fY2[k] - fD1[k] * y;
            fY2[k] = -fD0[k] * m - fD2[k] * y;
            fWa6[k] += y * y;
        }
        fWe += m * m;
        fWn += 1;
        if (fWn >= fWin)
        {
            if (fWe > 0.000001 * fWn && fNw < kMaxWindows)
            {
                fLv[fNw] = 10 * std::log10(fWe / fWn);
                for (int k = 0; k < fNv; ++k)
                    fPw[fNw][k] = fWa[k];
                for (int k = 0; k < fNv6; ++k)
                    fP6[fNw][k] = fWa6[k];
                fNw += 1;
                fN += fWn;
            }
            for (int k = 0; k < kBands; ++k)
                fWa[k] = 0;
            for (int k = 0; k < kBands6; ++k)
                fWa6[k] = 0;
            fWe = 0;
            fWn = 0;
            if (fN >= fNeed)
            {
                finish();
                return true;
            }
        }
        return false;
    }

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
            if (fN >= 0.5 * fSr)
                finish();
            else
            {
                fOn = false;
                fRef = false;
            }
        }
        s[30] = 0;
        return true;
    }

    void band(int i)
    {
        const double w = 2 * M_PI * (fF[i] / fSr);
        const double x = std::log(2.0) / 6 * (w / std::sin(w));
        const double al = std::sin(w) * ((std::exp(x) - std::exp(-x)) / 2);
        fC0[i] = al / (1 + al);
        fC1[i] = -2 * (std::cos(w) / (1 + al));
        fC2[i] = (1 - al) / (1 + al);
    }

    void band6(int i)
    {
        const double w = 2 * M_PI * (fF6[i] / fSr);
        const double x = std::log(2.0) / 12 * (w / std::sin(w));
        const double al = std::sin(w) * ((std::exp(x) - std::exp(-x)) / 2);
        fD0[i] = al / (1 + al);
        fD1[i] = -2 * (std::cos(w) / (1 + al));
        fD2[i] = (1 - al) / (1 + al);
    }

    double res(int j, double amt) const
    {
        using namespace nullassisted;
        const double f = fRf[j], x = fRx[j];
        return f > 0 && f >= kEqResLo[fSx] && f <= kEqResHi[fSx]
            ? -amt * std::max(0.0, std::min(kEqResMax, kEqResK * (x - kEqResDead))) : 0.0;
    }

    void start()
    {
        fNv = 0;
        for (int i = 0; i < kBands; ++i)
        {
            if (fF[i] < 0.45 * fSr)
            {
                band(i);
                fNv = i + 1;
            }
        }
        fNv6 = 0;
        for (int i = 0; i < kBands6; ++i)
        {
            if (fF6[i] < 0.45 * fSr)
            {
                band6(i);
                fNv6 = i + 1;
            }
        }
        for (int i = 0; i < kBands; ++i)
            fZ1[i] = fZ2[i] = fWa[i] = fAcc[i] = 0;
        for (int i = 0; i < kBands6; ++i)
            fY1[i] = fY2[i] = fWa6[i] = 0;
        fWe = 0;
        fWn = 0;
        fN = 0;
        fNw = 0;
        fWin = std::floor(0.05 * fSr);
        fNeed = std::floor(15 * fSr);
        fLearn.start();
        fOn = true;
    }

    double region(int i0, int i1) const
    {
        double sum = 0, n = 0;
        for (int i = i0; i <= i1; ++i)
        {
            if (i < fNv)
            {
                sum += fDev[i];
                n += 1;
            }
        }
        return n > 0 ? sum / n : 0.0;
    }

    static double round1(double v) { return std::floor(v * 10 + 0.5) / 10; }
    static double clamp24(double v) { return std::max(-24.0, std::min(24.0, v)); }

    // up to three resonances from the sixth-octave levels fL6 (dB), strongest first
    void resonances()
    {
        using namespace nullassisted;
        bool used[kBands6] = {};
        for (int j = 0; j < 3; ++j)
        {
            int best = -1;
            double bx = kEqResDb;
            for (int c = 0, k = 2; c < std::max(0, fNv6 - 4); ++c, ++k)
            {
                const double x = fL6[k] - 0.5 * (fL6[k - 2] + fL6[k + 2]);
                const double f = fF6[k];
                bool skip = used[k] || fL6[k] < fL6[k - 1] || fL6[k] < fL6[k + 1];
                if (fLearn.voiced >= 0.5 && fLearn.f0 > 0)
                {
                    for (int h = 1; h <= 4; ++h)
                        if (std::fabs(std::log(f / (h * fLearn.f0)) / std::log(2.0)) < 1.0 / 12)
                            skip = true;
                }
                if (!skip && x >= bx)
                {
                    best = k;
                    bx = x;
                }
            }
            if (best >= 0)
            {
                fRf[j] = std::floor(fF6[best] + 0.5);
                fRx[j] = round1(std::min(24.0, bx));
                for (int k = std::max(0, best - 2), c = 0; c < 5; ++c, ++k)
                    if (k < kBands6)
                        used[k] = true;
            }
            else
            {
                fRf[j] = 0;
                fRx[j] = 0;
            }
        }
        s[22] = fRf[0]; s[23] = fRx[0]; s[24] = fRf[1]; s[25] = fRx[1]; s[26] = fRf[2]; s[27] = fRx[2];
    }

    void finish()
    {
        const double g = fLearn.relGate(fLv, fNw);
        for (int i = 0; i < kBands; ++i)
            fAcc[i] = 0;
        for (int i = 0; i < kBands6; ++i)
            fL6[i] = 0;
        fN = 0;
        for (int w = 0; w < fNw; ++w)
        {
            if (fLv[w] >= g)
            {
                for (int i = 0; i < fNv; ++i)
                    fAcc[i] += fPw[w][i];
                for (int i = 0; i < fNv6; ++i)
                    fL6[i] += fP6[w][i];
                fN += fWin;
            }
        }
        for (int i = 0; i < fNv6; ++i)
            fL6[i] = 10 * std::log10(fL6[i] / std::max(1.0, fN) + 0.000000000000000000000000000001);
        fLearn.finish(int(s[1]));
        double mx = -1000;
        for (int i = 0; i < fNv; ++i)
        {
            fDev[i] = 10 * std::log10(fAcc[i] / fN + 0.000000000000000000000000000001);
            mx = std::max(mx, fDev[i]);
        }
        int lo = 0;
        for (int i = fNv - 1; i >= 0; --i)
            if (fDev[i] > mx - 30)
                lo = i;
        for (int i = 0; i < fNv; ++i)
            fDev[i] += 4.5 * (std::log(fF[i] / 1000) / std::log(2.0));
        double sum = 0, n = 0;
        for (int i = 13; i < 23; ++i)
        {
            if (i < fNv)
            {
                sum += fDev[i];
                n += 1;
            }
        }
        sum = n > 0 ? sum / n : 0.0;
        for (int i = 0; i < fNv; ++i)
            fDev[i] -= sum;
        if (fRef)
        {
            // Learn Reference (since 4.3): only the region levels, kept as the reference
            s[33] = round1(clamp24(region(4, 7)));
            int rk = 9;
            for (int i = 10; i < 14; ++i)
                if (i < fNv && fDev[i] > fDev[rk])
                    rk = i;
            s[34] = round1(clamp24(region(std::max(9, rk - 1), std::min(13, rk + 1))));
            s[35] = round1(clamp24(region(15, 18)));
            s[36] = round1(clamp24(region(19, 23)));
            s[37] = round1(clamp24(region(25, 28)));
            s[32] = 1;
            s[31] = 1;
            s[30] = 0;
            fOn = false;
            fRef = false;
            update();
            return;
        }
        s[9] = round1(clamp24(region(4, 7)));
        int pk = 9;
        for (int i = 10; i < 14; ++i)
            if (i < fNv && fDev[i] > fDev[pk])
                pk = i;
        s[10] = round1(clamp24(region(std::max(9, pk - 1), std::min(13, pk + 1))));
        s[11] = std::max(200.0, std::min(500.0, std::floor(fF[pk] + 0.5)));
        s[12] = round1(clamp24(region(15, 18)));
        s[13] = round1(clamp24(region(19, 23)));
        s[14] = round1(clamp24(region(25, 28)));
        s[15] = std::max(20.0, std::min(500.0, std::floor(fF[lo] + 0.5)));
        s[17] = fLearn.src;
        s[18] = std::floor(100 * fLearn.voiced + 0.5);
        s[19] = std::max(0.0, std::min(1000.0, std::floor(fLearn.f0 + 0.5)));
        s[20] = std::max(0.0, std::min(1000.0, std::floor(fLearn.f0lo + 0.5)));
        s[21] = round1(std::max(0.0, std::min(30.0, fLearn.sib)));
        resonances();
        if (s[16] >= 0.5)
        {
            // Auto Source; a Source Detail of another source goes back to General
            s[1] = fLearn.src;
            if (s[29] >= 1 && nullassisted::kSourceParent[nullassisted::kSources - 1 + int(s[29])] != fLearn.src)
                s[29] = 0;
        }
        s[8] = 1;
        s[0] = 0;
        fOn = false;
        fPrev = 0;
        update();
    }

    double corr(int r, double d) const
    {
        using namespace nullassisted;
        const double x = d - (fUref ? fRref[r] : kEqSourceRef[fSx][r]);
        const double sg = x > 0 ? 1.0 : x < 0 ? -1.0 : 0.0;
        double c = std::fabs(x) > kEqDeadband ? -kEqCorrection * (x - sg * kEqDeadband) : 0.0;
        c = std::max(kEqMaxCut, std::min(kEqMaxBoost, c));
        if (r == 1)
            c = std::min(0.0, c);
        return c;
    }

    // RBJ coefficients of stage st: type 0 off, 1 peak, 2 low shelf, 3 high shelf, 4 HPF, 5 LPF
    void set(int st, int type, double f, double q, double g)
    {
        double* p = fCf[st];
        if (type == 0)
        {
            p[0] = 1; p[1] = 0; p[2] = 0; p[3] = 0; p[4] = 0;
            return;
        }
        const double a = std::pow(10.0, g / 40);
        const double w = 2 * M_PI * (std::min(f, 0.45 * fSr) / fSr);
        const double cs = std::cos(w);
        const double al = std::sin(w) / (2 * q);
        const double sa = 2 * std::sqrt(a) * al;
        double b0, b1, b2, a0, a1, a2;
        if (type == 1)
        {
            b0 = 1 + al * a; b1 = -2 * cs; b2 = 1 - al * a;
            a0 = 1 + al / a; a1 = -2 * cs; a2 = 1 - al / a;
        }
        else if (type == 2)
        {
            b0 = a * ((a + 1) - (a - 1) * cs + sa);
            b1 = 2 * a * ((a - 1) - (a + 1) * cs);
            b2 = a * ((a + 1) - (a - 1) * cs - sa);
            a0 = (a + 1) + (a - 1) * cs + sa;
            a1 = -2 * ((a - 1) + (a + 1) * cs);
            a2 = (a + 1) + ((a - 1) * cs - sa);
        }
        else if (type == 3)
        {
            b0 = a * ((a + 1) + (a - 1) * cs + sa);
            b1 = -2 * a * ((a - 1) + (a + 1) * cs);
            b2 = a * ((a + 1) + ((a - 1) * cs - sa));
            a0 = (a + 1) - (a - 1) * cs + sa;
            a1 = 2 * ((a - 1) - (a + 1) * cs);
            a2 = (a + 1) - (a - 1) * cs - sa;
        }
        else if (type == 4)
        {
            b0 = (1 + cs) / 2; b1 = -(1 + cs); b2 = (1 + cs) / 2;
            a0 = 1 + al; a1 = -2 * cs; a2 = 1 - al;
        }
        else
        {
            b0 = (1 - cs) / 2; b1 = 1 - cs; b2 = (1 - cs) / 2;
            a0 = 1 + al; a1 = -2 * cs; a2 = 1 - al;
        }
        p[0] = b0 / a0; p[1] = b1 / a0; p[2] = b2 / a0; p[3] = a1 / a0; p[4] = a2 / a0;
    }

    double fSr = 48000;
    double fF[kBands] = {}, fC0[kBands] = {}, fC1[kBands] = {}, fC2[kBands] = {};
    double fZ1[kBands] = {}, fZ2[kBands] = {}, fWa[kBands] = {}, fAcc[kBands] = {}, fDev[kBands] = {};
    int fNv = 0;
    double fWe = 0, fWn = 0, fN = 0, fWin = 2400, fNeed = 720000;
    bool fOn = false;
    double fPrev = 0, fRprev = 0;
    bool fRef = false, fUref = false;
    const nullassisted::RefFile* fFile = nullptr; // (4.3) the Reference File
    nullassisted::RefFeed fFeed;
    bool fFeeding = false;
    double fRref[5] = {};
    double fF6[kBands6] = {}, fD0[kBands6] = {}, fD1[kBands6] = {}, fD2[kBands6] = {};
    double fY1[kBands6] = {}, fY2[kBands6] = {}, fWa6[kBands6] = {}, fL6[kBands6] = {};
    int fNv6 = 0, fNw = 0;
    double fLv[kMaxWindows] = {}, fPw[kMaxWindows][kBands] = {}, fP6[kMaxWindows][kBands6] = {};
    double fRf[3] = {}, fRx[3] = {}, fResG[3] = {};
    nullassisted::AssistedLearn fLearn;
    double fCf[kStages][5] = {}, fSt[kStages][4] = {};
    double fG[5] = {}, fMreg[5] = {};
    double fHp = 0, fLp = 0, fMf = 300, fAuto = 0, fOut = 1;
    int fSrc = 0, fSx = 0, fTgt = 0;
};

} // namespace nullassistedeq
