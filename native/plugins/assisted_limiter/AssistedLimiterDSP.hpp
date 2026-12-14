/*
 * NULL JSFX - Assisted Limiter: the DSP of assisted_limiter.jsfx in double, in the EEL2 order
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Learn runs the shared analysis (AssistedLearn.hpp) and, beside it, the BS.1770 integrated
 * loudness (as Assisted Comp) and the true peak (the limiter's detector before the drive). After
 * 15 s of signal, or when Learn is turned off after 0.5 s, it writes both into its own sliders
 * 10-11 (and the source, voicing and pitch into 13-16, Source when Auto Source is On), then sets
 * Learn back to Off, as the JSFX does in its code. Learn Reference does the same for the
 * reference's loudness (slider 21) and turns Use Reference on. The limiter is Limiter's
 * (LimiterDSP.hpp) in Brickwall mode with True Peak, fed the gain, ceiling and release worked out
 * in update() from the sliders and the rule tables (AssistedTargets.hpp). Buffers are allocated
 * in setSampleRate().
 */

#pragma once

#include "AssistedLearn.hpp"
#include "AssistedRefFile.hpp"
#include "AssistedTargets.hpp"
#include "../limiter/LimiterDSP.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace nullassistedlimiter {

static constexpr int kNumValues = 22; // slider1..slider22 of assisted_limiter.jsfx (slider23, the
// Reference File, is the plugin's "referencefile" state: AssistedRefFile.hpp)
static constexpr int kLoudBins = 700;  // 0.1 LU from -70 LUFS

class AssistedLimiterProcessor {
public:
    // s[i] is slider i+1 (the JSFX's doubles)
    double s[kNumValues] = { 0, 4, 0, 100, 0, 0, 0, 0, 0, -23, -6, 0, 4, -1, 0, 0, 0, 0, 0, 0, -14 , 0 };

    // the JSFX's @init
    void setSampleRate(double sr)
    {
        fSr = sr;
        fFeeding = false;
        fOn = fRef = false;
        fPrev = fRprev = 0;
        double k = std::tan(M_PI * (1681.974450955533 / sr));
        const double vh = std::pow(10.0, 3.999843853973347 / 20);
        const double vb = std::pow(vh, 0.4996667741545416);
        double q = 0.7071752369554196;
        const double a0 = 1 + k / q + k * k;
        fB0 = (vh + vb * (k / q) + k * k) / a0;
        fB1 = 2 * ((k * k - vh) / a0);
        fB2 = (vh - vb * (k / q) + k * k) / a0;
        fA1 = 2 * ((k * k - 1) / a0);
        fA2 = (1 - k / q + k * k) / a0;
        k = std::tan(M_PI * (38.13547087602444 / sr));
        q = 0.5003270373238773;
        const double c0 = 1 + k / q + k * k;
        fC1 = 2 * ((k * k - 1) / c0);
        fC2 = (1 - k / q + k * k) / c0;
        fLim.setSampleRate(sr);
        fLearn.setup(sr);
        update();
    }

    // the JSFX's update(): gain, ceiling and release from the sliders and the tables
    void update()
    {
        using namespace nullassisted;
        fSrc = s[16] >= 1 ? kSources - 1 + int(s[16]) : std::max(0, std::min(kSources - 1, int(s[1])));
        fTgt = std::max(0, std::min(int(sizeof(kLmLufs) / sizeof(kLmLufs[0])) - 1, int(s[2])));
        const double amt = s[3] / 100;
        fUref = s[18] >= 0.5 && s[19] >= 0.5;
        const double lt = (fUref ? s[20] : kLmLufs[fTgt]) + s[4];
        fLt = lt;
        fCdb = std::min(-0.1, kLmCeiling[fTgt] + s[5]);
        fGain = s[8] >= 0.5 ? std::max(kLmGainMin, std::min(kLmGainMax, (lt - s[9]) * amt)) : 0.0;
        const double thr = fCdb - fGain;
        fRel = kLmRelease[fSrc] * std::pow(2.0, s[6]);
        fLim.setParams(2, thr, fCdb, fRel, kLmLookaheadMs, true, s[7] >= 0.5);
        fDrive = std::pow(10.0, (fCdb - thr) / 20);
    }

