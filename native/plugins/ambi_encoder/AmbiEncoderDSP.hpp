/*
 * NULL JSFX - Ambi Encoder, framework-independent DSP core
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Port of DATA/Effects/null_jsfx/ambi_encoder.jsfx, computed in double in the EEL2 order: a mono
 * or stereo input encoded into first-order Ambisonics, AmbiX (ACN order W Y Z X, SN3D), at an
 * azimuth (negative to the left) and elevation; Stereo places the inputs Width apart; Spread
 * scales the directional part and keeps the N3D energy of a plane wave. The gains glide over
 * about 20 ms.
 */

#pragma once

#include <cmath>
#include <cstring>

namespace nullae {

class AmbiEncoder {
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

    // @slider (the sliders as the JSFX holds them)
    void setParams(double input, double az, double el, double width, double spreadPct, double outDb)
    {
        fStereo = input >= 0.5;
        fSpread = spreadPct / 100.0;
        fOut = std::pow(10.0, outDb / 20.0);
        if (fStereo)
        {
            gains(az - width / 2.0, el, fGL);
            gains(az + width / 2.0, el, fGR);
        }
        else
        {
            gains(az, el, fGL);
            for (int k = 0; k < 4; ++k)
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
        for (int k = 0; k < 4; ++k)
        {
            fSL[k] = fGL[k] + (fSL[k] - fGL[k]) * fSmC;
            fSR[k] = fGR[k] + (fSR[k] - fGR[k]) * fSmC;
        }
        for (int k = 0; k < 4; ++k)
            out[k] = inL * fSL[k] + inR * fSR[k];
    }

    bool stereo() const { return fStereo; }
    double spread() const { return fSpread; }
    // the target gain of the left (or only) input and the right one into channel k
    double gainL(int k) const { return fGL[k]; }
    double gainR(int k) const { return fGR[k]; }

private:
    void gains(double a, double e, double* dst) const
    {
        const double t = -a * (M_PI / 180.0);
        const double p = e * (M_PI / 180.0);
        const double d = 1.0 - fSpread;
        const double n = std::sqrt(4.0 / (1.0 + 3.0 * d * d)) * fOut;
        dst[0] = n;
        dst[1] = n * d * std::sin(t) * std::cos(p);
        dst[2] = n * d * std::sin(p);
        dst[3] = n * d * std::cos(t) * std::cos(p);
    }

    double fSr = 48000.0, fSpread = 0.0, fOut = 1.0, fSmC = 0.0;
    double fGL[4] {}, fGR[4] {}, fSL[4] {}, fSR[4] {};
    bool fStereo = true, fInit = false;
};

} // namespace nullae
