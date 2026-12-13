/*
 * NULL JSFX - Assisted Saturation: the DSP of assisted_saturation.jsfx in double, in the EEL2 order
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Learn runs the shared analysis (AssistedLearn.hpp). After 15 s of signal (300 windows), or when
 * Learn is turned off after 0.5 s of it, it writes the loud level (the power mean of the windows
 * the relative gate keeps), the crest factor and the brightness (the energy share above 5 kHz)
 * into its own sliders 11-13 (and the source, voicing and pitch into 15-18, Source when Auto
 * Source is On), then sets Learn back to Off, as the JSFX does in its code. The saturation
 * (staging, drive, a biased soft clip with a small-signal gain of 1, a DC blocker, a tilt and the
 * mix) is worked out from the sliders and the rule tables (AssistedTargets.hpp) in update().
 */

#pragma once

#include "AssistedLearn.hpp"
#include "AssistedTargets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace nullassistedsaturation {

static constexpr int kNumValues = 20; // slider1..slider20 of assisted_saturation.jsfx

class AssistedSaturationProcessor {
public:
    // s[i] is slider i+1 (the JSFX's doubles)
    double s[kNumValues] = { 0, 4, 0, 100, 0, 0, 0, 0, 0, 0, -18, 12, -20, 0, 4, -1, 0, 0, 0, 0 };

    // the JSFX's @init
    void setSampleRate(double sr)
    {
        fSr = sr;
        fOn = false;
        fPrev = 0;
        fDl = fDr = fXl = fXr = fTl = fTr = 0;
        fEi = fEw = fGr = 0;
        fLearn.setup(sr);
        update();
    }

    // the soft clip: x (27 + x^2) / (27 + 9 x^2), +-1 from |x| = 3 (the Pade form of tanh)
    static double shape(double x)
    {
        return x >= 3 ? 1 : x <= -3 ? -1 : x * (27 + x * x) / (27 + 9 * x * x);
    }

    // the JSFX's update(): the saturation from the sliders and the tables
    void update()
    {
        using namespace nullassisted;
        fSrc = s[19] >= 1 ? kSources - 1 + int(s[19]) : std::max(0, std::min(kSources - 1, int(s[1])));
        fTgt = s[18] >= 1 ? kTargets - 1 + int(s[18]) : std::max(0, std::min(kTargets - 1, int(s[2])));
        const double amt = s[3] / 100;
        fPre = std::pow(10.0, std::max(-kStStageMax, std::min(kStStageMax, kStStageRef - s[10])) / 20);
        const double d = kStDrive[fTgt] * kStDriveMul[fSrc] - kStCrestK * std::max(0.0, s[11] - kStCrestRef);
        fDrv = std::max(kStDriveMin, std::min(kStDriveMax, std::max(0.0, d) * amt + s[4]));
        fK = fPre * std::pow(10.0, fDrv / 20);
        fB = kStBias[fTgt];
        const double b = fB;
        const double q = 27 + 9 * b * b;
        fFb = shape(b);
        fN = 1 / (fK * (((27 + 3 * b * b) * q - (b * (27 + b * b)) * (18 * b)) / (q * q)));
        const double t = std::max(-kStTiltMax, std::min(kStTiltMax, kStTilt[fTgt] - kStBrightK * std::max(0.0, s[12] - kStBrightRef)));
        fTlt = t + s[5];
        fThi = std::pow(10.0, fTlt / 40);
        fTlo = 1 / fThi;
        fTa = 1 - std::exp(-2 * M_PI * (std::min(kStTiltHz, 0.45 * fSr) / fSr));
        fDc = std::exp(-2 * M_PI * (kStDcHz / fSr));
        fMix = std::max(0.0, std::min(1.0, (kStMix[fSrc] * kStMixMul[fTgt]) * std::min(1.0, amt) + s[6] / 100));
        fOut = std::pow(10.0, s[8] / 20);
        fPk = std::exp(-1 / (0.3 * fSr));
    }

