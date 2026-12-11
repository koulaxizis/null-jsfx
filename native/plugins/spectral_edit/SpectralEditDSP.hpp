/*
 * NULL JSFX - Spectral Edit, framework-independent DSP core
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Port of DATA/Effects/null_jsfx/spectral_edit.jsfx, computed in double like EEL2 (FFTs with
 * EelFft.hpp, EEL2's fuzzy == and != at 1e-5): a list of edits {a..b s, lo..hi Hz, g dB} turns
 * rectangles of the spectrogram up or down (Hann 2048, hop 512, overlap-add divided by 1.5),
 * on frames that start where the item's sample index is a multiple of 512; every output sample
 * that four computed frames cover is the edited sound, every other sample the input 2047
 * samples late, bit for bit. The edits arrive from setState (Plugin.cpp) between blocks.
 */

#pragma once

#include "EelFft.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace nullspedit {

static constexpr int kN = 2048, kH = kN / 4, kNB = kN / 2 + 1, kMaxEdits = 256;

struct Edit {
    double a = 0, b = 0, lo = 0, hi = 0, g = 0;
};

// EEL2's == and != on numbers (|a - b| < 1e-5)
inline bool eelEq(double a, double b) noexcept { return std::fabs(a - b) < 0.00001; }

class EditProcessor {
public:
    EditProcessor()
        : fFft(2 * kN), fWin(kN), fInL(kN), fInR(kN), fOutL(kN), fOutR(kN), fDb(kNB), fLnf(kNB), fEd(kMaxEdits)
    {
    }

    static constexpr uint32_t latency() noexcept { return uint32_t(kN - 1); } // pdc_delay

    // @init (the edits stay, as in the JSFX)
    void setSampleRate(double sr)
    {
        fSr = sr;
        for (std::vector<double>* v : { &fInL, &fInR, &fOutL, &fOutR, &fDb })
            std::fill(v->begin(), v->end(), 0.0);
        for (int i = 0; i < kN; ++i)
            fWin[size_t(i)] = 0.5 - 0.5 * std::cos(2.0 * M_PI * i / kN);
        for (int i = 0; i < kNB; ++i)
            fLnf[size_t(i)] = std::log(std::max(1.0, i * sr / kN));
        fIp = fOp = 0;
        fTrk = false;
        fV = fRs = 0.0;
        fF0 = fF1 = fF2 = fF3 = fFull = false;
    }

    // @slider, v = slider1..slider7 as the JSFX holds them
    void setParams(const double* v)
    {
        fAmt = v[0] / 100.0;
        fOn = v[1] >= 0.5;
        fTb = v[2] >= 0.5;
        fRate = fTb ? 1.0 : std::max(0.01, v[5]);
        fSolo = std::floor(v[6] + 0.5);
        fPos = v[3];
        fOffs = v[4];
    }

    // the edit list (between blocks, on the audio thread)
    void setEdits(const Edit* e, int n)
    {
        fNe = std::max(0, std::min(kMaxEdits, n));
        std::copy(e, e + fNe, fEd.begin());
    }
    int numEdits() const noexcept { return fNe; }

    // @block: the transport (playing, position in seconds)
    void beginBlock(bool playing, double playPosition)
    {
        if (playing)
        {
            const double t = fTb ? playPosition : (playPosition - fPos) * fRate + fOffs;
            const double vx = std::floor(t * fSr / fRate + 0.5);
            if (!fTrk || std::fabs(vx - fV) > 1.0)
                restart(vx);
        }
        else
            fTrk = false;
    }

    bool tracking() const noexcept { return fTrk; }
    double nextIndex() const noexcept { return fV; }  // the item's sample index of the next input
    double restartIndex() const noexcept { return fRs; }
    double rate() const noexcept { return fRate; }

    template <typename T>
    void process(const T* inL, const T* inR, T* outL, T* outR, uint32_t frames)
    {
        for (uint32_t n = 0; n < frames; ++n)
            sample(inL[n], inR[n], outL[n], outR[n]);
    }

    // the input of the last sample, mono (the interface's spectrogram)
    double lastMono() const noexcept
    {
        const int k = (fIp + kN - 1) % kN;
        return (fInL[size_t(k)] + fInR[size_t(k)]) * 0.5;
    }

private:
    template <typename T>
    void sample(T inL, T inR, T& outL, T& outR)
    {
        fInL[size_t(fIp)] = inL;
        fInR[size_t(fIp)] = inR;
        if (++fIp >= kN)
            fIp = 0;
        const double dl = fInL[size_t(fIp)], dr = fInR[size_t(fIp)];
        if (fTrk)
        {
            fV += 1.0;
            if (eelEq(fV - std::floor(fV / kH) * kH, 0.0))
            {
                const double st = fV - kN, tc = (st + kN / 2) * fRate / fSr;
                fF3 = fF2;
                fF2 = fF1;
                fF1 = fF0;
                fF0 = st >= fRs && fOn && fNe > 0 && near(tc);
                if (fF0)
                {
                    gains(tc);
                    chan(fInL, fOutL);
                    chan(fInR, fOutR);
                }
                fFull = fF0 && fF1 && fF2 && fF3;
            }
        }
        else
            fFull = false;
        const double wl = fOutL[size_t(fOp)], wr = fOutR[size_t(fOp)];
        fOutL[size_t(fOp)] = 0.0;
        fOutR[size_t(fOp)] = 0.0;
        if (++fOp >= kN)
            fOp = 0;
        if (fFull)
        {
            outL = T(wl);
            outR = T(wr);
        }
        else if (fSolo != 0.0 && fOn)
        {
            outL = T(0);
            outR = T(0);
        }
        else
        {
            outL = T(dl);
            outR = T(dr);
        }
    }

