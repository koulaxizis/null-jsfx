/*
 * NULL JSFX - Feedback Finder, framework-independent DSP core
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Port of DATA/Effects/null_jsfx/feedback_finder.jsfx in double. Every hop (N/4 samples) the last
 * N samples of the input (about 5.9 Hz per bin) get a Hann window and an FFT; each bin's level is
 * set against the mean of its 1/3-octave neighbourhood (prominence). Local maxima that stand
 * Threshold dB above it, within Range dB of the loudest bin between the limits, are hits; hits
 * join tracks (one bin apart), strongest prominence first, and a full table never drops a track
 * hit in the same frame (near feedback a frame has more hits than the 32 tracks); a track seen
 * in at least max(2 frames, 30 %) of the Memory window rings. The list holds up to 8 rings with the nearest ISO 1/3-octave band and a PEQ cut
 * (Q 9, -3 dB, -6 dB from 15 dB of prominence). Latch keeps what rang until Clear. The audio
 * passes through untouched (Output Mute silences it, Output Listen plays the analysed input
 * through a band-pass at ring 1), exactly as in the JSFX. The FFT is a plain
 * radix-2 one: the JSFX's EEL2 fft computes the same transform. EEL2's fuzzy == (1e-5) is kept
 * where the JSFX compares two values for equality.
 */

#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace nullff {

static constexpr int kMaxN = 32768;
static constexpr int kRing = 65536;
static constexpr int kTracks = 32;
static constexpr int kHist = 512;
static constexpr int kList = 8;
static constexpr int kHits = kMaxN / 4 + 16; // a frame's hits: local maxima, at most one bin in two (N/4)

static const double kIso[31] = { 20, 25, 31.5, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000,
                                 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000, 20000 };

// nearest ISO 1/3-octave band of f (by octaves; the lower one on a tie)
inline double isoBand(double f) noexcept
{
    double b = kIso[0], bd = std::fabs(std::log(f / b));
    for (int i = 1; i < 31; ++i)
    {
        const double d = std::fabs(std::log(f / kIso[i]));
        if (d < bd)
        {
            bd = d;
            b = kIso[i];
        }
    }
    return b;
}

// one listed ring
struct Ring {
    float freq = 0, band = 0, cut = 0, persistence = 0, prominence = 0, growth = 0;
    bool live = false;
};

// what the interface draws; written by the audio thread, read by the UI
struct View {
    float spec[kMaxN / 2 + 1] = {}, mean[kMaxN / 2 + 1] = {};
    Ring list[kList];
    std::atomic<int> count { 0 };
    std::atomic<int> n { 8192 };
    std::atomic<int> frames { 0 };
    std::atomic<int> clears { 0 }; // Clear pressed: the interface tells the host it is Off again
    std::atomic<float> sampleRate { 48000.0f };
    std::atomic<float> df { 5.859375f }; // Hz per bin
};

class FeedbackFinder {
public:
    FeedbackFinder()
        : fRing(kRing), fWin(kMaxN), fRe(kMaxN), fIm(kMaxN), fTwR(kMaxN / 2), fTwI(kMaxN / 2), fDb(kMaxN / 2 + 1),
          fCs(kMaxN / 2 + 2), fSpec(kMaxN / 2 + 1), fHHit(kTracks * kHist), fHDb(kTracks * kHist),
          fHPr(kTracks * kHist), fHF(kTracks * kHist), fCk(kHits), fCp(kHits)
    {
    }

    void setView(View* v) noexcept { fView = v; }

    // @init
    void setSampleRate(double sr) noexcept
    {
        fSr = sr;
        fN = sr > 132300 ? 32768 : sr > 66150 ? 16384 : 8192;
        fNb = fN / 2 + 1;
        fHop = fN / 4;
        fDf = sr / fN;
        fNorm = 16.0 / (double(fN) * fN);
        fRc = std::exp(-fHop / (sr * 0.3));
        fT2 = std::max(3.0, std::floor(2.0 * sr / fHop + 0.5));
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
        fWp = 0;
        fHc = 0;
        fHp = 0;
        fMem = -1;
        fLon = false;
        fX1 = fX2 = fY1 = fY2 = 0.0;
        fB0 = fA1 = fA2 = 0.0;
        clear();
        if (fView)
        {
            std::fill(std::begin(fView->spec), std::end(fView->spec), 0.0f);
            std::fill(std::begin(fView->mean), std::end(fView->mean), 0.0f);
            fView->n.store(fN, std::memory_order_relaxed);
            fView->df.store(float(fDf), std::memory_order_relaxed);
            fView->sampleRate.store(float(sr), std::memory_order_relaxed);
        }
    }

