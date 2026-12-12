/*
 * NULL JSFX - Ambi Rotator, framework-independent DSP core
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Port of DATA/Effects/null_jsfx/ambi_rotator.jsfx, computed in double in the EEL2 order: a
 * first-order Ambisonics field (AmbiX, or FuMa when Input Format says so) mirrored, then turned
 * by Roll, Pitch and Yaw (positive Yaw turns the scene to the right), and written as AmbiX or
 * FuMa. The 4x4 matrix glides over about 20 ms. No latency.
 */

#pragma once

#include <cmath>
#include <cstring>

namespace nullar {

class AmbiRotator {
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
    void setParams(double yaw, double pitch, double roll, double mirror, double inFmt, double outFmt, double outDb)
    {
        const double ay = -yaw * (M_PI / 180.0);
        const double ap = pitch * (M_PI / 180.0);
        const double ar = roll * (M_PI / 180.0);
        const double outg = std::pow(10.0, outDb / 20.0);
        const double cy = std::cos(ay), sy = std::sin(ay);
        const double cp = std::cos(ap), sp = std::sin(ap);
        const double cr = std::cos(ar), sr = std::sin(ar);
        r[0][0] = cy * cp; r[0][1] = cy * sp * sr - sy * cr; r[0][2] = -cy * sp * cr - sy * sr;
        r[1][0] = sy * cp; r[1][1] = sy * sp * sr + cy * cr; r[1][2] = -sy * sp * cr + cy * sr;
        r[2][0] = sp; r[2][1] = -cp * sr; r[2][2] = cp * cr;
        const double mx = mirror == 2.0 ? -1.0 : 1.0;
        const double my = mirror == 1.0 ? -1.0 : 1.0;
        const double mz = mirror == 3.0 ? -1.0 : 1.0;
        fFin = inFmt >= 0.5;
        fFout = outFmt >= 0.5;
        const int ix = fFin ? 1 : 3, iy = fFin ? 2 : 1, iz = fFin ? 3 : 2;
        const int ox = fFout ? 1 : 3, oy = fFout ? 2 : 1, oz = fFout ? 3 : 2;
        std::memset(fTM, 0, sizeof(fTM));
        fTM[0] = (fFin ? std::sqrt(2.0) : 1.0) * (fFout ? std::sqrt(0.5) : 1.0) * outg;
        fTM[ox * 4 + ix] = r[0][0] * mx * outg; fTM[ox * 4 + iy] = r[0][1] * my * outg; fTM[ox * 4 + iz] = r[0][2] * mz * outg;
        fTM[oy * 4 + ix] = r[1][0] * mx * outg; fTM[oy * 4 + iy] = r[1][1] * my * outg; fTM[oy * 4 + iz] = r[1][2] * mz * outg;
        fTM[oz * 4 + ix] = r[2][0] * mx * outg; fTM[oz * 4 + iy] = r[2][1] * my * outg; fTM[oz * 4 + iz] = r[2][2] * mz * outg;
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

    // the rotation of a direction (x front, y left, z up), row by row, for the interface
    double r[3][3] {};

private:
    double fSr = 48000.0, fSmC = 0.0;
    double fTM[16] {}, fSM[16] {};
    bool fFin = false, fFout = false, fInit = false;
};

} // namespace nullar
