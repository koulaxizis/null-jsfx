/*
 * NULL JSFX - Ambi Decoder, framework-independent DSP core
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Port of DATA/Effects/null_jsfx/ambi_decoder.jsfx, computed in double in the EEL2 order: first-
 * order Ambisonics (AmbiX: ACN order W Y Z X, SN3D) decoded to the twelve bed pins of Surround
 * Panner (L R C LFE Ls Rs Lrs Rrs Ltf Rtf Ltr Rtr) for Stereo, Quad, 5.1, 7.1 or 7.1.4 by AllRAD:
 * 64 virtual speakers (a Fibonacci lattice of 32 and its mirror image left-right) sampling the
 * field (Basic or max-rE), each panned to the real speakers by Surround Panner's VBAP, the matrix
 * scaled so a plane wave gives a power of 1 on average; the LFE is W through a 120 Hz
 * Linkwitz-Riley low-pass. No latency.
 */

#pragma once

#include <algorithm>
#include <cmath>
#include <cstring>

namespace nullad {

class AmbiDecoder {
public:
    static constexpr int kCh = 12;
    static constexpr int kNV = 64;
    static constexpr int kHalf = 32; // kNV / 2

    AmbiDecoder()
    {
        // 32 points of a Fibonacci lattice and their mirror images left-right
        for (int k = 0; k < kHalf; ++k)
        {
            const double vz = 1.0 - (2 * k + 1) / double(kHalf);
            const double vr = std::sqrt(1.0 - vz * vz);
            const double vf = k * M_PI * (3.0 - std::sqrt(5.0));
            fVP[k][0] = vr * std::cos(vf);
            fVP[k][1] = vr * std::sin(vf);
            fVP[k][2] = vz;
            fVP[k + kHalf][0] = fVP[k][0];
            fVP[k + kHalf][1] = -fVP[k][1];
            fVP[k + kHalf][2] = vz;
        }
    }

    // @init
    void setSampleRate(double sr)
    {
        fSr = sr;
        fZ1 = fZ2 = fW1 = fW2 = 0.0;
    }

    // @slider (the sliders as the JSFX holds them)
    void setParams(double layout, double decoder, double centerPct, double lfeDb, double outDb)
    {
        fLay = int(layout);
        const double g1 = decoder >= 0.5 ? 1.0 / std::sqrt(3.0) : 1.0;
        fCen = centerPct / 100.0;
        const double outg = std::pow(10.0, outDb / 20.0);
        fLfe = lfeDb > -60.0 ? std::pow(10.0, lfeDb / 20.0) * outg : 0.0;
        // AllRAD: each virtual speaker's sampling row, through its VBAP gains
        std::memset(fDM, 0, sizeof(fDM));
        for (int j = 0; j < kNV; ++j)
        {
            const double vx = fVP[j][0], vy = fVP[j][1], vz = fVP[j][2];
            point(-std::atan2(vy, vx) * (180.0 / M_PI), std::asin(vz) * (180.0 / M_PI));
            for (int i = 0; i < kCh; ++i)
            {
                if (fTmp[i] > 0.0)
                {
                    const double vg = std::sqrt(fTmp[i]) / kNV;
                    fDM[i][0] += vg;
                    fDM[i][1] += vg * 3.0 * g1 * vy;
                    fDM[i][2] += vg * 3.0 * g1 * vz;
                    fDM[i][3] += vg * 3.0 * g1 * vx;
                }
            }
        }
        // the power of a plane wave, averaged over the virtual directions, made 1
        double e = 0.0;
        for (int j = 0; j < kNV; ++j)
        {
            const double vx = fVP[j][0], vy = fVP[j][1], vz = fVP[j][2];
            for (int i = 0; i < kCh; ++i)
            {
                const double vg = fDM[i][0] + fDM[i][1] * vy + fDM[i][2] * vz + fDM[i][3] * vx;
                e += vg * vg;
            }
        }
        const double nrm = e > 0.0 ? outg / std::sqrt(e / kNV) : 0.0;
        for (int i = 0; i < kCh; ++i)
            for (int c = 0; c < 4; ++c)
                fDM[i][c] *= nrm;
        // the LFE low-pass
        const double k = std::tan(M_PI * (std::min(120.0, 0.45 * fSr) / fSr));
        const double n = 1.0 / (1.0 + std::sqrt(2.0) * k + k * k);
        fB0 = k * k * n; fB1 = 2.0 * fB0; fB2 = fB0;
        fA1 = 2.0 * (k * k - 1.0) * n;
        fA2 = (1.0 - std::sqrt(2.0) * k + k * k) * n;
    }

