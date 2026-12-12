/*
 * NULL JSFX - Ambi Mic, framework-independent DSP core
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Port of DATA/Effects/null_jsfx/ambi_mic.jsfx, computed in double in the EEL2 order: the four
 * capsules of a tetrahedral microphone (A-format, FLU FRD BLD BRU) into first-order Ambisonics
 * (AmbiX: ACN order W Y Z X, SN3D), for capsules (1 - p) + p cos(angle), the microphone upright,
 * upside down or endfire. The 4x4 matrix glides over about 20 ms. No latency.
 */

#pragma once

#include <cmath>
#include <cstring>

namespace nullam {

class AmbiMic {
public:
    // @init
    void setSampleRate(double sr)
    {
        fSr = sr;
        std::memset(fTM, 0, sizeof(fTM));
        std::memset(fSM, 0, sizeof(fSM));
        fInit = false;
    }

    // @slider (the sliders as the JSFX holds them)
    void setParams(double mount, double patternPct, double outDb)
    {
        const double outg = std::pow(10.0, outDb / 20.0);
        const double p = patternPct / 100.0;
        const double gw = outg / (4.0 * (1.0 - p));
        const double gd = outg * (std::sqrt(3.0) / (4.0 * p));
        // the signs of each capsule in the microphone's Y, Z and X, then the rows Y Z X per mount
        static const double kY[4] = { 1, -1, 1, -1 }, kZ[4] = { 1, -1, -1, 1 }, kX[4] = { 1, 1, -1, -1 };
        const double* ry = kY;
        const double* rz = kZ;
        const double* rx = kX;
        double sy = 1.0, sz = 1.0;
        if (mount == 1.0)
        {
            sy = -1.0;
            sz = -1.0;
        }
        else if (mount != 0.0)
        {
            rz = kX;
            sz = -1.0;
            rx = kZ;
        }
        for (int c = 0; c < 4; ++c)
        {
            fTM[c] = gw;
            fTM[4 + c] = sy * ry[c] * gd;
            fTM[8 + c] = sz * rz[c] * gd;
            fTM[12 + c] = rx[c] * gd;
        }
        // the first @slider: no glide
        if (!fInit)
        {
            std::memcpy(fSM, fTM, sizeof(fTM));
            fInit = true;
        }
        fSmC = std::exp(-1.0 / (0.02 * (fSr / 3.0)));
    }

    template <typename T>
    void process(const T* const* in, T* const* out, uint32_t frames)
    {
        for (uint32_t n = 0; n < frames; ++n)
        {
            const double i0 = in[0][n], i1 = in[1][n], i2 = in[2][n], i3 = in[3][n];
            for (int k = 0; k < 16; ++k)
                fSM[k] = fTM[k] + (fSM[k] - fTM[k]) * fSmC;
            for (int c = 0; c < 4; ++c)
                out[c][n] = static_cast<T>(fSM[c * 4] * i0 + fSM[c * 4 + 1] * i1 + fSM[c * 4 + 2] * i2 + fSM[c * 4 + 3] * i3);
        }
    }

private:
    double fSr = 48000.0, fSmC = 0.0;
    double fTM[16] {}, fSM[16] {};
    bool fInit = false;
};

} // namespace nullam
