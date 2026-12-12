/*
 * NULL JSFX - Assisted Gate: the DSP of assisted_gate.jsfx in double, in the EEL2 order
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Learn runs the shared analysis (AssistedLearn.hpp) and, beside it, the peak level of every
 * 50 ms window, silent ones too. After 15 s (300 windows with at least 0.5 s of signal; with less
 * it starts over), or when Learn is turned off after 0.5 s of signal, it writes the floor (10th
 * percentile of the window peaks), the hits (90th percentile) and the mean onset interval into
 * its own sliders 10-12 (and the source, voicing and pitch into 14-17, Source when Auto Source is
 * On), then sets Learn back to Off, as the JSFX does in its code. The gate (a high-passed key, a
 * peak envelope, a threshold with hysteresis, hold, attack and release) is worked out from the
 * sliders and the rule tables (AssistedTargets.hpp) in update(). All buffers are members.
 */

#pragma once

#include "AssistedLearn.hpp"
#include "AssistedTargets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace nullassistedgate {

static constexpr int kNumValues = 19; // slider1..slider19 of assisted_gate.jsfx

class AssistedGateProcessor {
public:
    // s[i] is slider i+1 (the JSFX's doubles)
    double s[kNumValues] = { 0, 0, 0, 100, 0, 0, 0, 0, 0, -70, -20, 0, 0, 0, -1, 0, 0, 0, 0 };

    // the JSFX's @init
    void setSampleRate(double sr)
    {
        fSr = sr;
        fOn = false;
        fPrev = 0;
        fNw = fWn = fWpk = 0;
        fEnv = fGl = fHn = 0;
        fOpen = 0;
        fKl = fKr = 0;
        fG = 1;
        fLvl = -200;
        fLearn.setup(sr);
        update();
    }

    // the JSFX's update(): the gate from the sliders and the tables
    void update()
    {
        using namespace nullassisted;
        fSrc = s[18] >= 1 ? kSources - 1 + int(s[18]) : std::max(0, std::min(kSources - 1, int(s[1])));
        fTgt = s[17] >= 1 ? kTargets - 1 + int(s[17]) : std::max(0, std::min(kTargets - 1, int(s[2])));
        const double amt = s[3] / 100;
        const double gap = std::max(0.0, s[10] - s[9]);
        fThr = (s[9] + kGtShare[fTgt] * gap) + s[4];
        fThc = fThr - kGtHyst;
        fDepth = (kGtRange[fTgt] * amt) * std::min(1.0, gap / kGtGapMin);
        fActive = fDepth > 0.05;
        fRg = std::pow(10.0, -fDepth / 20);
        const double sp = std::pow(2.0, -s[5]);
        double rel = kGtRelease[fSrc] * kGtReleaseMul[fTgt];
        double hold = kGtHold[fSrc];
        if (s[11] > 0)
        {
            hold = std::max(kGtHoldMin, std::min(kGtHoldMax, kGtHoldShare * s[11]));
            rel = std::min(rel, std::max(kGtReleaseMin, kGtReleaseShare * s[11]));
        }
        fAtt = kGtAttack[fSrc] * sp;
        fRel = rel * sp;
        fHold = hold * sp;
        fAtc = 1 - std::exp(-1 / std::max(1.0, fAtt * (fSr / 1000)));
        fRtc = 1 - std::exp(-1 / std::max(1.0, fRel * (fSr / 1000)));
        fHs = std::floor(fHold * (fSr / 1000) + 0.5);
        fHc = 1 - std::exp(-2 * M_PI * (std::min(kGtKeyHpf[fSrc], 0.45 * fSr) / fSr));
        fPkd = std::exp(-1 / (0.0045 * fSr));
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
            // the key: each channel through a one-pole high-pass, then a peak envelope
            fKl += fHc * (l - fKl);
            fKr += fHc * (r - fKr);
            const double xl = l - fKl, xr = r - fKr;
            fEnv = std::max(std::max(std::fabs(xl), std::fabs(xr)), fEnv * fPkd);
            fLvl = 20 * std::log10(std::max(fEnv, 0.0000000001));
            // open over the threshold; under the lower one, hold, then close
            if (fLvl >= fThr)
            {
                fOpen = 1;
                fHn = fHs;
            }
            else if (fLvl < fThc)
            {
                if (fHn > 0)
                    fHn -= 1;
                else
                    fOpen = 0;
            }
            fGl += (fOpen - fGl) * (fOpen != 0 ? fAtc : fRtc);
            if (fGl < 0.000000001 && fOpen == 0)
                fGl = 0;
            fG = fActive ? fRg + (1 - fRg) * fGl : 1;
            if (s[6] >= 0.5)
            {
                outL[i] = float(xl * fOut);
                outR[i] = float(xr * fOut);
            }
            else
            {
                outL[i] = float(l * (fG * fOut));
                outR[i] = float(r * (fG * fOut));
            }
        }
        return changed;
    }

    // for the interface
    bool learning() const { return fOn; }
    double progress() const { return std::min(1.0, fNw / 300.0); }
    double heard() const { return fNw * 0.05; }
    double reduction() const { return -20 * std::log10(std::max(fG, 0.000001)); }
    double keyLevel() const { return fLvl; }
    bool active() const { return fActive; }
    double threshold() const { return fThr; }
    double depth() const { return fDepth; }
    double attack() const { return fAtt; }
    double release() const { return fRel; }
    double hold() const { return fHold; }
    // the static curve: output level for an input level (dB)
    double curve(double x) const { return fActive && x < fThr ? x - fDepth : x; }

