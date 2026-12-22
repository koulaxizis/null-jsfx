/*
 * NULL JSFX - Wind, framework-independent DSP core
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Port of DATA/Effects/null_jsfx/wind.jsfx, computed in double in the EEL2 order: one voice (the
 * latest key held, gliding between keys held together) through one of four digital waveguides
 * after STK: flute (a bore of two periods, a jet a quarter of it, cubic jet), clarinet (a bore of
 * half a period, reed table), saxophone (one period in two delays, the reed between), brass (a
 * bore and a lip resonator, tuned per note by a table). The breath comes from the velocity or a
 * controller (CC 1, CC 2, aftertouch, CC 11), with attack, release, vibrato after a delay and air
 * noise by an exact Park-Miller step. 4.5: Bend Range, Glide Source (velocity or CC 5) and the
 * ornaments (grace notes, mordent, trill, turn, kick, fall; by slider or key switches C1-F#1). The two delay lines are allocated in setSampleRate, never in
 * process.
 */

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "NullTuning.hpp"

namespace nullwind {

static constexpr int kMaxEvents = 512;

struct MidiEv {
    uint32_t offset;
    double st, d1, d2;
};

// brass: cents the bore is made longer by, per note from E2 (40) every 4 semitones to E6 (88)
static const double kBT[13] = { 115.5, 99.7, 86.4, 76.3, 68.6, 35.8, 18.3, 16.8, 19.6, 35.4, 41.1, 33.3, 27.6 };

// each model's range (notes outside sound an octave in)
inline void modelRange(int model, int& lo, int& hi)
{
    static const int kLo[4] = { 60, 50, 49, 40 }, kHi[4] = { 96, 91, 81, 88 };
    lo = kLo[model];
    hi = kHi[model];
}

class Wind {
public:
    // @init
    void setSampleRate(double sr)
    {
        tun.loadUser(); // Tuning User 1-8: the Scala files, read here off the audio thread
        fSr = sr;
        fDL = int(std::ceil(sr * 0.06)) + 16;
        fA.assign(size_t(fDL), 0.0);
        fB.assign(size_t(fDL), 0.0);
        std::memset(fKH, 0, sizeof(fKH));
        std::fill(KC, KC + 128, 0);
        std::fill(CHB, CHB + 16, 0.0);
        std::fill(CHP, CHP + 16, 0.0);
        std::fill(RPM, RPM + 16, 127.0);
        std::fill(RPL, RPL + 16, 127.0);
        wCh = 0; mpeWas = false; rpR = -1; mstR = 2;
        fSeed = 12345.0;
        fHeld = 0.0; fKorder = 0.0; fSus = false; fGate = false;
        fNcur = -1.0; fNtgt = 60.0; fLev = 0.0; fEnv = 0.0; fBr = 0.0;
        fBendv = 0.0; fCc1 = fCc2 = fCc11 = fAt = 0.0;
        cc5 = 0.0; kgn = 1.0; okK = 0; oKind = 0; ot = 0.0; oo = 0.0; otg = 0.0; odip = 1.0; oFall = false; oUp = oDn = 0.0;
        fTn = 0.0; fVph = 0.0; fNz = fNz1 = 0.0;
        fWa = fWb = 0;
        fModelWas = -1;
        fToneY = 0.0;
        fLp = fDcX = fDcY = fZ1 = fLy1 = fLy2 = 0.0;
    }

