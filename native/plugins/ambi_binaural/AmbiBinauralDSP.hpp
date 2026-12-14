/*
 * NULL JSFX - Ambi Binaural, framework-independent DSP core
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Port of DATA/Effects/null_jsfx/ambi_binaural.jsfx, computed in double in the EEL2 order: first-
 * order Ambisonics (AmbiX: ACN order W Y Z X, SN3D) decoded to eight virtual speakers on the
 * corners of a cube (the sampling decoder, Basic or max-rE, the feeds of a plane wave summing to
 * W), each placed around the head by Binaural Panner's spherical-head model at 1 m (its Source,
 * shared), plus Binaural Panner's six early reflections fed with the speakers' sum. No latency.
 */

#pragma once

#include "../binaural_panner/BinauralPannerDSP.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace nullab {

static constexpr int kSpeakers = 8;
// the cube: the upper four, then the lower four (azimuth negative to the left, elevation up)
static constexpr double kCubeEl = 35.26438968;
static const double kAz[kSpeakers] = { -45.0, 45.0, -135.0, 135.0, -45.0, 45.0, -135.0, 135.0 };
static const double kEl[kSpeakers] = { kCubeEl, kCubeEl, kCubeEl, kCubeEl, -kCubeEl, -kCubeEl, -kCubeEl, -kCubeEl };

class AmbiBinaural {
public:
    AmbiBinaural() : fBuf(size_t(kSpeakers) * nullbp::kBL) {}

    // @init (the reflection buffer: 30 ms, allocated here, never in process)
    void setSampleRate(double sr)
    {
        fSr = sr;
        std::fill(fBuf.begin(), fBuf.end(), 0.0);
        fRL = int(std::ceil(0.03 * sr)) + 2;
        fRef.assign(size_t(fRL), 0.0);
        fPos = fRpos = 0;
        fSk = 1.0 - std::exp(-1.0 / (0.02 * sr));
        static const double kT[6] = { 2.9, 5.3, 8.1, 11.6, 15.2, 19.7 };
        for (int i = 0; i < 6; ++i)
            fRd[i] = int(std::floor(kT[i] / 1000.0 * sr));
        fRlpC = 1.0 - std::exp(-2.0 * M_PI * (std::min(5000.0, 0.45 * sr) / sr));
        fRlpL = fRlpR = 0.0;
        for (nullbp::Source& s : fV)
            s.clear();
        fFirst = true;
    }

    // @slider (the sliders as the JSFX holds them)
    void setParams(double decoder, double headCm, double roomPct, double outDb)
    {
        fMaxRe = decoder >= 0.5;
        const double g1 = fMaxRe ? 1.0 / std::sqrt(3.0) : 1.0;
        const double hrad = headCm / 200.0;
        const double beta = 2.0 * (343.0 / hrad);
        fRoom = roomPct / 100.0;
        fOut = std::pow(10.0, outDb / 20.0);
        for (int i = 0; i < kSpeakers; ++i)
        {
            const double t = -kAz[i] * (M_PI / 180.0);
            const double p = kEl[i] * (M_PI / 180.0);
            fD[i][0] = 1.0 / kSpeakers;
            fD[i][1] = 3.0 * g1 * std::sin(t) * (std::cos(p) / kSpeakers);
            fD[i][2] = 3.0 * g1 * (std::sin(p) / kSpeakers);
            fD[i][3] = 3.0 * g1 * std::cos(t) * (std::cos(p) / kSpeakers);
        }
        for (int i = 0; i < kSpeakers; ++i)
            fV[i].setup(kAz[i], kEl[i], 1.0, hrad, beta, fSr);
        // a new head size glides from where the ears are; the very first one starts there
        if (fFirst)
        {
            for (nullbp::Source& s : fV)
                s.snap();
            fFirst = false;
        }
    }

    bool maxRe() const { return fMaxRe; }

    template <typename T>
    void process(const T* const* in, T* outL, T* outR, uint32_t frames)
    {
        static const double kG[6] = { 0.62, -0.55, 0.47, -0.41, 0.34, -0.28 };
        static const double kL[6] = { 1.0, 0.35, 0.8, 0.6, 1.0, 0.2 };
        static const double kR[6] = { 0.35, 1.0, 0.6, 0.8, 0.2, 1.0 };
        for (uint32_t n = 0; n < frames; ++n)
        {
            const double w = in[0][n], y = in[1][n], z = in[2][n], x = in[3][n];
            double xm = 0.0, oL = 0.0, oR = 0.0;
            for (int i = 0; i < kSpeakers; ++i)
            {
                const double f = fD[i][0] * w + fD[i][1] * y + fD[i][2] * z + fD[i][3] * x;
                xm += fV[i].run(fBuf.data() + size_t(i) * nullbp::kBL, fPos, f, fSk);
            }
            for (int i = 0; i < kSpeakers; ++i)
            {
                oL += fV[i].yl;
                oR += fV[i].yr;
            }
            if (++fPos >= nullbp::kBL)
                fPos = 0;

            // early reflections of the omni part: the speakers' sum, which is W through their filters
            fRef[size_t(fRpos)] = xm;
            if (fRoom > 0.0)
            {
                double rl = 0.0, rr = 0.0;
                for (int i = 0; i < 6; ++i)
                {
                    int q = fRpos - fRd[i];
                    if (q < 0)
                        q += fRL;
                    const double v = fRef[size_t(q)] * kG[i];
                    rl += v * kL[i];
                    rr += v * kR[i];
                }
                fRlpL += fRlpC * (rl - fRlpL);
                fRlpR += fRlpC * (rr - fRlpR);
                oL += fRlpL * fRoom * 0.5;
                oR += fRlpR * fRoom * 0.5;
            }
            if (++fRpos >= fRL)
                fRpos = 0;

            outL[n] = static_cast<T>(oL * fOut);
            outR[n] = static_cast<T>(oR * fOut);
        }
    }

private:
    std::vector<double> fBuf, fRef;
    nullbp::Source fV[kSpeakers];
    double fD[kSpeakers][4] {};
    double fSr = 48000.0, fSk = 0.0, fRlpC = 0.0, fRlpL = 0.0, fRlpR = 0.0, fRoom = 0.2, fOut = 1.0;
    int fPos = 0, fRpos = 0, fRL = 1, fRd[6] = {};
    bool fMaxRe = true, fFirst = true;
};

} // namespace nullab
