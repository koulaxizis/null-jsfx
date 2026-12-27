/*
 * NULL JSFX - Ambi HOA Encoder, framework-independent DSP core
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Port of DATA/Effects/null_jsfx/ambi_hoa_encoder.jsfx, computed in double in the EEL2 order: a
 * mono or stereo input encoded into Ambisonics of order 1, 2 or 3 on 16 channels, AmbiX (ACN
 * order, SN3D), at an azimuth (negative to the left) and elevation; the channels above the order
 * are silent. Stereo places the inputs Width apart; Spread scales degree l by (1 - Spread)^l and
 * keeps the N3D energy of a plane wave at (order + 1)^2. The gains glide over about 20 ms.
 */

#pragma once

#include <algorithm>
#include <cmath>
#include <cstring>

namespace nullhe {

class AmbiHoaEncoder {
public:
    // @init
    void setSampleRate(double sr)
    {
        fSr = sr;
        std::memset(fGL, 0, sizeof(fGL));
        std::memset(fGR, 0, sizeof(fGR));
        std::memset(fSL, 0, sizeof(fSL));
        std::memset(fSR, 0, sizeof(fSR));
        fInit = false;
    }

    // @slider, from the sliders s (the JSFX's doubles)
    void setParams(const double* s)
    {
        fOrder = std::max(1.0, std::min(3.0, std::floor(s[0] + 0.5)));
        fStereo = s[1] >= 0.5;
        fSpread = s[5] / 100.0;
        fOut = std::pow(10.0, s[6] / 20.0);
        if (fStereo)
        {
            gains(s[2] - s[4] / 2.0, s[3], fGL);
            gains(s[2] + s[4] / 2.0, s[3], fGR);
        }
        else
        {
            gains(s[2], s[3], fGL);
            for (int k = 0; k < 16; ++k)
                fGL[k] *= 0.5;
            std::memcpy(fGR, fGL, sizeof(fGL));
        }
        // the first @slider: no glide
        if (!fInit)
        {
            std::memcpy(fSL, fGL, sizeof(fGL));
            std::memcpy(fSR, fGR, sizeof(fGR));
            fInit = true;
        }
        fSmC = std::exp(-1.0 / (0.02 * (fSr / 3.0)));
    }

    void processSample(double inL, double inR, double* out)
    {
        for (int k = 0; k < 16; ++k)
        {
            fSL[k] = fGL[k] + (fSL[k] - fGL[k]) * fSmC;
            fSR[k] = fGR[k] + (fSR[k] - fGR[k]) * fSmC;
        }
        for (int k = 0; k < 16; ++k)
            out[k] = inL * fSL[k] + inR * fSR[k];
    }

    int order() const { return int(fOrder); }
    bool stereo() const { return fStereo; }
    double spread() const { return fSpread; }
    // the target gain of the left (or only) input and the right one into channel k
    double gainL(int k) const { return fGL[k]; }
    double gainR(int k) const { return fGR[k]; }

private:
    void gains(double a, double e, double* dst) const
    {
        const double t = -a * (M_PI / 180);
        const double p = e * (M_PI / 180);
        const double d = 1 - fSpread;
        const double d2 = d * d;
        const double d3 = d2 * d;
        double en = 1 + 3 * d * d;
        if (fOrder >= 2)
            en += 5 * d2 * d2;
        if (fOrder >= 3)
            en += 7 * d3 * d3;
        const double n = std::sqrt((fOrder + 1) * ((fOrder + 1) / en)) * fOut;
        std::memset(dst, 0, 16 * sizeof(double));
        dst[0] = n;
        dst[1] = n * d * std::sin(t) * std::cos(p);
        dst[2] = n * d * std::sin(p);
        dst[3] = n * d * std::cos(t) * std::cos(p);
        const double x = std::cos(t) * std::cos(p);
        const double y = std::sin(t) * std::cos(p);
        const double z = std::sin(p);
        if (fOrder >= 2)
        {
            dst[4] = n * d2 * std::sqrt(3.0) * x * y;
            dst[5] = n * d2 * std::sqrt(3.0) * y * z;
            dst[6] = n * d2 * 0.5 * (3 * z * z - 1);
            dst[7] = n * d2 * std::sqrt(3.0) * x * z;
            dst[8] = n * d2 * (std::sqrt(3.0) / 2) * (x * x - y * y);
        }
        if (fOrder >= 3)
        {
            dst[9] = n * d3 * std::sqrt(5.0 / 8) * y * (3 * x * x - y * y);
            dst[10] = n * d3 * std::sqrt(15.0) * x * y * z;
            dst[11] = n * d3 * std::sqrt(3.0 / 8) * y * (5 * z * z - 1);
            dst[12] = n * d3 * 0.5 * z * (5 * z * z - 3);
            dst[13] = n * d3 * std::sqrt(3.0 / 8) * x * (5 * z * z - 1);
            dst[14] = n * d3 * (std::sqrt(15.0) / 2) * z * (x * x - y * y);
            dst[15] = n * d3 * std::sqrt(5.0 / 8) * x * (x * x - 3 * y * y);
        }
    }

    double fSr = 48000.0, fOrder = 3.0, fSpread = 0.0, fOut = 1.0, fSmC = 0.0;
    double fGL[16] {}, fGR[16] {}, fSL[16] {}, fSR[16] {};
    bool fStereo = true, fInit = false;
};

} // namespace nullhe