    // the latency the JSFX reports (pdc_delay = look-ahead + 6)
    int latency() const { return fLim.latency(); }

    // the JSFX's @block. Returns true when the sliders changed (Learn or Learn Reference finished).
    bool block()
    {
        bool changed = false;
        if (s[0] >= 0.5 && fPrev < 0.5)
        {
            if (fRef)
            {
                s[17] = 0;
                changed = true;
            }
            fRef = false;
            fFeeding = false;
            start();
        }
        if (s[17] >= 0.5 && fRprev < 0.5 && !fOn)
        {
            fRef = true;
            start();
            // (4.3) Reference From File: the Reference File plays through the same analysis,
            // kRefStep samples per block (the JSFX reads it at once in @block); unreadable or too
            // short to learn from, it gives up and turns Learn Reference off
            if (s[21] >= 0.5)
            {
                fFeeding = fFile && fFeed.open(*fFile, fSr);
                if (!fFeeding)
                    changed = endFeed() || changed;
            }
        }
        if (fFeeding)
            changed = feed() || changed;
        if ((fRef ? s[17] : s[0]) < 0.5 && fOn)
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
        fRprev = s[17] >= 0.5 ? 1 : 0;
        return changed;
    }

    // the JSFX's @sample over a block; refL/refR: pins 3/4 (the reference), or null
    bool process(const float* inL, const float* inR, float* outL, float* outR, uint32_t frames,
                 const float* refL = nullptr, const float* refR = nullptr)
    {
        bool changed = false;
        for (uint32_t i = 0; i < frames; ++i)
        {
            double l = inL[i], r = inR[i];
            if (fOn && !fFeeding)
            {
                const double a = fRef ? (refL ? double(refL[i]) : 0.0) : l;
                const double b = fRef ? (refR ? double(refR[i]) : 0.0) : r;
                if (listen(a, b))
                    changed = true;
            }
            fLim.processSample(l, r);
            if (fOn && !fRef)
                fTpm = std::max(fTpm, fLim.lastPeak() / fDrive);
            outL[i] = float(l);
            outR[i] = float(r);
        }
        return changed;
    }

