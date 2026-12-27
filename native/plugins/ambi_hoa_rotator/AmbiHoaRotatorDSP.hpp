/*
 * NULL JSFX - Ambi HOA Rotator, framework-independent DSP core
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Port of DATA/Effects/null_jsfx/ambi_hoa_rotator.jsfx, computed in double in the EEL2 order:
 * an Ambisonics field of order 1, 2 or 3 (AmbiX: ACN order, SN3D, 16 channels; N3D when a
 * format says so) mirrored, turned by Roll, Pitch and Yaw (Ambi Rotator's), then against the
 * head of a MIDI CC tracker. The matrix of each degree is the exact projection on the 24-point
 * spherical 7-design of Ambi HOA Binaural; it is built again every 32 samples (a count of
 * samples, so any block size gives the same) while a setting or the head moves, and glides
 * linearly between two builds. MIDI is read at the start of each block, as the JSFX's @block.
 * No latency.
 */

#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

namespace nullhr {

class AmbiHoaRotator {
public:
    AmbiHoaRotator() { design(); }

    // @init
    void setSampleRate(double)
    {
        std::memset(fTM, 0, sizeof(fTM));
        std::memset(fSM, 0, sizeof(fSM));
        std::memset(fInc, 0, sizeof(fInc));
        fInit = false;
        fDirty = false;
        fCnt = 0;
        fLeft = 0;
        fBy = fBp = fBr = 0;
        fTy = fTp = fTr = 0;
        fYm = fPm = fRm = 64;
        fYl = fPl = fRl = 0;
        fCy = fCp = fCr = 0;
    }

    // @slider, update(), from the sliders s (the JSFX's doubles)
    void setParams(const double* s)
    {
        fOrder = int(std::fmax(1.0, std::fmin(3.0, std::floor(s[0] + 0.5))));
        fYaw = s[1];
        fPitch = s[2];
        fRoll = s[3];
        fMx = s[4] == 2 ? -1 : 1;
        fMy = s[4] == 1 ? -1 : 1;
        fMz = s[4] == 3 ? -1 : 1;
        fFin = s[5] >= 0.5;
        fFout = s[6] >= 0.5;
        fOutg = std::pow(10.0, s[7] / 20);
        fTrack = s[8] >= 0.5;
        fTch = int(std::floor(s[9] + 0.5));
        fYcc = int(std::floor(s[10] + 0.5));
        fPcc = int(std::floor(s[11] + 0.5));
        fRcc = int(std::floor(s[12] + 0.5));
        fHres = s[13] >= 0.5;
        fInv = int(std::floor(s[14] + 0.5));
        // the first @slider and another order: the matrix at once; any other change glides
        if (!fInit || fOrder != fOrd)
        {
            fOrd = fOrder;
            build(fBy, fBp, fBr);
            std::memcpy(fSM, fTM, sizeof(fTM));
            fLeft = 0;
            fInit = true;
            fDirty = false;
        }
        else
            fDirty = true;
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
        fHy = angle(fYm, fYl, 180);
        fHp = angle(fPm, fPl, 90);
        fHr = angle(fRm, fRl, 180);
        if (centreSet)
        {
            fCy = fHy;
            fCp = fHp;
            fCr = fHr;
        }
        fTy = fTrack ? (fInv >= 1 ? -1 : 1) * (fHy - fCy) : 0;
        fTp = fTrack ? (fInv == 3 ? -1 : 1) * (fHp - fCp) : 0;
        fTr = fTrack ? (fInv >= 2 ? -1 : 1) * (fHr - fCr) : 0;
    }