    // @slider (values as the JSFX sliders hold them)
    void setParams(const double* v)
    {
        tun.set(v[12], v[13]);
        mpe = v[14] >= 0.5;
        mpeSm = 1 - std::exp(-1000 / (5 * fSr));
        // MPE turned on or off starts from neutral channels and the default bend ranges
        if (mpe != mpeWas)
        {
            std::fill(CHB, CHB + 16, 0.0);
            std::fill(CHP, CHP + 16, 0.0);
            std::fill(RPM, RPM + 16, 127.0);
            std::fill(RPL, RPL + 16, 127.0);
            rpR = -1;
            mstR = 2;
            fBendv = 0.0;
        }
        mpeWas = mpe;
        mpeR = rpR >= 0 ? rpR : v[15];
        fModel = int(std::max(0.0, std::min(3.0, std::floor(v[0] + 0.5))));
        fSrc = int(std::max(0.0, std::min(4.0, std::floor(v[1] + 0.5))));
        fAmt = v[2] / 100.0;
        fNf = v[3] / 50.0;
        fToneA = std::exp(-2.0 * M_PI * (std::min(500.0 * std::pow(40.0, v[4] / 100.0), 0.45 * fSr) / fSr));
        fVib = v[5] / 40.0;
        fVrate = v[6];
        fVdel = v[7] * 0.001 * fSr;
        fVfade = 0.3 * fSr;
        fKa = 1.0 - std::exp(-4.6 / (v[8] * 0.001 * fSr));
        fKr = 1.0 - std::exp(-4.6 / (v[9] * 0.001 * fSr));
        fKg = v[10] > 0.0 ? 1.0 - std::exp(-4.6 / (v[10] * 0.001 * fSr)) : 1.0;
        fKsm = 1.0 - std::exp(-1000.0 / (10.0 * fSr));
        fVol = std::pow(10.0, v[11] / 20.0);
        bendR = v[16];
        glideSrc = int(std::max(0.0, std::min(2.0, std::floor(v[17] + 0.5))));
        glMs = v[10];
        orn = int(std::max(0.0, std::min(7.0, std::floor(v[18] + 0.5))));
        okeys = v[19] >= 0.5;
        if (!okeys)
            okK = 0;
        oSt = std::max(0.0, std::min(2.0, std::floor(v[20] + 0.5))) + 1.0;
        oT = v[21] * 0.001 * fSr;
        koo = 1.0 - std::exp(-4.6 / (0.003 * fSr));
        kbs = 1.0 - std::exp(-4.6 / (0.03 * fSr));
        kof = 1.0 - std::exp(-4.6 / (v[21] * 0.002 * fSr));
        modelRange(fModel, fNlo, fNhi);
        if (fModel != fModelWas)
        {
            resetModel();
            if (fNcur >= 0.0)
            {
                fNcur = fold(fNcur);
                fNtgt = fold(fNtgt);
            }
        }
        fModelWas = fModel;
        fLipR = std::exp(-M_PI * (45.9 / fSr));
        fBofs = 0.0000625 * fSr;
        fDcR = std::exp(-2.0 * M_PI * (38.3 / fSr));
    }

    void beginBlock(const MidiEv* ev, uint32_t count)
    {
        fMqN = std::min<uint32_t>(count, kMaxEvents);
        std::copy(ev, ev + fMqN, fMq);
        fMqI = 0;
        fSi = 0.0;
    }

    void process(float* outL, float* outR, uint32_t frames)
    {
        for (uint32_t n = 0; n < frames; ++n)
        {
            const double y = sample();
            outL[n] = float(y);
            outR[n] = float(y);
        }
    }

    // for the display: the note sounding (-1 for none) and the breath
    double noteNow() const { return fNcur >= 0.0 && fEnv > 0.001 ? std::floor(fNcur + 0.5) : -1.0; }
    double breathNow() const { return fBr; }

private:
    double noise()
    {
        fSeed *= 16807.0;
        fSeed -= std::floor(fSeed / 2147483647.0) * 2147483647.0;
        return fSeed / 1073741823.5 - 1.0;
    }

    double rd(const std::vector<double>& b, int w, double d) const
    {
        double p = w - d;
        if (p < 0.0)
            p += fDL;
        if (p >= fDL) // a tiny negative read point rounds up to the length: read 0, as the JSFX
            p = 0.0;
        const double i = std::floor(p);
        const double f = p - i;
        int j = int(i) + 1;
        if (j >= fDL)
            j = 0;
        return b[size_t(i)] + (b[size_t(j)] - b[size_t(i)]) * f;
    }

    void resetModel()
    {
        std::fill(fA.begin(), fA.end(), 0.0);
        std::fill(fB.begin(), fB.end(), 0.0);
        fWa = fWb = 0;
        fLp = 0.0; fDcX = fDcY = 0.0; fZ1 = 0.0;
        fLy1 = fLy2 = 0.0;
    }