    static double smooth(double x) noexcept { return x <= 0 ? 0 : x >= 1 ? 1 : x * x * (3 - 2 * x); }

    bool picked(int i, const Edit& e) const noexcept
    {
        return fSolo != 0.0 ? eelEq(i, fSolo - 1) : (!eelEq(e.g, 0.0) && fAmt > 0);
    }

    bool near(double tc) const noexcept
    {
        const double pad = kEdgeT + kN * fRate / fSr;
        bool on = false;
        for (int i = 0; i < fNe; ++i)
        {
            const Edit& e = fEd[size_t(i)];
            if (picked(i, e) && e.hi > e.lo && e.b > e.a && tc > e.a - pad && tc < e.b + pad)
                on = true;
        }
        return on;
    }

    void gains(double tc)
    {
        std::fill(fDb.begin(), fDb.end(), 0.0);
        const bool solo = fSolo != 0.0;
        for (int i = 0; i < fNe; ++i)
        {
            const Edit& e = fEd[size_t(i)];
            if (!((solo ? eelEq(i, fSolo - 1) : !eelEq(e.g, 0.0)) && e.hi > e.lo && e.b > e.a))
                continue;
            const double wt = smooth((tc - (e.a - kEdgeT)) / kEdgeT) * smooth(((e.b + kEdgeT) - tc) / kEdgeT);
            if (!(wt > 0))
                continue;
            const double lo = std::max(1.0, e.lo), hi = std::max(lo, e.hi);
            const double la = std::log(lo) - kLnE, lb = std::log(hi) + kLnE;
            const double k0 = std::max(0.0, std::floor(std::exp(la) * kN / fSr));
            const double k1 = std::min(double(kNB - 1), std::ceil(std::exp(lb) * kN / fSr));
            double k = k0;
            for (int c = int(k1 - k0 + 1); c > 0; --c)
            {
                const size_t kk = size_t(k);
                const double wf = smooth((fLnf[kk] - la) / kLnE) * smooth((lb - fLnf[kk]) / kLnE);
                if (solo)
                    fDb[kk] = wt * wf;
                else
                    fDb[kk] += e.g * fAmt * wt * wf;
                k += 1;
            }
        }
    }

    void chan(const std::vector<double>& in, std::vector<double>& out)
    {
        double* f = fFft.data();
        for (int i = 0; i < kN; ++i)
        {
            f[2 * i] = in[size_t((fIp + i) % kN)] * fWin[size_t(i)];
            f[2 * i + 1] = 0.0;
        }
        eelfft::fft(f, kN);
        eelfft::fftPermute(f, kN);
        const bool solo = fSolo != 0.0;
        for (int i = 0; i < kNB; ++i)
        {
            const double d = fDb[size_t(i)];
            if (solo || !eelEq(d, 0.0))
            {
                const double g = solo ? d : std::pow(10.0, d / 20.0);
                f[2 * i] *= g;
                f[2 * i + 1] *= g;
                if (i > 0 && i < kN / 2)
                {
                    f[2 * (kN - i)] *= g;
                    f[2 * (kN - i) + 1] *= g;
                }
            }
        }
        eelfft::fftIpermute(f, kN);
        eelfft::ifft(f, kN);
        for (int i = 0; i < kN; ++i)
            out[size_t((fOp + i) % kN)] += f[2 * i] * fWin[size_t(i)] / (kN * 1.5);
    }

    void restart(double v)
    {
        std::fill(fOutL.begin(), fOutL.end(), 0.0);
        std::fill(fOutR.begin(), fOutR.end(), 0.0);
        fF0 = fF1 = fF2 = fF3 = fFull = false;
        fV = v;
        fRs = v;
        fTrk = true;
    }

    static constexpr double kEdgeT = 0.01;
    const double kLnE = std::log(2.0) / 6.0;

    std::vector<double> fFft, fWin, fInL, fInR, fOutL, fOutR, fDb, fLnf;
    std::vector<Edit> fEd;
    int fNe = 0, fIp = 0, fOp = 0;
    double fSr = 48000.0, fAmt = 1.0, fRate = 1.0, fSolo = 0.0, fPos = 0.0, fOffs = 0.0;
    double fV = 0.0, fRs = 0.0;
    bool fOn = true, fTb = false, fTrk = false;
    bool fF0 = false, fF1 = false, fF2 = false, fF3 = false, fFull = false;
};

} // namespace nullspedit
