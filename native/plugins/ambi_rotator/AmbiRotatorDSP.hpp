/*
 * NULL JSFX - Ambi Rotator, framework-independent DSP core
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Port of DATA/Effects/null_jsfx/ambi_rotator.jsfx, computed in double in the EEL2 order: a
 * first-order Ambisonics field (AmbiX, or FuMa when Input Format says so) mirrored, then turned
 * by Roll, Pitch and Yaw (positive Yaw turns the scene to the right), and written as AmbiX or
 * FuMa. The 4x4 matrix glides over about 20 ms. Head tracking (off by default): the Yaw, Pitch
 * and Roll CC of a tracker turn the scene against the head after the sliders, read at the start
 * of each block (the JSFX's @block) and taken every 32 samples (a count of samples). No latency.
 */

#pragma once

#include <cmath>
#include <cstdint>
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
        fCnt = 0;
        fBy = fBp = fBr = 0;
        fTy = fTp = fTr = 0;
        fYm = fPm = fRm = 64;
        fYl = fPl = fRl = 0;
        fCy = fCp = fCr = 0;
    }

    // the head-tracking sliders (8 to 14 of the JSFX), before setParams as the JSFX's update()
    void setTracking(double track, double ch, double ycc, double pcc, double rcc, double res, double inv)
    {
        fTrack = track >= 0.5;
        fTch = int(std::floor(ch + 0.5));
        fYcc = int(std::floor(ycc + 0.5));
        fPcc = int(std::floor(pcc + 0.5));
        fRcc = int(std::floor(rcc + 0.5));
        fHres = res >= 0.5;
        fInv = int(std::floor(inv + 0.5));
    }

    // @block: one MIDI message (the tracker's CC on Tracking Channel; the plugin passes it on)
    void midi(uint8_t b0, uint8_t b1, uint8_t b2)
    {
        if ((b0 & 0xF0) != 0xB0 || !(fTch == 0 || (b0 & 15) == fTch - 1))
            return;
        if (b1 == fYcc) fYm = b2; else if (b1 == fYcc + 32) fYl = b2;
        if (b1 == fPcc) fPm = b2; else if (b1 == fPcc + 32) fPl = b2;
        if (b1 == fRcc) fRm = b2; else if (b1 == fRcc + 32) fRl = b2;
    }

    // the rest of @block, after the MIDI: the head's pose, Centre (when centreSet), the target
    void blockStart(bool centreSet)
    {
        const double hy = angle(fYm, fYl, 180), hp = angle(fPm, fPl, 90), hr = angle(fRm, fRl, 180);
        if (centreSet)
        {
            fCy = hy;
            fCp = hp;
            fCr = hr;
        }
        fTy = fTrack ? (fInv >= 1 ? -1 : 1) * (hy - fCy) : 0;
        fTp = fTrack ? (fInv == 3 ? -1 : 1) * (hp - fCp) : 0;
        fTr = fTrack ? (fInv >= 2 ? -1 : 1) * (hr - fCr) : 0;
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
        fMx = mirror == 2.0 ? -1.0 : 1.0;
        fMy = mirror == 1.0 ? -1.0 : 1.0;
        fMz = mirror == 3.0 ? -1.0 : 1.0;
        fFin = inFmt >= 0.5;
        fFout = outFmt >= 0.5;
        fOutg = outg;
        fill(fBy, fBp, fBr);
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
            // every 32 samples: a new pose of the head gives a new target, which the matrix glides to
            if (fCnt == 0 && (fTy != fBy || fTp != fBp || fTr != fBr))
            {
                fBy = fTy;
                fBp = fTp;
                fBr = fTr;
                fill(fBy, fBp, fBr);
            }
            fCnt += 1;
            if (fCnt >= 32)
                fCnt = 0;
            const double i0 = in[0][n], i1 = in[1][n], i2 = in[2][n], i3 = in[3][n];
            for (int k = 0; k < 16; ++k)
                fSM[k] = fTM[k] + (fSM[k] - fTM[k]) * fSmC;
            for (int c = 0; c < 4; ++c)
                out[c][n] = static_cast<T>(fSM[c * 4] * i0 + fSM[c * 4 + 1] * i1 + fSM[c * 4 + 2] * i2 + fSM[c * 4 + 3] * i3);
        }
    }

    // the rotation of a direction (x front, y left, z up), row by row, for the interface
    double r[3][3] {};
    // the head's pose the matrix was built for, for the interface
    double builtYaw() const { return fBy; }
    double builtPitch() const { return fBp; }
    double builtRoll() const { return fBr; }