    double fold(double n) const
    {
        while (n < fNlo)
            n += 12.0;
        while (n > fNhi)
            n -= 12.0;
        return n;
    }

    // a glide time (ms) as the coefficient of its one-pole slide
    double glideK(double ms) const { return ms > 0.0 ? 1.0 - std::exp(-4.6 / (ms * 0.001 * fSr)) : 1.0; }

    void keyOn(int n, double v, int ch)
    {
        KC[n] = wCh = mpe ? ch : 0;
        fKorder += 1.0;
        fKH[n] = fKorder;
        fHeld += 1.0;
        fNtgt = fold(n);
        fNtgt += tun.semis(fNtgt);
        if (fSrc == 0)
            fLev = v;
        // Glide Source: this key's glide from its velocity, or from CC 5
        if (glideSrc == 1)
            kgn = glideK(glMs * 4.0 * (1.0 - v) * 127.0 / 126.0);
        else if (glideSrc == 2)
            kgn = glideK(cc5 * 1000.0);
        // the ornament of this key, its notes a step above and below (tuned) from the note
        oKind = okeys && okK > 0 ? okK : orn;
        ot = 0.0;
        oFall = false;
        odip = 1.0;
        if (oKind > 0)
        {
            const double nb = fold(n);
            oUp = nb + oSt + tun.semis(nb + oSt) - fNtgt;
            oDn = nb - oSt + tun.semis(nb - oSt) - fNtgt;
        }
        if (!fGate || fNcur < 0.0)
        {
            fNcur = fNtgt;
            fTn = 0.0;
        }
        fGate = true;
    }

    void keyOff(int n, int ch)
    {
        if (fKH[n] > 0.0 && (!mpe || KC[n] == ch))
        {
            fKH[n] = 0.0;
            fHeld -= 1.0;
        }
        int best = -1;
        double bo = 0.0;
        for (int i = 0; i < 128; ++i)
            if (fKH[i] > bo)
            {
                bo = fKH[i];
                best = i;
            }
        if (best >= 0)
        {
            fNtgt = fold(best);
            fNtgt += tun.semis(fNtgt);
            wCh = KC[best];
            oKind = 0;
        }
        else if (!fSus)
        {
            fGate = false;
            if (oKind == 7)
                oFall = true;
        }
    }

    void allOff()
    {
        std::memset(fKH, 0, sizeof(fKH));
        fHeld = 0.0;
        fSus = false;
        fGate = false;
    }

    // RPN 0 with MPE on: CC 101 and 100 choose it, CC 6 sets the bend range, CC 38 adds cents
    void rpn(int ch, double c, double v)
    {
        if (c == 101)
            RPM[ch] = v;
        else if (c == 100)
            RPL[ch] = v;
        else if ((c == 6 || c == 38) && RPM[ch] == 0 && RPL[ch] == 0)
        {
            if (c == 6)
            {
                if (ch > 0)
                    mpeR = rpR = v;
                else
                    mstR = v;
            }
            else if (ch > 0)
                mpeR = rpR = std::floor(mpeR) + v / 100;
            else
                mstR = std::floor(mstR) + v / 100;
        }
    }