private:
    void start()
    {
        fNw = 0;
        fWn = 0;
        fWpk = 0;
        fLearn.start();
        fOn = true;
    }

    static double round1(double v) { return std::floor(v * 10 + 0.5) / 10; }

    double pct(double p, double total) const
    {
        double c = 0;
        int r = -1;
        for (int i = 0; i < 1000; ++i)
        {
            c += fHist[i];
            if (r < 0 && c >= p * total)
                r = i;
        }
        return -100 + (std::max(0, r) + 0.5) / 10;
    }

    // one sample of the JSFX's learn analysis; returns true when Learn finished
    bool listen(double l, double r)
    {
        fWpk = std::max(fWpk, std::max(std::fabs(l), std::fabs(r)));
        fLearn.sample(l, r);
        fWn += 1;
        if (fWn >= fLearn.windowLength())
        {
            if (fNw < kMaxWindows)
            {
                fLv[fNw] = 20 * std::log10(std::max(fWpk, 0.00001));
                fNw += 1;
            }
            fWpk = 0;
            fWn = 0;
            // 15 s: finish, or start over when it heard less than 0.5 s of signal
            if (fNw >= 300)
            {
                if (fLearn.windows() >= 10)
                {
                    finish();
                    return true;
                }
                fNw = 0;
                fLearn.start();
            }
        }
        return false;
    }

    void finish()
    {
        using namespace nullassisted;
        fLearn.finish(int(s[1]));
        std::fill(fHist, fHist + 1000, 0.0);
        for (int i = 0; i < fNw; ++i)
            fHist[std::max(0, std::min(999, int(std::floor((fLv[i] + 100) * 10))))] += 1;
        s[9] = round1(std::max(-100.0, std::min(0.0, pct(0.1, fNw))));
        s[10] = round1(std::max(-100.0, std::min(0.0, pct(0.9, fNw))));
        const double ons = fLearn.onsets();
        s[11] = ons >= 2 ? std::max(0.0, std::min(2000.0, std::floor((fNw * 50.0) / ons + 0.5))) : 0.0;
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

    static constexpr int kMaxWindows = 320;
    nullassisted::AssistedLearn fLearn;
    double fSr = 48000;
    bool fOn = false, fActive = false;
    double fPrev = 0;
    int fSrc = 0, fTgt = 0, fNw = 0;
    double fWn = 0, fWpk = 0;
    double fThr = -55, fThc = -59, fDepth = 20, fRg = 0.1, fAtt = 2, fRel = 120, fHold = 40;
    double fAtc = 0, fRtc = 0, fHs = 0, fHc = 0, fPkd = 0, fOut = 1;
    double fKl = 0, fKr = 0, fEnv = 0, fLvl = -200, fGl = 0, fHn = 0, fOpen = 0, fG = 1;
    double fLv[kMaxWindows] = {};
    double fHist[1000] = {};
};

} // namespace nullassistedgate
