/*
 * NULL JSFX - the Learn analysis that every Assisted plugin shares (since 4.3)
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * tools/assisted_learn.eel in double, in the EEL2 order: 50 ms windows above -60 dBFS (level,
 * crest factor, energy shares below 200 Hz and above 5 kHz, YIN pitch on a copy decimated to at
 * most 12 kHz), onsets, then finish(): the relative gate (al_rel dB under the 90th percentile),
 * voicing, pitch and its spread, shares, consonants, sibilance, the spread of the high share and the
 * suggested source (the Source the plugin has when the signs conflict). The rule numbers come
 * from AssistedTargets.hpp (tools/assisted_targets.json, "detect"). All buffers are members.
 */

#pragma once

#include "AssistedTargets.hpp"

#include <algorithm>
#include <cmath>

namespace nullassisted {

class AssistedLearn {
public:
    static constexpr int kMaxWindows = 320;

    // the results of finish()
    double voiced = 0, f0 = 0, f0lo = 0, pspread = 0, low = 0, high = 0, crest = 0, onr = 0, cons = 0, sib = 0, hspread = 0;
    int src = 3;
    bool kept = false;

    void setup(double sr)
    {
        fSr = sr;
        fDec = std::max(1.0, std::ceil(sr / 12000));
        fFsd = sr / fDec;
        double w = 2 * M_PI * (std::min(0.4 * fFsd, 0.45 * sr) / sr);
        double al = std::sin(w) / (2 * 0.7071067811865476), cs = std::cos(w);
        fDb0 = (1 - cs) / 2 / (1 + al); fDb1 = (1 - cs) / (1 + al); fDb2 = fDb0;
        fDa1 = -2 * (cs / (1 + al)); fDa2 = (1 - al) / (1 + al);
        w = 2 * M_PI * (std::min(200.0, 0.45 * sr) / sr);
        al = std::sin(w) / (2 * 0.7071067811865476); cs = std::cos(w);
        fLb0 = (1 - cs) / 2 / (1 + al); fLb1 = (1 - cs) / (1 + al); fLb2 = fLb0;
        fLa1 = -2 * (cs / (1 + al)); fLa2 = (1 - al) / (1 + al);
        w = 2 * M_PI * (std::min(5000.0, 0.45 * sr) / sr);
        al = std::sin(w) / (2 * 0.7071067811865476); cs = std::cos(w);
        fHb0 = (1 + cs) / 2 / (1 + al); fHb1 = -(1 + cs) / (1 + al); fHb2 = fHb0;
        fHa1 = -2 * (cs / (1 + al)); fHa2 = (1 - al) / (1 + al);
        fEf = 1 - std::exp(-1 / (0.005 * sr));
        fEs = 1 - std::exp(-1 / (0.1 * sr));
    }

    void start()
    {
        fWin = std::floor(0.05 * fSr);
        fNw = 0;
        fWn = fWp = fWpk = fWm = fWl = fWh = 0;
        fBn = 0; fPh = 0;
        fZ1 = fZ2 = fZ3 = fZ4 = fZ5 = fZ6 = fZ7 = fZ8 = 0;
        fFf = fFs = 0;
        fT = 0; fLast = -1; fOns = 0;
    }

    void sample(double l, double r)
    {
        const double m = (l + r) * 0.5;
        fWp += (l * l + r * r) * 0.5;
        fWpk = std::max(fWpk, std::max(std::fabs(l), std::fabs(r)));
        fWm += m * m;
        double y = fLb0 * m + fZ1;
        fZ1 = fLb1 * m - fLa1 * y + fZ2;
        fZ2 = fLb2 * m - fLa2 * y;
        fWl += y * y;
        y = fHb0 * m + fZ3;
        fZ3 = fHb1 * m - fHa1 * y + fZ4;
        fZ4 = fHb2 * m - fHa2 * y;
        fWh += y * y;
        y = fDb0 * m + fZ5;
        fZ5 = fDb1 * m - fDa1 * y + fZ6;
        fZ6 = fDb2 * m - fDa2 * y;
        double x = y;
        y = fDb0 * x + fZ7;
        fZ7 = fDb1 * x - fDa1 * y + fZ8;
        fZ8 = fDb2 * x - fDa2 * y;
        fPh += 1;
        if (fPh >= fDec)
        {
            fPh = 0;
            if (fBn < 1024)
            {
                fBuf[int(fBn)] = y;
                fBn += 1;
            }
        }
        x = std::max(std::fabs(l), std::fabs(r));
        fFf += (x - fFf) * fEf;
        fFs += (x - fFs) * fEs;
        if (fFf > 0.003 && fFf > 2 * fFs && (fLast < 0 || fT - fLast >= 0.05 * fSr))
        {
            fOns += 1;
            fLast = fT;
        }
        fT += 1;
        fWn += 1;
        if (fWn >= fWin)
            window();
    }