private:
    // the target matrix from the rotation r, turned against the head's pose (degrees)
    void fill(double hy, double hp, double hr)
    {
        double q[3][3];
        std::memcpy(q, r, sizeof(q));
        if (hy != 0 || hp != 0 || hr != 0)
        {
            const double cy = std::cos(-hy * (M_PI / 180)), sy = std::sin(-hy * (M_PI / 180));
            const double cp = std::cos(hp * (M_PI / 180)), sp = std::sin(hp * (M_PI / 180));
            const double cr = std::cos(hr * (M_PI / 180)), sr = std::sin(hr * (M_PI / 180));
            const double h[3][3] = { { cy * cp, cy * sp * sr - sy * cr, -cy * sp * cr - sy * sr },
                                     { sy * cp, sy * sp * sr + cy * cr, -sy * sp * cr + cy * sr },
                                     { sp, -cp * sr, cp * cr } };
            // H^T R
            for (int i = 0; i < 3; ++i)
                for (int j = 0; j < 3; ++j)
                    q[i][j] = h[0][i] * r[0][j] + h[1][i] * r[1][j] + h[2][i] * r[2][j];
        }
        const int ix = fFin ? 1 : 3, iy = fFin ? 2 : 1, iz = fFin ? 3 : 2;
        const int ox = fFout ? 1 : 3, oy = fFout ? 2 : 1, oz = fFout ? 3 : 2;
        const double outg = fOutg, mx = fMx, my = fMy, mz = fMz;
        std::memset(fTM, 0, sizeof(fTM));
        fTM[0] = (fFin ? std::sqrt(2.0) : 1.0) * (fFout ? std::sqrt(0.5) : 1.0) * outg;
        fTM[ox * 4 + ix] = q[0][0] * mx * outg; fTM[ox * 4 + iy] = q[0][1] * my * outg; fTM[ox * 4 + iz] = q[0][2] * mz * outg;
        fTM[oy * 4 + ix] = q[1][0] * mx * outg; fTM[oy * 4 + iy] = q[1][1] * my * outg; fTM[oy * 4 + iz] = q[1][2] * mz * outg;
        fTM[oz * 4 + ix] = q[2][0] * mx * outg; fTM[oz * 4 + iy] = q[2][1] * my * outg; fTM[oz * 4 + iz] = q[2][2] * mz * outg;
    }

    double angle(int msb, int lsb, double half) const
    {
        return fHres ? (msb * 128 + (lsb - 8192)) / 8192.0 * half : (msb - 64) / 64.0 * half;
    }

    double fOutg = 1.0, fMx = 1.0, fMy = 1.0, fMz = 1.0;
    double fBy = 0, fBp = 0, fBr = 0, fTy = 0, fTp = 0, fTr = 0, fCy = 0, fCp = 0, fCr = 0;
    int fCnt = 0, fTch = 0, fYcc = 16, fPcc = 17, fRcc = 18, fInv = 0;
    int fYm = 64, fPm = 64, fRm = 64, fYl = 0, fPl = 0, fRl = 0;
    bool fTrack = false, fHres = true;

    double fSr = 48000.0, fSmC = 0.0;
    double fTM[16] {}, fSM[16] {};
    bool fFin = false, fFout = false, fInit = false;
};

} // namespace nullar