    void midiEv(double st, double d1, double d2)
    {
        const int t = int(st) & 0xF0;
        const int n = int(d1) & 127;
        const int ch = int(st) & 0x0F;
        if (mpe && (t == 0xE0 || (t == 0xD0 && ch > 0)))
        {
            // MPE: the master channel's bend moves every voice, a member channel's its own
            if (t == 0xE0)
                CHB[ch] = (d2 * 128 + d1 - 8192) / 8192;
            else
                CHP[ch] = d1 / 127;
        }
        else if (okeys && (t == 0x90 || t == 0x80) && d1 >= 24 && d1 <= 30)
        {
            // Ornament Keys: C1 to F#1 choose the ornament while held
            if (t == 0x90 && d2 > 0.0)
                okK = int(d1) - 23;
            else if (okK == int(d1) - 23)
                okK = 0;
        }
        else if (t == 0x90 && d2 > 0.0)
            keyOn(n, d2 / 127.0, ch);
        else if (t == 0x80 || t == 0x90)
            keyOff(n, ch);
        else if (t == 0xE0)
            fBendv = (d2 * 128.0 + (d1 - 8192.0)) / 8192.0;
        else if (t == 0xD0)
            fAt = d1 / 127.0;
        else if (t == 0xA0)
        {
            if (fKH[n] > 0.0)
                fAt = d2 / 127.0;
        }
        else if (t == 0xB0)
        {
            if (d1 == 1.0)
                fCc1 = d2 / 127.0;
            else if (d1 == 2.0)
                fCc2 = d2 / 127.0;
            else if (d1 == 11.0)
                fCc11 = d2 / 127.0;
            else if (d1 == 5.0)
                cc5 = d2 / 127.0;
            else if (d1 == 64.0)
            {
                if (d2 >= 64.0)
                    fSus = true;
                else
                {
                    fSus = false;
                    if (fHeld <= 0.0)
                        fGate = false;
                }
            }
            else if (d1 == 123.0 || d1 == 120.0)
                allOff();
            else if (mpe)
                rpn(ch, d1, d2);
        }
    }