    // the windows kept so far (above -60 dBFS), their levels (dBFS RMS) and crest factors (dB)
    int windows() const { return fNw; }
    const double* levels() const { return fLv; }
    const double* crests() const { return fCr; }
    // (wave C) the share of each kept window's energy above 5 kHz, its pitch (Hz, 0 = none), and
    // the window length in samples
    const double* highs() const { return fHi; }
    const double* pitches() const { return fF0; }
    double windowLength() const { return fWin; }
    // (wave C) the onsets counted since start()
    double onsets() const { return fOns; }

    // the relative gate of n window levels (dB): kLearnRel under their 90th percentile, -60 at least
    double relGate(const double* a, int n)
    {
        std::fill(fHist, fHist + 800, 0.0);
        for (int i = 0; i < n; ++i)
            fHist[std::max(0, std::min(799, int(std::floor((a[i] + 80) * 10))))] += 1;
        return n > 0 ? std::max(-60.0, pct(0.9, n) - kLearnRel) : -60.0;
    }

    // user: the Source the plugin has, kept when the signs conflict
    void finish(int user)
    {
        const double g = relGate(fLv, fNw);
        double k = 0, v = 0;
        low = high = crest = cons = 0;
        std::fill(fHist, fHist + 800, 0.0);
        for (int i = 0; i < fNw; ++i)
        {
            if (fLv[i] >= g)
            {
                k += 1;
                low += fLo[i];
                high += fHi[i];
                crest += fCr[i];
                if (fF0[i] > 0)
                {
                    v += 1;
                    fHist[std::max(0, std::min(799, int(std::floor(120 * (std::log(fF0[i] / 30) / std::log(2.0))))))] += 1;
                }
                else if (fHi[i] >= kLearnConsHigh)
                    cons += 1;
            }
        }
        voiced = k > 0 ? v / k : 0;
        cons = k > 0 ? cons / k : 0;
        const double mean = k > 0 ? high / k : 0;
        low = k > 0 ? low / k : 0;
        high = mean;
        crest = k > 0 ? crest / k : 0;
        onr = fNw > 0 ? fOns / (fNw * 0.05) : 0;
        f0 = f0lo = pspread = 0;
        if (v > 0)
        {
            double lo = (pct(0.1, v) + 80) * 10 - 0.5;
            f0lo = 30 * std::pow(2.0, (lo + 0.5) / 120);
            lo = (pct(0.5, v) + 80) * 10 - 0.5;
            f0 = 30 * std::pow(2.0, (lo + 0.5) / 120);
            pspread = pct(0.9, v) - pct(0.1, v);
        }
        std::fill(fHist, fHist + 800, 0.0);
        for (int i = 0; i < fNw; ++i)
        {
            if (fLv[i] >= g)
            {
                const double sh = 10 * std::log10(std::max(fHi[i], 0.00000001));
                fHist[std::max(0, std::min(799, int(std::floor((sh + 80) * 10))))] += 1;
            }
        }
        sib = k > 0 && mean > 0 ? std::max(0.0, pct(0.95, k) - 10 * std::log10(mean)) : 0.0;
        hspread = k > 0 ? std::max(0.0, pct(0.9, k) - std::max(pct(0.1, k), kDetHighSpreadFloor)) : 0.0;
        // a lone kick: nearly all lows, many onsets, hardly a pitch, punchy (a bass line is smoother)
        const bool kick = low >= kDetKickLow && onr >= kDetKickOnsets && voiced <= kDetKickVoiced && crest >= kDetKickCrest;
        const bool dr = onr >= kDetDrumsOnsets
                && (crest >= kDetDrumsCrest || hspread >= kDetDrumsHighSpread || high >= kDetDrumsHigh)
                && (voiced <= kDetDrumsVoiced || pspread <= kDetDrumsSpread);
        // a voice: a pitch in the voice range, consonants that come and go, little low end
        const bool vo = f0 >= kDetVocalPitchLow && f0 <= kDetVocalPitchHigh && cons >= kDetVocalCons
                && hspread >= kDetVocalHighSpread && low <= kDetVocalLow
                && (voiced >= kDetVocalVoiced || (voiced >= kDetVocalVoicedCons && cons >= kDetVocalConsMany));
        const int f = kick ? 1
            : dr && vo ? -1
            : dr ? 1
            : low >= kDetBassLow && high <= kDetBassHigh && voiced >= kDetBassVoiced ? 2
            : vo ? 0
            : low >= kDetMixLow && high >= kDetMixHigh && voiced <= kDetMixVoiced && onr >= kDetMixOnsets ? 4
            : 3;
        // when the signs conflict, keep the Source the user set
        kept = f < 0;
        src = f < 0 ? user : f;
    }

private:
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