    // @slider
    void setParams(double low, double high, double threshold, double range, int memory, int input, int output) noexcept
    {
        fLo = low;
        fHi = std::max(low, high);
        fThr = threshold;
        fRng = range;
        fMode = std::max(0, std::min(3, memory));
        if (fMode != fMem)
        {
            if (fMode != 3)
                for (int t = 0; t < kTracks; ++t)
                    fTLat[t] = 0;
            fMem = fMode;
        }
        fWinN = std::min(double(kHist - 1), std::floor((fMode == 0 ? 2.0 : fMode == 2 ? 10.0 : 5.0) * fSr / fHop + 0.5));
        fIn = input;
        fOut = output;
    }

    // Clear: everything found, forgotten
    void clear() noexcept
    {
        for (int t = 0; t < kTracks; ++t)
        {
            fTOn[t] = 0;
            trackClear(t);
        }
        fFc = 0;
        fLn = 0;
        if (fView)
            fView->count.store(0, std::memory_order_relaxed);
    }

    // @sample for a block
    void process(const float* inL, const float* inR, float* outL, float* outR, uint32_t frames) noexcept
    {
        for (uint32_t i = 0; i < frames; ++i)
        {
            const double l = inL[i], r = inR[i];
            const double x = fIn == 1 ? l : fIn == 2 ? r : (l + r) * 0.5;
            fRing[fWp] = x;
            fWp += 1;
            if (fWp >= kRing)
                fWp = 0;
            fHc += 1;
            if (fHc >= fHop)
            {
                fHc = 0;
                frame();
            }
            if (fOut == 1)
            {
                outL[i] = 0.0f;
                outR[i] = 0.0f;
            }
            else if (fOut == 2)
            {
                const double y = fLon ? fB0 * (x - fX2) - (fA1 * fY1 + fA2 * fY2) : 0.0;
                fX2 = fX1;
                fX1 = x;
                fY2 = fY1;
                fY1 = y;
                outL[i] = float(y);
                outR[i] = float(y);
            }
            else
            {
                outL[i] = inL[i];
                outR[i] = inR[i];
            }
        }
    }

    // the list, for the tests
    int count() const noexcept { return fLn; }
    double listFreq(int i) const noexcept { return fLf[i]; }
    double listBand(int i) const noexcept { return fLb[i]; }
    double listCut(int i) const noexcept { return fLc[i]; }
    double listPersistence(int i) const noexcept { return fLp[i]; }
    double listProminence(int i) const noexcept { return fLr[i]; }
    double listGrowth(int i) const noexcept { return fLg[i]; }
    bool listLive(int i) const noexcept { return fLl[i] != 0.0; }

private:
    static bool eq(double a, double b) noexcept { return std::fabs(a - b) < 0.00001; } // EEL2 ==

