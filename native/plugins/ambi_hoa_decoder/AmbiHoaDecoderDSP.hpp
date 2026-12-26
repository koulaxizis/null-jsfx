/*
 * NULL JSFX - Ambi HOA Decoder, framework-independent DSP core
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Port of DATA/Effects/null_jsfx/ambi_hoa_decoder.jsfx, computed in double in the EEL2 order:
 * Ambisonics of order 1, 2 or 3 (AmbiX: ACN order, SN3D, 16 channels) decoded to the twelve bed
 * pins of Surround Panner (L R C LFE Ls Rs Lrs Rrs Ltf Rtf Ltr Rtr) and, for 9.1.6, Ltm Rtm Lw
 * Rw (the VST3 9.1.6 order), by AllRAD as Ambi Decoder: virtual speakers on a Fibonacci lattice
 * and its mirror image
 * (64 at Order 1, 240 at Order 2 and 3) sampling the field (Basic or max-rE weights of the
 * order), each panned to the real speakers by Surround Panner's VBAP (above 45 degrees, at
 * Order 2 and 3, the tops share the power more and more evenly), the matrix scaled so a plane
 * wave gives a power of 1 on average; the LFE is W through a 120 Hz Linkwitz-Riley low-pass.
 * No latency.
 */

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace nullhd {

class AmbiHoaDecoder {
public:
    static constexpr int kCh = 16;
    static constexpr int kMaxNV = 240;

    // @init
    void setSampleRate(double sr)
    {
        fSr = sr;
        fZ1 = fZ2 = fW1 = fW2 = 0.0;
    }

    // @slider, update(), from the sliders s (the JSFX's doubles)
    void setParams(const double* s)
    {
        fOrder = int(std::fmax(1.0, std::fmin(3.0, std::floor(s[0] + 0.5))));
        fHch = (fOrder + 1) * (fOrder + 1);
        fLay = int(std::fmax(0.0, std::fmin(5.0, std::floor(s[1] + 0.5))));
        fMaxRe = s[2] >= 0.5;
        fCen = s[3] / 100;
        const double outg = std::pow(10.0, s[5] / 20);
        fLfe = s[4] > -60 ? std::pow(10.0, s[4] / 20) * outg : 0.0;
        fNV = fOrder == 1 ? 64 : 240;
        lattice(fNV);
        // the order weights (2l + 1) g_l
        const double re = fOrder == 1 ? 1 / std::sqrt(3.0) : fOrder == 2 ? std::sqrt(3.0 / 5) : std::sqrt((3 + 2 * std::sqrt(6.0 / 5)) / 7);
        fCW[0] = 1;
        fCW[1] = 3 * (fMaxRe ? re : 1);
        fCW[2] = 5 * (fMaxRe ? (3 * re * re - 1) / 2 : 1);
        fCW[3] = 7 * (fMaxRe ? (5 * re * re * re - 3 * re) / 2 : 1);
        // AllRAD: each virtual speaker's sampling row, through its VBAP gains
        double shv[16];
        std::memset(fDM, 0, sizeof(fDM));
        for (int j = 0; j < fNV; ++j)
        {
            const double vx = fVP[j][0], vy = fVP[j][1], vz = fVP[j][2];
            point(-std::atan2(vy, vx) * (180 / M_PI), std::asin(vz) * (180 / M_PI));
            sh(vx, vy, vz, shv);
            for (int i = 0; i < kCh; ++i)
            {
                if (fTmp[i] > 0)
                {
                    const double vg = std::sqrt(fTmp[i]) / fNV;
                    for (int c = 0; c < fHch; ++c)
                    {
                        const int l = c < 1 ? 0 : c < 4 ? 1 : c < 9 ? 2 : 3;
                        fDM[i][c] += vg * fCW[l] * shv[c];
                    }
                }
            }
        }
        // the power of a plane wave, averaged over the virtual directions, made 1
        double e = 0;
        for (int j = 0; j < fNV; ++j)
        {
            sh(fVP[j][0], fVP[j][1], fVP[j][2], shv);
            for (int i = 0; i < kCh; ++i)
            {
                double vg = fDM[i][0] * shv[0];
                for (int c = 1; c < fHch; ++c)
                    vg += fDM[i][c] * shv[c];
                e += vg * vg;
            }
        }
        const double nrm = e > 0 ? outg / std::sqrt(e / fNV) : 0.0;
        for (int i = 0; i < kCh; ++i)
            for (int c = 0; c < 16; ++c)
                fDM[i][c] *= nrm;
        // the LFE low-pass
        const double k = std::tan(M_PI * (std::min(120.0, 0.45 * fSr) / fSr));
        const double n = 1 / (1 + std::sqrt(2.0) * k + k * k);
        fB0 = k * k * n; fB1 = 2 * fB0; fB2 = fB0;
        fA1 = 2 * (k * k - 1) * n;
        fA2 = (1 - std::sqrt(2.0) * k + k * k) * n;
    }

    template <typename T>
    void process(const T* const* in, T* const* out, uint32_t frames)
    {
        double x[16], o[kCh];
        for (uint32_t s = 0; s < frames; ++s)
        {
            for (int c = 0; c < 16; ++c)
                x[c] = in[c][s];
            for (int i = 0; i < kCh; ++i)
            {
                if (i == 3)
                    continue;
                double v = fDM[i][0] * x[0];
                for (int c = 1; c < fHch; ++c)
                    v += fDM[i][c] * x[c];
                o[i] = v;
            }
            o[3] = lowpass(x[0]) * fLfe;
            for (int i = 0; i < kCh; ++i)
                out[i][s] = static_cast<T>(o[i]);
        }
    }

    // for the interface
    int layout() const { return fLay; }
    int order() const { return fOrder; }
    bool maxRe() const { return fMaxRe; }
    // the gain of pin i for W (the omni part)
    double gainW(int i) const { return fDM[i][0]; }

private:
    // nv points of a Fibonacci lattice: nv / 2 and their mirror images left-right
    void lattice(int nv)
    {
        const int h = nv / 2;
        for (int k = 0; k < h; ++k)
        {
            const double vz = 1 - (2 * k + 1) / double(h);
            const double vr = std::sqrt(1 - vz * vz);
            const double vf = k * M_PI * (3 - std::sqrt(5.0));
            fVP[k][0] = vr * std::cos(vf);
            fVP[k][1] = vr * std::sin(vf);
            fVP[k][2] = vz;
            fVP[k + h][0] = fVP[k][0];
            fVP[k + h][1] = -fVP[k][1];
            fVP[k + h][2] = vz;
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

    // VBAP of the point at azimuth a (deg) on the ring of n speakers in fSpk (sorted by
    // azimuth), added as power x w into the gains at dst (Surround Panner's sp_vbap)
    void vbap(double a, int n, double* dst, double w) const
    {
        int i = n - 1;
        for (int k = 0; k < n; ++k)
            if (fSpk[k][0] <= a)
                i = k;
        if (a < fSpk[0][0])
            i = n - 1;
        int j = i + 1;
        if (j >= n)
            j = 0;
        double a1 = fSpk[i][0];
        double a2 = fSpk[j][0];
        double x = a - a1;
        if (x < 0)
            x += 360;
        double d = a2 - a1;
        if (d <= 0)
            d += 360;
        a2 = d * (M_PI / 180);
        x *= M_PI / 180;
        d = std::sin(a2);
        const double g1 = (std::cos(x) * std::sin(a2) - std::sin(x) * std::cos(a2)) / d;
        const double g2 = std::sin(x) / d;
        d = g1 * g1 + g2 * g2;
        if (d > 0)
        {
            dst[int(fSpk[i][1])] += w * g1 * (g1 / d);
            dst[int(fSpk[j][1])] += w * g2 * (g2 / d);
        }
    }

    // the ring of the layout's ear level (with or without C) or of the tops; returns its size
    int ring(bool top, bool withc)
    {
        static const double kTop[4][2] = { { -135, 10 }, { -45, 8 }, { 45, 9 }, { 135, 11 } };
        static const double kTop6[6][2] = { { -135, 10 }, { -90, 12 }, { -45, 8 }, { 45, 9 }, { 90, 13 }, { 135, 11 } };
        static const double kSt[2][2] = { { -30, 0 }, { 30, 1 } };
        static const double kQuad[4][2] = { { -135, 4 }, { -45, 0 }, { 45, 1 }, { 135, 5 } };
        static const double k51c[5][2] = { { -110, 4 }, { -30, 0 }, { 0, 2 }, { 30, 1 }, { 110, 5 } };
        static const double k51[4][2] = { { -110, 4 }, { -30, 0 }, { 30, 1 }, { 110, 5 } };
        static const double k71c[7][2] = { { -150, 6 }, { -90, 4 }, { -30, 0 }, { 0, 2 }, { 30, 1 }, { 90, 5 }, { 150, 7 } };
        static const double k71[6][2] = { { -150, 6 }, { -90, 4 }, { -30, 0 }, { 30, 1 }, { 90, 5 }, { 150, 7 } };
        static const double k91c[9][2] = { { -150, 6 }, { -90, 4 }, { -60, 14 }, { -30, 0 }, { 0, 2 }, { 30, 1 }, { 60, 15 }, { 90, 5 }, { 150, 7 } };
        static const double k91[8][2] = { { -150, 6 }, { -90, 4 }, { -60, 14 }, { -30, 0 }, { 30, 1 }, { 60, 15 }, { 90, 5 }, { 150, 7 } };
        const double (*src)[2];
        int n;
        if (top) { src = fLay == 5 ? kTop6 : kTop; n = fLay == 5 ? 6 : 4; }
        else if (fLay == 0) { src = kSt; n = 2; }
        else if (fLay == 1) { src = kQuad; n = 4; }
        else if (fLay == 2) { src = withc ? k51c : k51; n = withc ? 5 : 4; }
        else if (fLay == 5) { src = withc ? k91c : k91; n = withc ? 9 : 8; }
        else { src = withc ? k71c : k71; n = withc ? 7 : 6; }
        std::memcpy(fSpk, src, sizeof(double) * 2 * size_t(n));
        return n;
    }

    // the power gains (into fTmp) of a virtual speaker at azimuth a, elevation e (degrees)
    void point(double a, double e)
    {
        std::memset(fTmp, 0, sizeof(fTmp));
        a = a - std::floor((a + 180) / 360) * 360;
        // Stereo: the back folds onto the front, and beyond L or R stays on L or R
        if (fLay == 0)
        {
            if (a > 90)
                a = 180 - a;
            if (a < -90)
                a = -180 - a;
            a = std::max(-30.0, std::min(30.0, a));
        }
        double c = fLay >= 4 && e > 0 ? std::cos(e * (M_PI / 180)) : 1.0;
        c *= c;
        const bool hasc = fLay >= 2;
        int n;
        if (hasc && fCen > 0)
        {
            n = ring(false, true);
            vbap(a, n, fTmp, c * fCen);
        }
        if (!hasc || fCen < 1)
        {
            n = ring(false, false);
            vbap(a, n, fTmp, c * (hasc ? 1 - fCen : 1));
        }
        if (fLay >= 4 && e > 0)
        {
            // above 45 degrees the tops share the power more and more evenly (not at Order 1)
            double z = fOrder > 1 && e > 45 ? (e - 45) / 45 : 0;
            z *= z;
            n = ring(true, false);
            vbap(a, n, fTmp, (1 - c) * (1 - z));
            if (z > 0)
                for (int k = 0; k < n; ++k)
                    fTmp[int(fSpk[k][1])] += (1 - c) * (z / n);
        }
    }

    // Linkwitz-Riley 120 Hz low-pass for the LFE: two Butterworth biquads
    double lowpass(double x)
    {
        double y = fB0 * x + fZ1;
        fZ1 = fB1 * x - fA1 * y + fZ2;
        fZ2 = fB2 * x - fA2 * y;
        x = y;
        y = fB0 * x + fW1;
        fW1 = fB1 * x - fA1 * y + fW2;
        fW2 = fB2 * x - fA2 * y;
        return y;
    }

    double fVP[kMaxNV][3] {};
    double fDM[kCh][16] {};
    double fTmp[kCh] {};
    double fSpk[9][2] {};
    double fCW[4] {};
    double fSr = 48000.0, fCen = 1.0, fLfe = 0.0;
    double fB0 = 0.0, fB1 = 0.0, fB2 = 0.0, fA1 = 0.0, fA2 = 0.0;
    double fZ1 = 0.0, fZ2 = 0.0, fW1 = 0.0, fW2 = 0.0;
    int fLay = 4, fOrder = 3, fHch = 16, fNV = 240;
    bool fMaxRe = true;
};

} // namespace nullhd