    double yin()
    {
        const double n = fBn;
        const double tmax = std::min(std::floor(fFsd / 40), std::floor(n / 2));
        const double tmin = std::max(2.0, std::floor(fFsd / 1000));
        const int w = int(n - tmax);
        int best = 0;
        if (tmax > tmin + 2)
        {
            double sum = 0;
            for (int t = 1; t <= int(tmax); ++t)
            {
                double s = 0;
                for (int j = 0; j < w; ++j)
                {
                    const double d = fBuf[j] - fBuf[j + t];
                    s += d * d;
                }
                sum += s;
                fDif[t] = sum > 0 ? s * (t / sum) : 1;
            }
            int found = 0;
            int t = int(tmin);
            for (int c = 0; c < int(tmax - 1 - tmin); ++c, ++t)
            {
                if (found == 0 && fDif[t] < kLearnYin)
                    found = 1;
                if (found == 1 && fDif[t + 1] >= fDif[t])
                {
                    best = t;
                    found = 2;
                }
            }
        }
        if (best > 0)
        {
            const double a = fDif[best - 1], b = fDif[best], c = fDif[best + 1];
            const double den = a - 2 * b + c;
            const double off = den > 0 ? 0.5 * ((a - c) / den) : 0;
            return fFsd / (best + off);
        }
        return 0;
    }

    void window()
    {
        if (fWp > 0.000001 * fWn && fNw < kMaxWindows)
        {
            const double r = std::sqrt(fWp / fWn);
            fLv[fNw] = 20 * std::log10(r);
            fCr[fNw] = 20 * std::log10(std::max(fWpk, r) / r);
            fLo[fNw] = fWm > 0 ? fWl / fWm : 0;
            fHi[fNw] = fWm > 0 ? fWh / fWm : 0;
            fF0[fNw] = fWm > 0 ? yin() : 0;
            fNw += 1;
        }
        fWn = fWp = fWpk = fWm = fWl = fWh = 0;
        fBn = 0;
    }

    double fSr = 48000, fDec = 4, fFsd = 12000;
    double fDb0 = 0, fDb1 = 0, fDb2 = 0, fDa1 = 0, fDa2 = 0;
    double fLb0 = 0, fLb1 = 0, fLb2 = 0, fLa1 = 0, fLa2 = 0;
    double fHb0 = 0, fHb1 = 0, fHb2 = 0, fHa1 = 0, fHa2 = 0;
    double fEf = 0, fEs = 0;
    double fWin = 2400, fWn = 0, fWp = 0, fWpk = 0, fWm = 0, fWl = 0, fWh = 0;
    double fBn = 0, fPh = 0;
    double fZ1 = 0, fZ2 = 0, fZ3 = 0, fZ4 = 0, fZ5 = 0, fZ6 = 0, fZ7 = 0, fZ8 = 0;
    double fFf = 0, fFs = 0, fT = 0, fLast = -1, fOns = 0;
    int fNw = 0;
    double fLv[kMaxWindows] = {}, fCr[kMaxWindows] = {}, fLo[kMaxWindows] = {}, fHi[kMaxWindows] = {}, fF0[kMaxWindows] = {};
    double fHist[800] = {};
    double fBuf[1024] = {};
    double fDif[513] = {};
};

} // namespace nullassisted