    void trackClear(int s) noexcept
    {
        std::fill(fHHit.begin() + s * kHist, fHHit.begin() + (s + 1) * kHist, 0.0);
        std::fill(fHDb.begin() + s * kHist, fHDb.begin() + (s + 1) * kHist, 0.0);
        std::fill(fHPr.begin() + s * kHist, fHPr.begin() + (s + 1) * kHist, 0.0);
        std::fill(fHF.begin() + s * kHist, fHF.begin() + (s + 1) * kHist, 0.0);
        fTCnt[s] = 0;
        fTLat[s] = 0;
        fTOk[s] = 0;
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

    void frame() noexcept
    {
        // the spectrum of the last N samples
        int p = fWp - fN;
        if (p < 0)
            p += kRing;
        for (int i = 0; i < fN; ++i)
        {
            fRe[i] = fRing[p] * fWin[i];
            fIm[i] = 0.0;
            p += 1;
            if (p >= kRing)
                p = 0;
        }
        fft();
        fCs[0] = 0.0;
        for (int k = 0; k < fNb; ++k)
        {
            const double pw = (fRe[k] * fRe[k] + fIm[k] * fIm[k]) * fNorm;
            fDb[k] = 10.0 * std::log10(pw + 1e-20);
            fCs[k + 1] = fCs[k] + fDb[k];
            const double s = fSpec[k];
            fSpec[k] = pw > s ? pw : s * fRc + pw * (1.0 - fRc);
        }
        fFc += 1;

        // the loudest bin between the limits
        const int k0 = int(std::max(0.0, std::ceil(fLo / fDf)));
        const int k1 = int(std::min(double(fNb - 1), std::floor(fHi / fDf)));
        double mx = -1000.0;
        for (int k = k0; k <= k1; ++k)
            if (fDb[k] > mx)
                mx = fDb[k];

        // hits: local maxima loud enough and prominent enough
        int nc = 0;
        for (int k = std::max(1, k0); k <= std::min(fNb - 2, k1); ++k)
        {
            if (!(fDb[k] > fDb[k - 1] && fDb[k] >= fDb[k + 1] && fDb[k] >= mx - fRng))
                continue;
            const double pr = prom(k);
            if (!(pr >= fThr) || nc >= kHits)
                continue;
            fCk[nc] = k;
            fCp[nc] = pr;
            ++nc;
        }
        // strongest prominence first (insertion sort; equal ones stay in bin order)
        for (int i = 1; i < nc; ++i)
        {
            const int k = fCk[i];
            const double pr = fCp[i];
            int j = i - 1;
            while (j >= 0 && fCp[j] < pr)
            {
                fCk[j + 1] = fCk[j];
                fCp[j + 1] = fCp[j];
                --j;
            }
            fCk[j + 1] = k;
            fCp[j + 1] = pr;
        }
        // each hit joins its track or starts one; a full table drops the track with the fewest
        // hits that is neither latched nor hit in this frame, so a weaker hit never pushes out a
        // stronger one
        int tnew[kTracks] = {};
        for (int ci = 0; ci < nc; ++ci)
        {
            const int k = fCk[ci];
            int best = -1;
            double bd = 2.0;
            for (int t = 0; t < kTracks; ++t)
                if (fTOn[t])
                {
                    const double d = std::fabs(double(fTBin[t] - k));
                    if (d < bd)
                    {
                        bd = d;
                        best = t;
                    }
                }
            if (best < 0)
            {
                // a free track, else the one with the fewest hits that is not latched or hit now
                for (int t = 0; best < 0 && t < kTracks; ++t)
                    if (!fTOn[t])
                        best = t;
                if (best < 0)
                {
                    double w = 1000000.0;
                    for (int t = 0; t < kTracks; ++t)
                        if (!fTLat[t] && !tnew[t] && fTCnt[t] < w)
                        {
                            w = fTCnt[t];
                            best = t;
                        }
                }
                if (best >= 0)
                {
                    trackClear(best);
                    fTOn[best] = 1;
                    fTBin[best] = k;
                }
            }
            if (best >= 0)
                tnew[best] = 1;
        }

        // each track's frame: hit, level, prominence and frequency at its centre bin
        for (int t = 0; t < kTracks; ++t)
        {
            if (!fTOn[t])
                continue;
            const int c = fTBin[t];
            const double a = fDb[c - 1], b = fDb[c], cc = fDb[c + 1];
            const double den = a - 2.0 * b + cc;
            const double off = den < 0.0 ? std::max(-1.0, std::min(1.0, 0.5 * (a - cc) / den)) : 0.0;
            const int i = t * kHist + fHp;
            fHHit[i] = tnew[t];
            fHDb[i] = b;
            fHPr[i] = prom(c);
            fHF[i] = (c + off) * fDf;
        }

        // the window: persistence, mean prominence, frequency of the loudest frame, growth
        const double wn = std::min(fWinN, fFc);
        const double need = std::max(2.0, 0.3 * fWinN);
        for (int t = 0; t < kTracks; ++t)
        {
            fTOk[t] = 0;
            if (!fTOn[t])
                continue;
            double cnt = 0, ps = 0, bdb = -1000.0, bf = 0, n2 = 0, st = 0, sy = 0, sty = 0, stt = 0;
            for (int j = 0; j < int(wn); ++j)
            {
                int e = fHp - j;
                if (e < 0)
                    e += kHist;
                const int i = t * kHist + e;
                if (fHHit[i] != 0.0)
                {
                    cnt += 1;
                    ps += fHPr[i];
                    if (fHDb[i] > bdb)
                    {
                        bdb = fHDb[i];
                        bf = fHF[i];
                    }
                    if (j < fT2)
                    {
                        n2 += 1;
                        st += j;
                        sy += fHDb[i];
                        sty += j * fHDb[i];
                        stt += double(j) * j;
                    }
                }
            }
            fTCnt[t] = cnt;
            if (cnt >= need)
            {
                fTOk[t] = 1;
                fTLat[t] = fMode == 3 ? 1 : 0;
                fDF[t] = bf;
                fDP[t] = cnt / wn;
                fDR[t] = ps / cnt;
                const double d = n2 * stt - st * st;
                fDG[t] = n2 > 2 && d > 0 ? -(n2 * sty - st * sy) / d * fSr / fHop : 0.0;
            }
            else if (cnt == 0 && !fTLat[t])
                fTOn[t] = 0;
        }
        fHp += 1;
        if (fHp >= kHist)
            fHp = 0;

        // the list: ringing first, then persistence, then prominence; none within 3 bins of one before
        int ord[kTracks];
        int m = 0;
        for (int t = 0; t < kTracks; ++t)
            if (fTOn[t] && (fTOk[t] || fTLat[t]))
                ord[m++] = t;
        for (int i = 0; i < m; ++i)
            for (int j = i + 1; j < m; ++j)
            {
                const int a = ord[i], b = ord[j];
                if (fTOk[b] > fTOk[a] || (fTOk[b] == fTOk[a] && (fDP[b] > fDP[a] || (eq(fDP[b], fDP[a]) && fDR[b] > fDR[a]))))
                {
                    ord[i] = b;
                    ord[j] = a;
                }
            }
        fLn = 0;
        for (int i = 0; i < m; ++i)
        {
            const int t = ord[i];
            bool ok = fLn < kList;
            for (int q = 0; q < fLn; ++q)
                if (std::abs(fLk[q] - fTBin[t]) <= 3)
                    ok = false;
            if (!ok)
                continue;
            fLf[fLn] = fDF[t];
            fLb[fLn] = isoBand(std::max(1.0, fDF[t]));
            fLc[fLn] = fDR[t] >= 15.0 ? -6.0 : -3.0;
            fLp[fLn] = fDP[t];
            fLr[fLn] = fDR[t];
            fLg[fLn] = fDG[t];
            fLl[fLn] = fTOk[t];
            fLk[fLn] = fTBin[t];
            fLn += 1;
        }

        // Listen: a band-pass (RBJ, 0 dB at its centre) at ring 1, Q 9
        fLon = fLn > 0;
        if (fLon)
        {
            const double w = 2.0 * 3.141592653589793 * std::min(fLf[0], 0.45 * fSr) / fSr;
            const double a = std::sin(w) / 18.0;
            fB0 = a / (1.0 + a);
            fA1 = (-2.0 * std::cos(w)) / (1.0 + a);
            fA2 = (1.0 - a) / (1.0 + a);
        }
        publish();
    }

    void publish() noexcept
    {
        if (!fView)
            return;
        for (int k = 0; k < fNb; ++k)
        {
            const int h = std::max(3, int(std::floor(k * 0.12246204830937)));
            const int a = std::max(0, k - h), b = std::min(fNb - 1, k + h);
            fView->spec[k] = float(fSpec[k]);
            fView->mean[k] = float((fCs[b + 1] - fCs[a]) / (b - a + 1));
        }
        for (int i = 0; i < fLn; ++i)
        {
            Ring& r = fView->list[i];
            r.freq = float(fLf[i]);
            r.band = float(fLb[i]);
            r.cut = float(fLc[i]);
            r.persistence = float(fLp[i]);
            r.prominence = float(fLr[i]);
            r.growth = float(fLg[i]);
            r.live = fLl[i] != 0.0;
        }
        fView->count.store(fLn, std::memory_order_release);
        fView->frames.fetch_add(1, std::memory_order_relaxed);
    }

    View* fView = nullptr;
    std::vector<double> fRing, fWin, fRe, fIm, fTwR, fTwI, fDb, fCs, fSpec, fHHit, fHDb, fHPr, fHF;
    std::vector<int> fCk;    // this frame's hits: bin, strongest first
    std::vector<double> fCp; // this frame's hits: prominence (dB)
    int fTOn[kTracks] = {}, fTBin[kTracks] = {}, fTLat[kTracks] = {}, fTOk[kTracks] = {};
    double fTCnt[kTracks] = {}, fDF[kTracks] = {}, fDP[kTracks] = {}, fDR[kTracks] = {}, fDG[kTracks] = {};
    double fLf[kList] = {}, fLb[kList] = {}, fLc[kList] = {}, fLp[kList] = {}, fLr[kList] = {}, fLg[kList] = {}, fLl[kList] = {};
    int fLk[kList] = {};
    double fSr = 48000.0, fDf = 5.859375, fNorm = 0.0, fRc = 0.0, fT2 = 47.0, fLo = 80.0, fHi = 12000.0, fThr = 10.0,
           fRng = 30.0, fWinN = 117.0, fFc = 0.0;
    double fB0 = 0.0, fA1 = 0.0, fA2 = 0.0, fX1 = 0.0, fX2 = 0.0, fY1 = 0.0, fY2 = 0.0;
    int fN = 8192, fNb = 4097, fHop = 2048, fWp = 0, fHc = 0, fHp = 0, fMode = 3, fMem = -1, fIn = 0, fOut = 0, fLn = 0;
    bool fLon = false;
};

} // namespace nullff
