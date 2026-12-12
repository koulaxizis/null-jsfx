/*
 * NULL JSFX - Assisted Comp: the DSP of assisted_comp.jsfx in double, in the EEL2 order
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Learn listens in 50 ms windows (only windows above -60 dBFS RMS count): a level histogram,
 * the crest factor, the time between onsets and the BS.1770 integrated loudness. After 15 s of
 * signal, or when Learn is turned off after 0.5 s, it writes its measurements into its own
 * sliders 9-14 and sets Learn (slider 1) back to Off, as the JSFX does in its code; the plugin
 * then stores them as its parameter values. Since 4.3 the shared analysis (AssistedLearn.hpp)
 * runs beside it: the median and crest factor count only the windows its relative gate keeps,
 * and it writes the suggested source, voicing and pitch into sliders 16-19 (and Source when Auto
 * Source, slider 15, is On). The compressor (peak detector, 6 dB soft knee,
 * attack/release gain smoothing, makeup, Mix, Output) is worked out from the sliders and the
 * rule tables (AssistedTargets.hpp) in update(). All buffers are members: nothing is allocated.
 */

#pragma once

#include "AssistedLearn.hpp"
#include "AssistedRefFile.hpp"
#include "AssistedTargets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace nullassistedcomp {

static constexpr int kNumValues = 27; // slider1..slider27 of assisted_comp.jsfx (slider28, the
// Reference File, is the plugin's "referencefile" state: AssistedRefFile.hpp)
static constexpr int kLevelBins = 800; // 0.1 dB from -80 dBFS
static constexpr int kLoudBins = 700;  // 0.1 LU from -70 LUFS

class AssistedCompProcessor {
public:
    // s[i] is slider i+1 (the JSFX's doubles)
    double s[kNumValues] = { 0, 0, 0, 100, 0, 0, 100, 0, 0, -18, -24, 12, 0, -23, 0, 3, -1, 0, 0, 0, 0, 0, 0, 0, 12, -23 , 0 };

    // the JSFX's @init
    void setSampleRate(double sr)
    {
        fSr = sr;
        fFeeding = false;
        fOn = false;
        fRef = false;
        fRprev = 0;
        fPrev = 0;
        fEnv = 1;
        fGr = 0;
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
        fEf = 1 - std::exp(-1 / (0.005 * sr));
        fEs = 1 - std::exp(-1 / (0.1 * sr));
        fLearn.setup(sr);
        update();
    }

