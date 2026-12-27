/*
 * NULL JSFX - Ambi HOA Binaural, framework-independent DSP core
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Port of DATA/Effects/null_jsfx/ambi_hoa_binaural.jsfx, computed in double in the EEL2 order:
 * Ambisonics of order 1, 2 or 3 (AmbiX: ACN order, SN3D, 16 channels) decoded to virtual
 * speakers (Order 1: Ambi Binaural's cube of eight; 2 and 3: 24 on a spherical 7-design) with
 * the sampling decoder (Basic or max-rE), each placed around the head by Binaural Panner's
 * spherical-head model at 1 m (its Source, shared), plus Binaural Panner's six early
 * reflections fed with the speakers' sum. Head tracking: the Yaw, Pitch and Roll CC of a tracker
 * (7- or 14-bit) turn the field against the head; the decoder is rebuilt every 32 samples (a
 * count of samples, so any block size gives the same) and glides linearly between two builds.
 * MIDI is read at the start of each block, as the JSFX's @block. No latency.
 */

#pragma once

#include "../binaural_panner/BinauralPannerDSP.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace nullhb {

static constexpr int kMaxSpeakers = 24;

class AmbiHoaBinaural {
public:
    AmbiHoaBinaural() : fBuf(size_t(kMaxSpeakers) * nullbp::kBL) {}

    // @init, null_init() (the reflection buffer: 30 ms, allocated here, never in process)
    void setSampleRate(double sr)
    {
        fSr = sr;
        std::fill(fBuf.begin(), fBuf.end(), 0.0);
        fRL = int(std::ceil(0.03 * sr)) + 2;
        fRef.assign(size_t(fRL), 0.0);
        fPos = fRpos = 0;
        fSk = 1 - std::exp(-1 / (0.02 * sr));
        static const double kT[6] = { 2.9, 5.3, 8.1, 11.6, 15.2, 19.7 };
        for (int i = 0; i < 6; ++i)
            fRd[i] = int(std::floor(kT[i] / 1000 * sr));
        fRlpC = 1 - std::exp(-2 * M_PI * (std::min(5000.0, 0.45 * sr) / sr));
        fRlpL = fRlpR = 0;
        std::memset(fVX, 0, sizeof(fVX));
        std::memset(fVY, 0, sizeof(fVY));
        std::memset(fVZ, 0, sizeof(fVZ));
        std::memset(fVA, 0, sizeof(fVA));
        std::memset(fVE, 0, sizeof(fVE));
        std::memset(fCW, 0, sizeof(fCW));
        std::memset(fTM, 0, sizeof(fTM));
        std::memset(fSM, 0, sizeof(fSM));
        std::memset(fInc, 0, sizeof(fInc));
        fOrd = 0;
        fCnt = 0;
        fLeft = 0;
        fBy = fBp = fBr = 0;
        fYm = fPm = fRm = 64;
        fYl = fPl = fRl = 0;
        fCy = fCp = fCr = 0;
        fTy = fTp = fTr = 0;
        for (nullbp::Source& s : fV)
            s.clear();
    }

    // @slider, update(), from the sliders s (the JSFX's doubles)
    void setParams(const double* s)
    {
        fOrder = int(std::max(1.0, std::min(3.0, std::floor(s[0] + 0.5))));
        fNch = (fOrder + 1) * (fOrder + 1);
        fMaxRe = s[1] >= 0.5;
        const double hrad = s[2] / 200;
        const double beta = 2 * (343 / hrad);
        fRoom = s[3] / 100;
        fOut = std::pow(10.0, s[4] / 20);
        fTrack = s[5] >= 0.5;
        fTch = int(std::floor(s[6] + 0.5));
        fYcc = int(std::floor(s[7] + 0.5));
        fPcc = int(std::floor(s[8] + 0.5));
        fRcc = int(std::floor(s[9] + 0.5));
        fHres = s[10] >= 0.5;
        fInv = int(std::floor(s[11] + 0.5));
        const double re = fOrder == 1 ? 1 / std::sqrt(3.0) : fOrder == 2 ? std::sqrt(3.0 / 5) : std::sqrt((3 + 2 * std::sqrt(6.0 / 5)) / 7);
        if (fOrder != fOrd)
        {
            // another order: other speakers, which start from silence
            fOrd = fOrder;
            layout();
            std::fill(fBuf.begin(), fBuf.end(), 0.0);
            for (nullbp::Source& v : fV)
                v.clear();
            fFirst = true;
        }
        fCW[0] = 1.0 / fN;
        fCW[1] = 3 * ((fMaxRe ? re : 1) / fN);
        fCW[2] = 5 * ((fMaxRe ? (3 * re * re - 1) / 2 : 1) / fN);
        fCW[3] = 7 * ((fMaxRe ? (5 * re * re * re - 3 * re) / 2 : 1) / fN);
        for (int i = 0; i < fN; ++i)
            fV[i].setup(fVA[i], fVE[i], 1.0, hrad, beta, fSr);
        // a new head size glides from where the ears are; the very first one starts there
        if (fFirst)
        {
            for (int i = 0; i < kMaxSpeakers; ++i)
                fV[i].snap();
            fFirst = false;
        }
        // the decoder at once, for the pose it was last built for
        rows(fBy, fBp, fBr);
        std::memcpy(fSM, fTM, sizeof(fSM));
        fLeft = 0;
    }