    // for the interface
    bool learning() const { return fOn; }
    bool learningReference() const { return fOn && fRef; }
    double progress() const { return std::min(1.0, fLearn.windows() / 300.0); }
    double heard() const { return fLearn.windows() * 0.05; }
    double reduction() const { return -20 * std::log10(std::max(fLim.gain(), 0.000001)); }
    double target() const { return fLt; }
    double ceiling() const { return fCdb; }
    double gain() const { return fGain; }
    double release() const { return fRel; }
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
        s[17] = 0;
        return true;
    }

    void start()
    {
        std::fill(fKc, fKc + kLoudBins, 0.0);
        std::fill(fKp, fKp + kLoudBins, 0.0);
        std::fill(fSub, fSub + 4, 0.0);
        fSublen = std::floor(0.1 * fSr);
        fZ1l = fZ2l = fZ3l = fZ4l = 0;
        fZ1r = fZ2r = fZ3r = fZ4r = 0;
        fKacc = 0; fKn = 0; fKsubs = 0; fKw = 0;
        fTpm = 0;
        fLearn.start();
        fOn = true;
    }

    static double round1(double v) { return std::floor(v * 10 + 0.5) / 10; }
    static double pdb(double x) { return x > 0 ? 10 * std::log10(x) : -200.0; }

    // one sample of the JSFX's learn analysis; returns true when Learn finished
    bool listen(double a, double b)
    {
        fLearn.sample(a, b);
        // loudness: K-weighted power in 100 ms sums, a 400 ms block every 100 ms
        double y = fB0 * a + fZ1l;
        fZ1l = fB1 * a - fA1 * y + fZ2l;
        fZ2l = fB2 * a - fA2 * y;
        const double kl = y + fZ3l;
        fZ3l = -2 * y - fC1 * kl + fZ4l;
        fZ4l = y - fC2 * kl;
        y = fB0 * b + fZ1r;
        fZ1r = fB1 * b - fA1 * y + fZ2r;
        fZ2r = fB2 * b - fA2 * y;
        const double kr = y + fZ3r;
        fZ3r = -2 * y - fC1 * kr + fZ4r;
        fZ4r = y - fC2 * kr;
        fKacc += kl * kl + kr * kr;
        fKn += 1;
        if (fKn >= fSublen)
        {
            fSub[fKw] = fKacc;
            fKw = (fKw + 1) % 4;
            fKsubs += 1;
            fKacc = 0;
            fKn = 0;
            if (fKsubs >= 4)
            {
                const double bp = (fSub[0] + fSub[1] + fSub[2] + fSub[3]) / (4 * fSublen);
                const double bl = pdb(bp) - 0.691;
                if (bl > -70)
                {
                    const int bi = int(std::min(double(kLoudBins - 1), std::floor((bl + 70) * 10)));
                    fKc[bi] += 1;
                    fKp[bi] += bp;
                }
            }
        }
        if (fLearn.windows() >= 300)
        {
            finish();
            return true;
        }
        return false;
    }

    void finish()
    {
        using namespace nullassisted;
        // integrated loudness: the mean of the blocks over -70 LUFS, then of those over it - 10 LU
        double p = 0, c = 0, lv = -70;
        for (int i = 0; i < kLoudBins; ++i)
        {
            p += fKp[i];
            c += fKc[i];
        }
        if (c > 0)
        {
            const double g = -0.691 + (10 * std::log10(p / c) - 10);
            const int lo = int(std::max(0.0, std::ceil((g + 70) * 10)));
            p = c = 0;
            for (int i = lo; i < kLoudBins; ++i)
            {
                p += fKp[i];
                c += fKc[i];
            }
            lv = c > 0 ? round1(std::max(-70.0, std::min(0.0, -0.691 + 10 * std::log10(p / c)))) : -70.0;
        }
        if (fRef)
        {
            s[20] = lv;
            s[19] = 1;
            s[18] = 1;
            s[17] = 0;
        }
        else
        {
            s[9] = lv;
            s[10] = round1(std::max(-70.0, std::min(12.0, 20 * std::log10(std::max(fTpm, 0.0000001)))));
            fLearn.finish(int(s[1]));
            s[12] = fLearn.src;
            s[13] = std::floor(100 * fLearn.voiced + 0.5);
            s[14] = std::max(0.0, std::min(1000.0, std::floor(fLearn.f0 + 0.5)));
            s[15] = std::max(0.0, std::min(1000.0, std::floor(fLearn.f0lo + 0.5)));
            // Auto Source; a Source Detail of another source goes back to General
            if (s[11] >= 0.5)
            {
                s[1] = fLearn.src;
                if (s[16] >= 1 && kSourceParent[kSources - 1 + int(s[16])] != fLearn.src)
                    s[16] = 0;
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

    nullassisted::AssistedLearn fLearn;
    nulllimiter::LimiterProcessor fLim;
    double fSr = 48000;
    bool fOn = false, fRef = false, fUref = false;
    const nullassisted::RefFile* fFile = nullptr; // (4.3) the Reference File
    nullassisted::RefFeed fFeed;
    bool fFeeding = false;
    double fPrev = 0, fRprev = 0;
    int fSrc = 4, fTgt = 0;
    double fLt = -14, fCdb = -1, fGain = 0, fRel = 200, fDrive = 1, fTpm = 0;
    double fB0 = 0, fB1 = 0, fB2 = 0, fA1 = 0, fA2 = 0, fC1 = 0, fC2 = 0;
    double fZ1l = 0, fZ2l = 0, fZ3l = 0, fZ4l = 0, fZ1r = 0, fZ2r = 0, fZ3r = 0, fZ4r = 0;
    double fKc[kLoudBins] = {}, fKp[kLoudBins] = {}, fSub[4] = {};
    double fSublen = 4800, fKacc = 0, fKn = 0, fKsubs = 0;
    int fKw = 0;
};

} // namespace nullassistedlimiter