    template <typename T>
    void process(const T* const* in, T* const* out, uint32_t frames)
    {
        double x[16], o[16];
        for (uint32_t n = 0; n < frames; ++n)
        {
            // every 32 samples: a new setting or pose builds the matrix again, to glide to
            if (fCnt == 0 && (fDirty || fTy != fBy || fTp != fBp || fTr != fBr))
            {
                fBy = fTy;
                fBp = fTp;
                fBr = fTr;
                fDirty = false;
                build(fBy, fBp, fBr);
                for (int k = 0; k < 256; ++k)
                    fInc[k] = (fTM[k] - fSM[k]) / 32;
                fLeft = 32;
            }
            if (fLeft > 0)
            {
                fLeft -= 1;
                if (fLeft > 0)
                    for (int k = 0; k < 256; ++k)
                        fSM[k] += fInc[k];
                else
                    std::memcpy(fSM, fTM, sizeof(fTM));
            }
            fCnt += 1;
            if (fCnt >= 32)
                fCnt = 0;
            for (int c = 0; c < 16; ++c)
            {
                x[c] = in[c][n];
                o[c] = 0;
            }
            for (int l = 0; l <= fOrder; ++l)
            {
                const int b = l * l, m = 2 * l + 1;
                for (int k = b; k < b + m; ++k)
                {
                    const int r = k * 16;
                    double s = fSM[r + b] * x[b];
                    for (int c = b + 1; c < b + m; ++c)
                        s += fSM[r + c] * x[c];
                    o[k] = s;
                }
            }
            for (int c = 0; c < 16; ++c)
                out[c][n] = static_cast<T>(o[c]);
        }
    }

    // for the interface: the pose the matrix was built for, the settings
    double builtYaw() const { return fBy; }
    double builtPitch() const { return fBp; }
    double builtRoll() const { return fBr; }
    bool tracking() const { return fTrack; }

private:
    // the 24 points of the 7-design: (a, b, c) permuted and signed, the rotations of the cube only
    void design()
    {
        static const double kTD[3] = { 0.86624681810782059138, 0.42251865376111152912, 0.26663540151670472033 };
        static const int kPP[6][4] = { { 0, 1, 2, 0 }, { 0, 2, 1, 1 }, { 1, 0, 2, 1 },
                                       { 1, 2, 0, 0 }, { 2, 0, 1, 0 }, { 2, 1, 0, 1 } };
        int i = 0;
        for (int k = 0; k < 6; ++k)
            for (int s = 0; s < 8; ++s)
            {
                const int q = (s >= 4) + (s % 4 >= 2) + (s % 2);
                if ((q + kPP[k][3]) % 2 != 0)
                    continue;
                fVX[i] = (s >= 4 ? -1 : 1) * kTD[kPP[k][0]];
                fVY[i] = (s % 4 >= 2 ? -1 : 1) * kTD[kPP[k][1]];
                fVZ[i] = (s % 2 ? -1 : 1) * kTD[kPP[k][2]];
                ++i;
            }
    }

    // the 16 SN3D harmonics (ACN order) of the unit vector x y z into dst
    static void sh(double x, double y, double z, double* dst)
    {
        dst[0] = 1;
        dst[1] = y;
        dst[2] = z;
        dst[3] = x;
        dst[4] = std::sqrt(3.0) * x * y;
        dst[5] = std::sqrt(3.0) * y * z;
        dst[6] = 0.5 * (3 * z * z - 1);
        dst[7] = std::sqrt(3.0) * x * z;
        dst[8] = std::sqrt(3.0) / 2 * (x * x - y * y);
        dst[9] = std::sqrt(5.0 / 8) * y * (3 * x * x - y * y);
        dst[10] = std::sqrt(15.0) * x * y * z;
        dst[11] = std::sqrt(3.0 / 8) * y * (5 * z * z - 1);
        dst[12] = 0.5 * z * (5 * z * z - 3);
        dst[13] = std::sqrt(3.0 / 8) * x * (5 * z * z - 1);
        dst[14] = std::sqrt(15.0) / 2 * z * (x * x - y * y);
        dst[15] = std::sqrt(5.0 / 8) * x * (x * x - 3 * y * y);
    }