    // the JSFX's @block: Learn turned on starts, turned off early finishes or gives up.
    // Returns true when the sliders changed (Learn finished).
    bool block()
    {
        bool changed = false;
        if (s[0] >= 0.5 && fPrev < 0.5)
        {
            fLearn.start();
            fOn = true;
        }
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
            if (fOn)
            {
                fLearn.sample(l, r);
                if (fLearn.windows() >= 300)
                {
                    finish();
                    changed = true;
                }
            }
            // the shaper, its DC blocker and the tilt, on each channel; then the mix
            double y = (shape(l * fK + fB) - fFb) * fN;
            double v = (y - fXl) + fDc * fDl;
            fXl = y;
            fDl = v;
            fTl += fTa * (v - fTl);
            const double wl = fTl * fTlo + (v - fTl) * fThi;
            y = (shape(r * fK + fB) - fFb) * fN;
            v = (y - fXr) + fDc * fDr;
            fXr = y;
            fDr = v;
            fTr += fTa * (v - fTr);
            const double wr = fTr * fTlo + (v - fTr) * fThi;
            // for the meter: how far the shaper takes the peaks down (dB)
            fEi = std::max(std::max(std::fabs(l), std::fabs(r)), fEi * fPk);
            fEw = std::max(std::max(std::fabs(wl), std::fabs(wr)), fEw * fPk);
            fGr = fEi > 0.00001 ? std::max(0.0, 20 * std::log10(fEi / std::max(fEw, 0.0000000001))) : 0;
            const double ol = l + (wl - l) * fMix;
            const double orr = r + (wr - r) * fMix;
            if (s[7] >= 0.5)
            {
                outL[i] = float((ol - l) * fOut);
                outR[i] = float((orr - r) * fOut);
            }
            else
            {
                outL[i] = float(ol * fOut);
                outR[i] = float(orr * fOut);
            }
        }
        return changed;
    }

    // for the interface
    bool learning() const { return fOn; }
    double progress() const { return std::min(1.0, fLearn.windows() / 300.0); }
    double heard() const { return fLearn.windows() * 0.05; }
    double reduction() const { return fGr; }
    double drive() const { return fDrv; }
    double mix() const { return fMix; }
    double tilt() const { return fTlt; }
    double bias() const { return fB; }
    // the shaper's curve before the mix, for an input x
    double curve(double x) const { return (shape(x * fK + fB) - fFb) * fN; }

private:
    static double round1(double v) { return std::floor(v * 10 + 0.5) / 10; }

    void finish()
    {
        using namespace nullassisted;
        const int nw = fLearn.windows();
        const double* lv = fLearn.levels();
        const double g = fLearn.relGate(lv, nw);
        double p = 0, k = 0;
        for (int i = 0; i < nw; ++i)
            if (lv[i] >= g)
            {
                p += std::pow(10.0, lv[i] / 10);
                k += 1;
            }
        fLearn.finish(int(s[1]));
        s[10] = k > 0 ? std::max(-60.0, std::min(0.0, round1(10 * std::log10(std::max(p / k, 0.000000000001))))) : -18.0;
        s[11] = std::max(0.0, std::min(30.0, round1(fLearn.crest)));
        s[12] = std::max(-60.0, std::min(0.0, round1(10 * std::log10(std::max(fLearn.high, 0.000001)))));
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
        s[9] = 1;
        s[0] = 0;
        fOn = false;
        fPrev = 0;
        update();
    }

    nullassisted::AssistedLearn fLearn;
    double fSr = 48000;
    bool fOn = false;
    double fPrev = 0;
    int fSrc = 0, fTgt = 0;
    double fPre = 1, fDrv = 0, fK = 1, fB = 0, fFb = 0, fN = 1, fTlt = 0, fThi = 1, fTlo = 1, fTa = 0, fDc = 0;
    double fMix = 0, fOut = 1, fPk = 0;
    double fDl = 0, fDr = 0, fXl = 0, fXr = 0, fTl = 0, fTr = 0, fEi = 0, fEw = 0, fGr = 0;
};

} // namespace nullassistedsaturation
