/*
 * NULL JSFX - Scratch, framework-independent DSP core
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Port of DATA/Effects/null_jsfx/scratch.jsfx, computed in double like EEL2. The last 16 s of the
 * input are kept; Hold (or a held MIDI note) puts the hand on the record, which then follows
 * Position like a platter of some weight (a critically damped spring of the Inertia's time);
 * letting go, the motor brings it back to speed over Return and the live signal returns over
 * 10 ms. Action Backspin and Brake run the free platter: slowing to a stop over Spin Time, then
 * the motor.
 *
 * The JSFX sets its Action slider back to Idle at the end. A plugin cannot move its own
 * parameter, so the processor keeps that slider as a latch: set from the parameter when it
 * changes, cleared at the end (the interface then sets the parameter back), as Tape Stop does.
 * The record is kept in float: the host's samples are floats, so nothing is lost.
 */

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace nullscratch {

struct Params {
    double hold = 0, position = 100, length = 1, inertia = 40, spinSpeed = 3, spinTime = 600,
           ret = 300, midi = 0;
};

class ScratchProcessor {
public:
    // @init (the Action latch, being the slider, survives it)
    void setSampleRate(double sr)
    {
        fSr = sr;
        fSize = std::ceil(sr * 16);
        fL.assign(size_t(fSize), 0.0f);
        fR.assign(size_t(fSize), 0.0f);
        fW = 0; fP = 0; fV = 0; fSt = 0; fPh = 0; fTm = 0; fTn = 1; fV0 = 0; fVt = 0; fAnc = 0;
        fWet = 0;
        fFd = 1 / (0.01 * sr);
        fHand = false;
        fNh = 0;
        std::memset(fHeld, 0, sizeof(fHeld));
        fAct = 0;
        fPosS = -1; // pos = slider2 / 100 at the next setParams, as @init sets it
    }

    // the Action slider changed (the latch)
    void setAction(double v) noexcept { fActSlider = v; }
    double action() const noexcept { return fActSlider; }

    // @slider
    void setParams(const Params& p)
    {
        fPrm = p;
        if (p.position != fPosS)
        {
            fPos = p.position / 100;
            fPosS = p.position;
        }
        fLen = p.length * fSr;
        fWk = 1 / std::max(1.0, p.inertia / 1000 * fSr);
        fSpt = std::max(1.0, p.spinTime / 1000 * fSr);
        fRet = std::max(1.0, p.ret / 1000 * fSr);
        fCcn = p.midi == 1 ? 1 : p.midi == 2 ? 11 : p.midi == 3 ? 74 : -1;
        if (p.midi < 0.5)
        {
            fNh = 0;
            std::memset(fHeld, 0, sizeof(fHeld));
        }
        if (fActSlider >= 0.5 && fAct < 0.5)
        {
            fAct = fActSlider;
            if (fSt != 1)
            {
                if (fSt == 0) { fP = fW - 3; fV = 1; }
                fSt = 2;
                fPh = 0;
                if (fAct > 1.5)
                    phase(0, fSpt);
                else
                {
                    fV = -p.spinSpeed;
                    phase(0, fSpt);
                }
            }
        }
        if (fActSlider < 0.5)
            fAct = 0;
    }

    bool wantsMidi() const noexcept { return fCcn > 0; }

    // a MIDI message at this sample (only while MIDI is on)
    void midi(int status, int d1, int d2) noexcept
    {
        if (fCcn <= 0)
            return;
        const int st = status & 0xF0;
        const int n = d1 & 127;
        if (st == 0x90 && d2 > 0)
        {
            if (!fHeld[n]) { fHeld[n] = true; fNh += 1; }
        }
        else if (st == 0x80 || st == 0x90)
        {
            if (fHeld[n]) { fHeld[n] = false; fNh -= 1; }
        }
        else if (st == 0xB0)
        {
            if (n == 120 || n == 123)
            {
                std::memset(fHeld, 0, sizeof(fHeld));
                fNh = 0;
            }
            if (n == fCcn)
                fPos = double(d2) / 127;
        }
    }

    void processSample(double& l, double& r)
    {
        const bool hNow = fPrm.hold >= 0.5 || fNh > 0;
        if (hNow && !fHand)
        {
            if (fSt == 0) { fP = fW - 3; fV = 1; }
            fSt = 1;
            fAnc = fP + (1 - fPos) * fLen;
        }
        if (!hNow && fHand && fSt == 1)
        {
            fSt = 2;
            fPh = 1;
            phase(1, fRet);
        }
        fHand = hNow;

        if (fSt != 1)
        {
            const double sw = fW - std::floor(fW / fSize) * fSize;
            fL[size_t(sw)] = float(l);
            fR[size_t(sw)] = float(r);
            fW += 1;
        }

        if (fSt == 1)
        {
            double tg = fAnc - (1 - fPos) * fLen;
            if (tg > fW - 2)
            {
                // the record never runs past where the hand took hold: the hand slides along
                fAnc -= tg - (fW - 2);
                tg = fW - 2;
            }
            const double a = fWk * fWk * (tg - fP) - 2 * fWk * fV;
            fV += a;
        }
        else if (fSt == 2)
        {
            fTm += 1;
            fV = fV0 + (fVt - fV0) * std::min(1.0, fTm / fTn);
            if (fTm >= fTn)
            {
                if (fPh == 0)
                {
                    fPh = 1;
                    phase(1, fRet);
                }
                else
                {
                    fSt = 0;
                    fV = 1;
                    if (fAct > 0.5)
                    {
                        fAct = 0;
                        fActSlider = 0;
                    }
                }
            }
        }
        else
            fV = 1;

        fWet = fSt > 0 ? std::min(1.0, fWet + fFd) : std::max(0.0, fWet - fFd);

        if (fWet > 0)
        {
            fP += fV;
            if (fP > fW - 2) fP = fW - 2;
            if (fP < fW - fSize + 4) fP = fW - fSize + 4;
            const double i0 = std::floor(fP);
            const double fr = fP - i0;
            const double a = i0 - std::floor(i0 / fSize) * fSize;
            double b = a + 1;
            if (b >= fSize) b = 0;
            const double sl = fL[size_t(a)] + (double(fL[size_t(b)]) - fL[size_t(a)]) * fr;
            const double sr = fR[size_t(a)] + (double(fR[size_t(b)]) - fR[size_t(a)]) * fr;
            const double lvl = std::min(1.0, std::fabs(fV) * 4);
            l = l * (1 - fWet) + sl * lvl * fWet;
            r = r * (1 - fWet) + sr * lvl * fWet;
        }
    }

    // for the display (scratch_gfx.jsfx draws the same)
    int state() const noexcept { return fSt; }
    int phaseNo() const noexcept { return fPh; }
    double latch() const noexcept { return fAct; }
    double speed() const noexcept { return fWet > 0 ? fV : 1.0; }
    double turn() const noexcept
    {
        const double at = (fWet > 0 ? fP : fW) / (1.8 * fSr);
        return at - std::floor(at);
    }
    double handShare() const noexcept
    {
        const double t0 = fAnc - fLen;
        return std::min(1.0, std::max(0.0, (std::min(fAnc - (1 - fPos) * fLen, fW - 2) - t0) / std::max(1.0, fLen)));
    }
    double playShare() const noexcept
    {
        return std::min(1.0, std::max(0.0, (fP - (fAnc - fLen)) / std::max(1.0, fLen)));
    }
    double behind() const noexcept { return fWet > 0 ? (fW - fP) / fSr : 0.0; }
    double lengthSeconds() const noexcept { return fLen / fSr; }

private:
    void phase(double s, double n) noexcept
    {
        fV0 = fV;
        fVt = s;
        fTn = std::max(1.0, n);
        fTm = 0;
    }

    double fSr = 48000.0, fSize = 1;
    std::vector<float> fL, fR;
    Params fPrm;
    double fW = 0, fP = 0, fV = 0, fTm = 0, fTn = 1, fV0 = 0, fVt = 0, fAnc = 0, fWet = 0, fFd = 0.002;
    int fSt = 0, fPh = 0, fNh = 0, fCcn = -1;
    bool fHand = false, fHeld[128] = {};
    double fAct = 0, fActSlider = 0, fPos = 1, fPosS = -1, fLen = 48000, fWk = 0.001, fSpt = 1, fRet = 1;
};

} // namespace nullscratch