    // Ambi Rotator's rotation of a direction for yaw, pitch, roll in degrees (row-major)
    static void rot(double yw, double pt, double rl, double* d)
    {
        const double cy = std::cos(-yw * (M_PI / 180)), sy = std::sin(-yw * (M_PI / 180));
        const double cp = std::cos(pt * (M_PI / 180)), sp = std::sin(pt * (M_PI / 180));
        const double cr = std::cos(rl * (M_PI / 180)), sr = std::sin(rl * (M_PI / 180));
        d[0] = cy * cp; d[1] = cy * sp * sr - sy * cr; d[2] = -cy * sp * cr - sy * sr;
        d[3] = sy * cp; d[4] = sy * sp * sr + cy * cr; d[5] = -sy * sp * cr + cy * sr;
        d[6] = sp; d[7] = -cp * sr; d[8] = cp * cr;
    }

    // the matrix for the settings and the head's pose (degrees) into fTM
    void build(double hy, double hp, double hr)
    {
        double R[9], A[9], H[9], B[9], sa[16], sb[16];
        rot(fYaw, fPitch, fRoll, R);
        for (int i = 0; i < 3; ++i)
        {
            A[i * 3] = R[i * 3] * fMx;
            A[i * 3 + 1] = R[i * 3 + 1] * fMy;
            A[i * 3 + 2] = R[i * 3 + 2] * fMz;
        }
        if (hy != 0 || hp != 0 || hr != 0)
        {
            rot(hy, hp, hr, H);
            for (int i = 0; i < 3; ++i)
                for (int j = 0; j < 3; ++j)
                    B[i * 3 + j] = H[i] * A[j] + H[3 + i] * A[3 + j] + H[6 + i] * A[6 + j];
            std::memcpy(A, B, sizeof(A));
        }
        std::memset(fTM, 0, sizeof(fTM));
        for (int i = 0; i < 24; ++i)
        {
            const double x = fVX[i], y = fVY[i], z = fVZ[i];
            sh(x, y, z, sa);
            sh(A[0] * x + A[3] * y + A[6] * z, A[1] * x + A[4] * y + A[7] * z,
               A[2] * x + A[5] * y + A[8] * z, sb);
            for (int l = 0; l <= fOrder; ++l)
            {
                const int b = l * l, m = 2 * l + 1;
                const double w = double(m) / 24;
                for (int k = b; k < b + m; ++k)
                    for (int c = b; c < b + m; ++c)
                        fTM[k * 16 + c] += w * sa[k] * sb[c];
            }
        }
        // the formats and the level
        for (int l = 0; l <= fOrder; ++l)
        {
            const int b = l * l, m = 2 * l + 1;
            const double w = (fFin ? 1 / std::sqrt(double(m)) : 1) * (fFout ? std::sqrt(double(m)) : 1) * fOutg;
            for (int k = b; k < b + m; ++k)
                for (int c = b; c < b + m; ++c)
                    fTM[k * 16 + c] *= w;
        }
    }

    double angle(int msb, int lsb, double half) const
    {
        return fHres ? (msb * 128 + (lsb - 8192)) / 8192.0 * half : (msb - 64) / 64.0 * half;
    }

    double fVX[24] {}, fVY[24] {}, fVZ[24] {};
    double fTM[256] {}, fSM[256] {}, fInc[256] {};
    double fYaw = 0, fPitch = 0, fRoll = 0, fOutg = 1, fMx = 1, fMy = 1, fMz = 1;
    double fBy = 0, fBp = 0, fBr = 0, fTy = 0, fTp = 0, fTr = 0;
    double fHy = 0, fHp = 0, fHr = 0, fCy = 0, fCp = 0, fCr = 0;
    int fOrder = 3, fOrd = 0, fCnt = 0, fLeft = 0;
    int fTch = 0, fYcc = 16, fPcc = 17, fRcc = 18, fInv = 0;
    int fYm = 64, fPm = 64, fRm = 64, fYl = 0, fPl = 0, fRl = 0;
    bool fFin = false, fFout = false, fTrack = false, fHres = true, fInit = false, fDirty = false;
};

} // namespace nullhr