    template <typename T>
    void process(const T* const* in, T* const* out, uint32_t frames)
    {
        for (uint32_t s = 0; s < frames; ++s)
        {
            const double w = in[0][s], y = in[1][s], z = in[2][s], x = in[3][s];
            double o[kCh];
            for (int i = 0; i < kCh; ++i)
                o[i] = fDM[i][0] * w + fDM[i][1] * y + fDM[i][2] * z + fDM[i][3] * x;
            o[3] = lowpass(w) * fLfe;
            for (int i = 0; i < kCh; ++i)
                out[i][s] = static_cast<T>(o[i]);
        }
    }

    // the target gain of pin i for W (the omni part), for the interface
    double gainW(int i) const { return fDM[i][0]; }

private:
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
        if (x < 0.0)
            x += 360.0;
        double d = a2 - a1;
        if (d <= 0.0)
            d += 360.0;
        a2 = d * (M_PI / 180.0);
        x *= M_PI / 180.0;
        d = std::sin(a2);
        const double g1 = (std::cos(x) * std::sin(a2) - std::sin(x) * std::cos(a2)) / d;
        const double g2 = std::sin(x) / d;
        d = g1 * g1 + g2 * g2;
        if (d > 0.0)
        {
            dst[int(fSpk[i][1])] += w * g1 * (g1 / d);
            dst[int(fSpk[j][1])] += w * g2 * (g2 / d);
        }
    }

    // the ring of the layout's ear level (with or without C) or of the tops; returns its size
    int ring(bool top, bool withc)
    {
        static const double kTop[4][2] = { { -135, 10 }, { -45, 8 }, { 45, 9 }, { 135, 11 } };
        static const double kSt[2][2] = { { -30, 0 }, { 30, 1 } };
        static const double kQuad[4][2] = { { -135, 4 }, { -45, 0 }, { 45, 1 }, { 135, 5 } };
        static const double k51c[5][2] = { { -110, 4 }, { -30, 0 }, { 0, 2 }, { 30, 1 }, { 110, 5 } };
        static const double k51[4][2] = { { -110, 4 }, { -30, 0 }, { 30, 1 }, { 110, 5 } };
        static const double k71c[7][2] = { { -150, 6 }, { -90, 4 }, { -30, 0 }, { 0, 2 }, { 30, 1 }, { 90, 5 }, { 150, 7 } };
        static const double k71[6][2] = { { -150, 6 }, { -90, 4 }, { -30, 0 }, { 30, 1 }, { 90, 5 }, { 150, 7 } };
        const double (*src)[2];
        int n;
        if (top) { src = kTop; n = 4; }
        else if (fLay == 0) { src = kSt; n = 2; }
        else if (fLay == 1) { src = kQuad; n = 4; }
        else if (fLay == 2) { src = withc ? k51c : k51; n = withc ? 5 : 4; }
        else { src = withc ? k71c : k71; n = withc ? 7 : 6; }
        std::memcpy(fSpk, src, sizeof(double) * 2 * size_t(n));
        return n;
    }

    // the power gains (into fTmp) of a virtual speaker at azimuth a, elevation e (degrees)
    void point(double a, double e)
    {
        std::memset(fTmp, 0, sizeof(fTmp));
        a = a - std::floor((a + 180.0) / 360.0) * 360.0;
        // Stereo: the back folds onto the front, and beyond L or R stays on L or R
        if (fLay == 0)
        {
            if (a > 90.0)
                a = 180.0 - a;
            if (a < -90.0)
                a = -180.0 - a;
            a = std::max(-30.0, std::min(30.0, a));
        }
        double c = fLay == 4 && e > 0.0 ? std::cos(e * (M_PI / 180.0)) : 1.0;
        c *= c;
        const bool hasc = fLay >= 2;
        int n;
        if (hasc && fCen > 0.0)
        {
            n = ring(false, true);
            vbap(a, n, fTmp, c * fCen);
        }
        if (!hasc || fCen < 1.0)
        {
            n = ring(false, false);
            vbap(a, n, fTmp, c * (hasc ? 1.0 - fCen : 1.0));
        }
        if (fLay == 4 && e > 0.0)
        {
            n = ring(true, false);
            vbap(a, n, fTmp, 1.0 - c);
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

    double fVP[kNV][3] {};
    double fDM[kCh][4] {};
    double fTmp[kCh] {};
    double fSpk[8][2] {};
    double fSr = 48000.0, fCen = 1.0, fLfe = 0.0;
    double fB0 = 0.0, fB1 = 0.0, fB2 = 0.0, fA1 = 0.0, fA2 = 0.0;
    double fZ1 = 0.0, fZ2 = 0.0, fW1 = 0.0, fW2 = 0.0;
    int fLay = 2;
};

} // namespace nullad