    double sample()
    {
        while (fMqI < fMqN && double(fMq[fMqI].offset) <= fSi)
        {
            midiEv(fMq[fMqI].st, fMq[fMqI].d1, fMq[fMqI].d2);
            ++fMqI;
        }
        fSi += 1.0;

        // MPE: the pressure of the sounding key's channel is the Aftertouch breath
        if (mpe && wCh > 0)
            fAt = CHP[wCh];
        if (fSrc > 0)
        {
            const double ct = fSrc == 1 ? fCc1 : fSrc == 2 ? fCc2 : fSrc == 3 ? fAt : fCc11;
            fLev += (ct - fLev) * fKsm;
        }
        if (fGate)
            fEnv += fKa * (1.0 - fEnv);
        else
        {
            fEnv -= fKr * fEnv;
            if (fEnv < 0.00001)
                fEnv = 0.0;
        }
        fBr = std::min(1.0, fEnv * fLev * fAmt) * odip;
        const double br = fBr;
        const double ge = std::min(1.0, fEnv * 20.0) * std::min(1.0, fLev * fAmt * 20.0) * odip;

        double y = 0.0;
        if (fNcur >= 0.0)
        {
            fNcur += (fNtgt - fNcur) * (glideSrc > 0 ? kgn : fKg);
            // the ornament: its note now (semitones from the note), slid into over 3 ms (a Fall
            // over twice Ornament Speed), and Kick's break in the breath
            if (oKind > 0)
            {
                if (oKind == 1)
                    otg = ot < oT ? oUp : 0.0;
                else if (oKind == 2)
                    otg = ot < oT ? oDn : 0.0;
                else if (oKind == 3)
                    otg = ot >= 0.5 * oT && ot < oT ? oUp : 0.0;
                else if (oKind == 4)
                    otg = fGate && ot - 2.0 * oT * std::floor(ot / (2.0 * oT)) >= oT ? oUp : 0.0;
                else if (oKind == 5)
                    otg = ot < oT ? oUp : ot < 2.0 * oT ? 0.0 : ot < 3.0 * oT ? oDn : 0.0;
                else if (oKind == 6)
                {
                    odip = ot >= oT && ot < 1.25 * oT ? 0.3 : 1.0;
                    otg = ot >= 1.25 * oT && ot < 2.0 * oT ? oUp : 0.0;
                }
                else
                    otg = oFall ? oDn : 0.0;
                ot += 1.0;
            }
            else
            {
                otg = 0.0;
                odip = 1.0;
            }
            oo += (otg - oo) * (oFall ? kof : koo);
            // (a bend stays within an octave of the model's range, where the bore still plays)
            // the flute's bend slides over 30 ms (after 4.6): a jump of an octave down would leave its
            // bore on the third mode, a twelfth above the note
            double np;
            if (fModel == 0)
            {
                const double bt = mpe ? mstR * CHB[0] + (wCh > 0 ? mpeR * CHB[wCh] : 0) : bendR * fBendv;
                bs += (bt - bs) * kbs;
                np = std::max(double(fNlo - 12), std::min(double(fNhi + 12), fNcur + bs + oo));
            }
            else
                np = mpe ? std::max(double(fNlo - 12), std::min(double(fNhi + 12), fNcur + mstR * CHB[0] + (wCh > 0 ? mpeR * CHB[wCh] : 0) + oo))
                         : std::max(double(fNlo - 12), std::min(double(fNhi + 12), fNcur + bendR * fBendv + oo));
            const double f = 440.0 * std::pow(2.0, (np - 69.0) / 12.0);
            fNz1 = fNz;
            fNz = noise() * fNf;
            fVph += fVrate / fSr;
            fVph -= std::floor(fVph);
            const double vb = std::sin(2.0 * M_PI * fVph) * std::min(1.0, br * 1.2) * fVib *
                              std::max(0.0, std::min(1.0, (fTn - fVdel) / fVfade));
            fTn += 1.0;
            const double nz = fNz, nz1 = fNz1;

            if (fModel == 0)
            {
                const double d = std::max(2.0, 2.0 * (fSr / f) - 0.6);
                const double gt = std::min(1.0, br * 60.0);
                const double p = gt * (1.0 + 0.3 * br);
                const double rp = 0.06 * (nz - nz1) * p + p * 0.08 * vb;
                double t = rd(fA, fWa, d);
                fLp = 0.35 * t + 0.65 * fLp;
                t = fLp - fDcX + fDcR * fDcY;
                fDcX = fLp;
                fDcY = t;
                double pd = p + (rp - 0.5 * t);
                fB[size_t(fWb)] = pd;
                if (++fWb >= fDL)
                    fWb = 0;
                pd = rd(fB, fWb, d * 0.25);
                const double j = std::max(-1.0, std::min(1.0, pd * (pd * pd - 1.0)));
                // as the jet stops (gt below 1, the last of a release) the bore is damped and faded
                // out (after 4.6): left ringing, only its even modes lived on, an octave above the note
                fA[size_t(fWa)] = (j + 0.5 * t) * (0.5 + 0.5 * gt);
                if (++fWa >= fDL)
                    fWa = 0;
                y = 0.176 * t * (0.35 + 0.65 * br) * gt * gt;
            }
            else if (fModel == 1)
            {
                const double d = std::max(1.0, 0.5 * (fSr / f) - 0.5);
                double p = (0.55 + 0.42 * br) * ge;
                p += p * (0.12 * nz + 0.05 * vb);
                const double o = rd(fA, fWa, d);
                const double fl = 0.5 * (o + fZ1);
                fZ1 = o;
                const double pd = -0.95 * fl - p;
                const double r = std::max(-1.0, std::min(1.0, 0.7 - 0.3 * pd));
                fA[size_t(fWa)] = p + pd * r;
                if (++fWa >= fDL)
                    fWa = 0;
                y = o * 0.366 * (0.25 + 0.75 * br);
            }
            else if (fModel == 2)
            {
                const double d = std::max(2.0, fSr / f - 0.5);
                double p = (0.75 + 0.1 * br) * ge;
                p += p * (0.05 * (nz - nz1) + 0.05 * vb);
                const double a = rd(fA, fWa, 0.8 * d);
                const double fl = 0.5 * (a + fZ1);
                fZ1 = a;
                const double t = -0.95 * fl;
                const double o = t - rd(fB, fWb, 0.2 * d);
                const double pd = p - o;
                const double r = std::max(-1.0, std::min(1.0, 0.7 + 0.3 * pd));
                fB[size_t(fWb)] = t;
                if (++fWb >= fDL)
                    fWb = 0;
                fA[size_t(fWa)] = p - pd * r - t;
                if (++fWa >= fDL)
                    fWa = 0;
                y = o * 0.3 * (0.25 + 0.75 * br);
            }
            else
            {
                const double bi = std::max(0.0, std::min(11.999, (np - 40.0) / 4.0));
                const double bk = std::floor(bi);
                const int k = int(bk);
                const double d = (2.15 * (fSr / f) + fBofs) * std::pow(2.0, (kBT[k] + (kBT[k + 1] - kBT[k]) * (bi - bk)) / 1200.0);
                const double w = 2.0 * M_PI * (std::min(f, 0.45 * fSr) / fSr);
                const double lc = 2.0 * fLipR * std::cos(w);
                const double lg = 3.0 * (1.0 - lc + fLipR * fLipR);
                const double gt = ge;
                const double bb = gt * (0.5 + 0.5 * br);
                const double mp = 0.3 * (bb + 0.02 * vb + 0.01 * nz * bb);
                const double bp = 0.85 * rd(fA, fWa, d);
                const double dp = mp - bp;
                const double lpy = lg * dp + (lc * fLy1 - fLipR * fLipR * fLy2);
                fLy2 = fLy1;
                fLy1 = lpy;
                const double q = std::min(1.0, lpy * lpy);
                const double o = q * mp + (1.0 - q) * bp;
                const double t = o - fDcX + fDcR * fDcY;
                fDcX = o;
                fDcY = t;
                fA[size_t(fWa)] = t;
                if (++fWa >= fDL)
                    fWa = 0;
                y = bp * 2.23 * (0.4 + 0.6 * br);
            }
        }

        fToneY = y * (1.0 - fToneA) + fToneA * fToneY;
        return fToneY * fVol;
    }