    // the JSFX's update(): the compressor from the sliders and the tables
    void update()
    {
        using namespace nullassisted;
        // since 4.3 Extra Target and Source Detail, when set, stand in for Target and Source
        fSrc = s[20] >= 1 ? kSources - 1 + int(s[20]) : std::max(0, std::min(kSources - 1, int(s[1])));
        fTgt = s[19] >= 1 ? kTargets - 1 + int(s[19]) : std::max(0, std::min(kTargets - 1, int(s[2])));
        const bool lr = s[8] >= 0.5;
        const double amt = s[3] / 100;
        fRed = kCompReduction[fTgt] * amt;
        // since 4.3 Use Reference: compress the loud parts until the crest factor is the reference's
        // (1-12 dB), and aim the loudness at the reference's
        fUref = lr && s[22] >= 0.5 && s[23] >= 0.5;
        if (fUref)
            fRed = std::max(1.0, std::min(12.0, s[11] - s[24])) * amt;
        fLt = fUref ? s[25] : kCompLoudness[fTgt];
        fRatio = std::max(1.5, std::min(10.0, kCompRatio[fSrc] + kCompRatioAdd[fTgt]));
        fSlope = 1 - 1 / fRatio;
        fThr = std::max(-60.0, std::min(0.0, s[9] - fRed / fSlope - s[4]));
        fActive = fRed > 0.05 || s[4] > 0;
        const double sp = std::pow(2.0, -s[5]);
        const double t = std::max(0.0, std::min(1.0, (s[11] - 9) / 6));
        fAtt = std::max(0.1, std::min(200.0, (kCompAttackLo + t * (kCompAttackHi - kCompAttackLo)) * kCompAttackMul[fTgt] * sp));
        const double rel = s[12] > 0 ? std::max(kCompReleaseMin, std::min(kCompReleaseMax, kCompRelease * s[12])) : kCompReleaseNone;
        fRel = std::max(10.0, std::min(2000.0, rel * sp));
        fAtc = 1 - std::exp(-1 / (fAtt * (fSr / 1000)));
        fRtc = 1 - std::exp(-1 / (fRel * (fSr / 1000)));
        fMk = fActive ? (fRed + std::max(0.0, s[4]) * fSlope) * 0.5 : 0.0;
        fAuto = lr && fLt < 0
                    ? std::max(-24.0, std::min(24.0, fLt - (s[13] + (fMk - kCompLoudnessShare * 2 * fMk))))
                    : 0.0;
        fMkl = std::pow(10.0, fMk / 20);
        fMix = s[6] / 100;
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
                s[21] = 0;
                changed = true;
            }
            fRef = false;
            fFeeding = false;
            start();
        }
        if (s[21] >= 0.5 && fRprev < 0.5 && !fOn)
        {
            fRef = true;
            start();
            // (4.3) Reference From File: the Reference File plays through the same analysis,
            // kRefStep samples per block (the JSFX reads it at once in @block); unreadable or too
            // short to learn from, it gives up and turns Learn Reference off
            if (s[26] >= 0.5)
            {
                fFeeding = fFile && fFeed.open(*fFile, fSr);
                if (!fFeeding)
                    changed = endFeed() || changed;
            }
        }
        if (fFeeding)
            changed = feed() || changed;
        if ((fRef ? s[21] : s[0]) < 0.5 && fOn)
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
        fRprev = s[21] >= 0.5 ? 1 : 0;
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
            const double l = inL[i], r = inR[i];
            if (fOn && !fFeeding)
            {
                // Learn listens to the track, Learn Reference to inputs 3/4
                const double a = fRef ? (refL ? double(refL[i]) : 0.0) : l;
                const double b = fRef ? (refR ? double(refR[i]) : 0.0) : r;
                if (listen(a, b))
                    changed = true;
            }
            if (fActive)
            {
                const double x = std::max(std::max(std::fabs(l), std::fabs(r)), 0.000001);
                const double ex = 20 * std::log10(x) - fThr;
                const double tg = ex <= 0 ? 0.0 : ex < 6 ? fSlope * ex * (ex / 12) : fSlope * (ex - 3);
                const double gt = std::pow(10.0, -tg / 20);
                fEnv += (gt - fEnv) * (gt < fEnv ? fAtc : fRtc);
            }
            else
                fEnv = 1;
            fGr = -20 * std::log10(fEnv);
            const double w0 = l * fEnv * fMkl;
            const double w1 = r * fEnv * fMkl;
            outL[i] = float((l + (w0 - l) * fMix) * fOut);
            outR[i] = float((r + (w1 - r) * fMix) * fOut);
        }
        return changed;
    }

    // output level (dB) for an input level (dB), with makeup, at full Mix (the GFX's cg_curve)
    double curve(double x) const
    {
        const double ex = x - fThr;
        return fActive ? x - (ex <= 0 ? 0.0 : ex < 6 ? fSlope * ex * (ex / 12) : fSlope * (ex - 3)) + fMk : x;
    }

    // for the interface
    bool learning() const { return fOn; }
    double progress() const { return fNeed > 0 ? std::min(1.0, fN / fNeed) : 0.0; }
    double heard() const { return fSr > 0 ? fN / fSr : 0.0; }
    double reduction() const { return fGr; }
    bool active() const { return fActive; }
    double threshold() const { return fThr; }
    double ratio() const { return fRatio; }
    double attack() const { return fAtt; }
    double release() const { return fRel; }
    double makeup() const { return fMk; }
    double autoLevel() const { return fAuto; }
    double loudnessTarget() const { return fLt; }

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
            if (fN >= 0.5 * fSr)
                finish();
            else
            {
                fOn = false;
                fRef = false;
            }
        }
        s[21] = 0;
        return true;
    }

    void start()
    {
        std::fill(fLh, fLh + kLevelBins, 0.0);
        std::fill(fKc, fKc + kLoudBins, 0.0);
        std::fill(fKp, fKp + kLoudBins, 0.0);
        std::fill(fSub, fSub + 4, 0.0);
        fWin = std::floor(0.05 * fSr);
        fNeed = std::floor(15 * fSr);
        fSublen = std::floor(0.1 * fSr);
        fWn = fWp = 0;
        fN = 0;
        fZ1l = fZ2l = fZ3l = fZ4l = 0;
        fZ1r = fZ2r = fZ3r = fZ4r = 0;
        fKacc = 0; fKn = 0; fKsubs = 0; fKw = 0;
        fFf = fFs = 0;
        fT = 0; fLast = -1; fIs = 0; fIn = 0;
        fLearn.start();
        fOn = true;
    }

    static double round1(double v) { return std::floor(v * 10 + 0.5) / 10; }
    static double pdb(double x) { return x > 0 ? 10 * std::log10(x) : -200.0; }

    // the level under which a share p of the windows lies
    double pct(double p, double total) const
    {
        double c = 0;
        int r = -1;
        for (int i = 0; i < kLevelBins; ++i)
        {
            c += fLh[i];
            if (r < 0 && c >= p * total)
                r = i;
        }
        return -80 + (std::max(0, r) + 0.5) / 10;
    }

    // one sample of the JSFX's learn analysis; returns true when Learn finished
    bool listen(double l, double r)
    {
        fLearn.sample(l, r);
        // 50 ms windows: level (the crest factor comes from the shared analysis)
        const double pw = (l * l + r * r) * 0.5;
        fWp += pw;
        fWn += 1;
        // onsets: a fast envelope jumping 6 dB over a slow one, 50 ms apart at least
        const double x = std::max(std::fabs(l), std::fabs(r));
        fFf += (x - fFf) * fEf;
        fFs += (x - fFs) * fEs;
        if (fFf > 0.003 && fFf > 2 * fFs && (fLast < 0 || fT - fLast >= 0.05 * fSr))
        {
            if (fLast >= 0 && fT - fLast <= 2 * fSr)
            {
                fIs += fT - fLast;
                fIn += 1;
            }
            fLast = fT;
        }
        fT += 1;
        // loudness: K-weighted power in 100 ms sums, a 400 ms block every 100 ms
        double y = fB0 * l + fZ1l;
        fZ1l = fB1 * l - fA1 * y + fZ2l;
        fZ2l = fB2 * l - fA2 * y;
        const double kl = y + fZ3l;
        fZ3l = -2 * y - fC1 * kl + fZ4l;
        fZ4l = y - fC2 * kl;
        y = fB0 * r + fZ1r;
        fZ1r = fB1 * r - fA1 * y + fZ2r;
        fZ2r = fB2 * r - fA2 * y;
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
        if (fWn >= fWin)
        {
            if (fWp > 0.000001 * fWn)
            {
                const double wr = std::sqrt(fWp / fWn);
                const double lv = 20 * std::log10(wr);
                fLh[int(std::max(0.0, std::min(double(kLevelBins - 1), std::floor((lv + 80) * 10))))] += 1;
                fN += fWn;
            }
            fWp = 0;
            fWn = 0;
            if (fN >= fNeed)
            {
                finish();
                return true;
            }
        }
        return false;
    }

    // the measurements, written to the sliders; Learn goes back to Off
    void finish()
    {
        // Learn Reference (since 4.3) measures as Learn does, keeps what the reference needs and
        // puts the learned sliders back
        double saved[5];
        for (int i = 0; i < 5; ++i)
            saved[i] = s[9 + i];
        double total = 0;
        for (int i = 0; i < kLevelBins; ++i)
            total += fLh[i];
        s[9] = round1(std::max(-80.0, std::min(0.0, pct(0.9, total))));
        // the median and the crest factor of the windows the relative gate keeps
        const int nw = fLearn.windows();
        const double* lv = fLearn.levels();
        const double* cr = fLearn.crests();
        const double g = fLearn.relGate(lv, nw);
        std::fill(fLh, fLh + kLevelBins, 0.0);
        double k = 0, cs = 0;
        for (int i = 0; i < nw; ++i)
        {
            if (lv[i] >= g)
            {
                fLh[int(std::max(0.0, std::min(double(kLevelBins - 1), std::floor((lv[i] + 80) * 10))))] += 1;
                cs += cr[i];
                k += 1;
            }
        }
        s[10] = round1(std::max(-80.0, std::min(0.0, pct(0.5, k))));
        s[11] = round1(std::max(0.0, std::min(30.0, k > 0 ? cs / k : 12.0)));
        s[12] = fIn >= 2 ? std::max(0.0, std::min(2000.0, std::floor(fIs / fIn * (1000 / fSr) + 0.5))) : 0.0;
        // integrated loudness: the mean of the blocks over -70 LUFS, then of those over it - 10 LU
        double p = 0, c = 0;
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
            s[13] = c > 0 ? round1(std::max(-70.0, std::min(0.0, -0.691 + 10 * std::log10(p / c)))) : -70.0;
        }
        else
            s[13] = -70;
        if (fRef)
        {
            s[24] = s[11];
            s[25] = s[13];
            for (int i = 0; i < 5; ++i)
                s[9 + i] = saved[i];
            s[23] = 1;
            s[22] = 1;
            s[21] = 0;
            fOn = false;
            fRef = false;
            update();
            return;
        }
        // the shared analysis (since 4.3): the source it suggests, voicing and pitch
        fLearn.finish(int(s[1]));
        s[15] = fLearn.src;
        s[16] = std::floor(100 * fLearn.voiced + 0.5);
        s[17] = std::max(0.0, std::min(1000.0, std::floor(fLearn.f0 + 0.5)));
        s[18] = std::max(0.0, std::min(1000.0, std::floor(fLearn.f0lo + 0.5)));
        if (s[14] >= 0.5)
        {
            // Auto Source; a Source Detail of another source goes back to General
            s[1] = fLearn.src;
            if (s[20] >= 1 && nullassisted::kSourceParent[nullassisted::kSources - 1 + int(s[20])] != fLearn.src)
                s[20] = 0;
        }
        s[8] = 1;
        s[0] = 0;
        fOn = false;
        fPrev = 0;
        update();
    }

    double fSr = 48000;
    // K-weighting and envelope coefficients
    double fB0 = 1, fB1 = 0, fB2 = 0, fA1 = 0, fA2 = 0, fC1 = 0, fC2 = 0, fEf = 0, fEs = 0;
    // learn state
    bool fOn = false;
    double fPrev = 0, fRprev = 0, fLt = 0;
    bool fRef = false, fUref = false;
    const nullassisted::RefFile* fFile = nullptr; // (4.3) the Reference File
    nullassisted::RefFeed fFeed;
    bool fFeeding = false;
    double fLh[kLevelBins] = {}, fKc[kLoudBins] = {}, fKp[kLoudBins] = {}, fSub[4] = {};
    double fWin = 2400, fNeed = 720000, fSublen = 4800;
    double fWn = 0, fWp = 0, fN = 0;
    double fZ1l = 0, fZ2l = 0, fZ3l = 0, fZ4l = 0, fZ1r = 0, fZ2r = 0, fZ3r = 0, fZ4r = 0;
    double fKacc = 0, fKn = 0, fKsubs = 0;
    int fKw = 0;
    double fFf = 0, fFs = 0, fT = 0, fLast = -1, fIs = 0, fIn = 0;
    nullassisted::AssistedLearn fLearn;
    // the compressor
    int fSrc = 0, fTgt = 0;
    double fRed = 0, fRatio = 2, fSlope = 0.5, fThr = 0, fAtt = 10, fRel = 150, fAtc = 0, fRtc = 0;
    double fMk = 0, fAuto = 0, fMkl = 1, fMix = 1, fOut = 1;
    bool fActive = false;
    double fEnv = 1, fGr = 0;
};

} // namespace nullassistedcomp