    // one MIDI message (the JSFX's @block reads them all before the block)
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
    void process(const T* const* in, T* outL, T* outR, uint32_t frames)
    {
        static const double kG[6] = { 0.62, -0.55, 0.47, -0.41, 0.34, -0.28 };
        static const double kL[6] = { 1.0, 0.35, 0.8, 0.6, 1.0, 0.2 };
        static const double kR[6] = { 0.35, 1.0, 0.6, 0.8, 0.2, 1.0 };
        const int nm = fN * 16;
        for (uint32_t n = 0; n < frames; ++n)
        {
            // every 32 samples: a new pose builds the decoder again, to glide to over the next 32
            if (fCnt == 0 && (fTy != fBy || fTp != fBp || fTr != fBr))
            {
                fBy = fTy;
                fBp = fTp;
                fBr = fTr;
                rows(fBy, fBp, fBr);
                for (int k = 0; k < nm; ++k)
                    fInc[k] = (fTM[k] - fSM[k]) / 32;
                fLeft = 32;
            }
            if (fLeft > 0)
            {
                fLeft -= 1;
                if (fLeft > 0)
                    for (int k = 0; k < nm; ++k)
                        fSM[k] += fInc[k];
                else
                    std::memcpy(fSM, fTM, size_t(nm) * sizeof(double));
            }
            if (++fCnt >= 32)
                fCnt = 0;

            double x[16];
            for (int c = 0; c < 16; ++c)
                x[c] = in[c][n];
            double xm = 0, oL = 0, oR = 0;
            for (int i = 0; i < 8; ++i)
                xm += fV[i].run(fBuf.data() + size_t(i) * nullbp::kBL, fPos, feed(i, x), fSk);
            oL = fV[0].yl;
            oR = fV[0].yr;
            for (int i = 1; i < 8; ++i)
            {
                oL += fV[i].yl;
                oR += fV[i].yr;
            }
            if (fN > 8)
            {
                for (int i = 8; i < fN; ++i)
                    xm += fV[i].run(fBuf.data() + size_t(i) * nullbp::kBL, fPos, feed(i, x), fSk);
                double hl = fV[8].yl, hr = fV[8].yr;
                for (int i = 9; i < fN; ++i)
                {
                    hl += fV[i].yl;
                    hr += fV[i].yr;
                }
                oL += hl;
                oR += hr;
            }
            if (++fPos >= nullbp::kBL)
                fPos = 0;

            // early reflections of the omni part: the speakers' sum, which is W through their filters
            fRef[size_t(fRpos)] = xm;
            if (fRoom > 0)
            {
                double rl = 0, rr = 0;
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

    int order() const { return fOrder; }
    int speakers() const { return fN; }
    bool maxRe() const { return fMaxRe; }
    bool tracking() const { return fTrack; }
    double room() const { return fRoom; }
    // the pose the decoder was last built for (degrees)
    double builtYaw() const { return fBy; }
    double builtPitch() const { return fBp; }
    double builtRoll() const { return fBr; }
    double speakerAz(int i) const { return fVA[i]; }
    double speakerEl(int i) const { return fVE[i]; }

private:
    // the virtual speakers of the order: unit vectors fVX fVY fVZ, azimuth fVA, elevation fVE
    void layout()
    {
        static const double kCe = 35.26438968;
        if (fOrder == 1)
        {
            fN = 8;
            for (int i = 0; i < 8; ++i)
            {
                const double a = i % 4 == 0 ? -45 : i % 4 == 1 ? 45 : i % 4 == 2 ? -135 : 135;
                const double e = i < 4 ? kCe : -kCe;
                fVA[i] = a;
                fVE[i] = e;
                const double t = -a * (M_PI / 180);
                const double p = e * (M_PI / 180);
                fVX[i] = std::cos(t) * std::cos(p);
                fVY[i] = std::sin(t) * std::cos(p);
                fVZ[i] = std::sin(p);
            }
            return;
        }
        // the 24 points: (a, b, c) permuted and signed, the rotations of the cube only (an even
        // permutation with an even number of minus signs, an odd one with an odd number)
        static const double kTD[3] = { 0.86624681810782059138, 0.42251865376111152912, 0.26663540151670472033 };
        static const int kPP[6][4] = { { 0, 1, 2, 0 }, { 0, 2, 1, 1 }, { 1, 0, 2, 1 },
                                       { 1, 2, 0, 0 }, { 2, 0, 1, 0 }, { 2, 1, 0, 1 } };
        fN = 24;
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
                fVA[i] = -std::atan2(fVY[i], fVX[i]) * (180 / M_PI);
                fVE[i] = std::asin(fVZ[i]) * (180 / M_PI);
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

    // the decoder for the head's pose (degrees) into fTM: speaker i, channel c at fTM[i * 16 + c]
    void rows(double hy, double hp, double hr)
    {
        const double cy = std::cos(-hy * (M_PI / 180)), sy = std::sin(-hy * (M_PI / 180));
        const double cp = std::cos(hp * (M_PI / 180)), sp = std::sin(hp * (M_PI / 180));
        const double cr = std::cos(hr * (M_PI / 180)), sr = std::sin(hr * (M_PI / 180));
        double v[16];
        for (int i = 0; i < fN; ++i)
        {
            double x = fVX[i], y = fVY[i], z = fVZ[i];
            if (hy != 0 || hp != 0 || hr != 0)
            {
                const double xx = cy * cp * x + (cy * sp * sr - sy * cr) * y + (-cy * sp * cr - sy * sr) * z;
                const double yy = sy * cp * x + (sy * sp * sr + cy * cr) * y + (-sy * sp * cr + cy * sr) * z;
                const double zz = sp * x - cp * sr * y + cp * cr * z;
                x = xx;
                y = yy;
                z = zz;
            }
            sh(x, y, z, v);
            for (int k = 0; k < 16; ++k)
            {
                const int l = k < 1 ? 0 : k < 4 ? 1 : k < 9 ? 2 : 3;
                fTM[i * 16 + k] = k < fNch ? fCW[l] * v[k] : 0;
            }
        }
    }

    // the feed of speaker i: its decoder row times the 16 inputs
    double feed(int i, const double* x) const
    {
        const double* r = fSM + i * 16;
        double f = r[0] * x[0];
        for (int k = 1; k < fNch; ++k)
            f += r[k] * x[k];
        return f;
    }

    double angle(int msb, int lsb, double half) const
    {
        return fHres ? (msb * 128 + (lsb - 8192)) / 8192.0 * half : (msb - 64) / 64.0 * half;
    }

    std::vector<double> fBuf, fRef;
    nullbp::Source fV[kMaxSpeakers];
    double fVX[kMaxSpeakers] {}, fVY[kMaxSpeakers] {}, fVZ[kMaxSpeakers] {}, fVA[kMaxSpeakers] {}, fVE[kMaxSpeakers] {};
    double fCW[4] {}, fTM[kMaxSpeakers * 16] {}, fSM[kMaxSpeakers * 16] {}, fInc[kMaxSpeakers * 16] {};
    double fSr = 48000.0, fSk = 0, fRlpC = 0, fRlpL = 0, fRlpR = 0, fRoom = 0.2, fOut = 1;
    double fBy = 0, fBp = 0, fBr = 0, fTy = 0, fTp = 0, fTr = 0, fHy = 0, fHp = 0, fHr = 0, fCy = 0, fCp = 0, fCr = 0;
    int fPos = 0, fRpos = 0, fRL = 1, fRd[6] = {};
    int fOrder = 3, fOrd = 0, fN = 24, fNch = 16, fCnt = 0, fLeft = 0;
    int fTch = 0, fYcc = 16, fPcc = 17, fRcc = 18, fInv = 0;
    int fYm = 64, fPm = 64, fRm = 64, fYl = 0, fPl = 0, fRl = 0;
    bool fMaxRe = true, fTrack = false, fHres = true, fFirst = true;
};

} // namespace nullhb