    double fSr = 48000.0;
    nulltuning::Tuning tun; // Tuning, Tuning Root (4.5)
    int fDL = 2896;
    std::vector<double> fA, fB;
    double fKH[128] = {};

    // MPE (4.5): the channel of each key held and of the sounding key, the channels' bend and
    // pressure, the RPN chosen on each channel, the member and master bend ranges
    int KC[128] = {}, wCh = 0;
    double CHB[16] = {}, CHP[16] = {}, RPM[16] = {}, RPL[16] = {};
    bool mpe = false, mpeWas = false;
    double mpeR = 48, mpeSm = 0, rpR = -1, mstR = 2;
    double fSeed = 12345.0, fHeld = 0.0, fKorder = 0.0;
    bool fSus = false, fGate = false;
    double fNcur = -1.0, fNtgt = 60.0, fLev = 0.0, fEnv = 0.0, fBr = 0.0;
    double fBendv = 0.0, fCc1 = 0.0, fCc2 = 0.0, fCc11 = 0.0, fAt = 0.0;
    double fTn = 0.0, fVph = 0.0, fNz = 0.0, fNz1 = 0.0;
    int fWa = 0, fWb = 0, fModel = 0, fModelWas = -1, fSrc = 0, fNlo = 60, fNhi = 96;
    double fToneY = 0.0, fLp = 0.0, fDcX = 0.0, fDcY = 0.0, fZ1 = 0.0, fLy1 = 0.0, fLy2 = 0.0;
    double fAmt = 0.9, fNf = 1.0, fToneA = 0.0, fVib = 0.75, fVrate = 5.3, fVdel = 0.0, fVfade = 1.0;
    double fKa = 0.0, fKr = 0.0, fKg = 1.0, fKsm = 0.0, fVol = 1.0, fLipR = 0.997, fBofs = 3.0, fDcR = 0.995;

    // 4.5: Bend Range, Glide Source, the ornaments
    double bendR = 2.0, glMs = 40.0, cc5 = 0.0, kgn = 1.0;
    int glideSrc = 0, orn = 0, okK = 0, oKind = 0;
    bool okeys = false, oFall = false;
    double oSt = 2.0, oT = 2880.0, koo = 1.0, kof = 1.0, ot = 0.0, oo = 0.0, otg = 0.0, odip = 1.0, oUp = 0.0, oDn = 0.0;
    // after 4.6: the flute's bend, slid (bs, bt and kbs in the JSFX)
    double bs = 0.0, kbs = 1.0;

    MidiEv fMq[kMaxEvents];
    uint32_t fMqN = 0, fMqI = 0;
    double fSi = 0.0;
};

} // namespace nullwind
