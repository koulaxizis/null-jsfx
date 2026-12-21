/*
 * NULL JSFX - Violin, framework-independent DSP core
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Port of DATA/Effects/null_jsfx/violin.jsfx, computed in double in the EEL2 order: one voice (the
 * latest key held, gliding between keys held together) through a bowed digital waveguide after
 * STK Bowed: two delay lines (bow to nut, bow to bridge), a one-pole loss at the bridge, a
 * friction table whose slope follows Bow Pressure, Bow Position and the bow's speed, and three
 * body resonances. The bow comes from the velocity or a controller (CC 1, CC 2, aftertouch,
 * CC 11), with attack, release and the left hand's vibrato after a delay. As Wind: Tuning, MPE
 * with RPN 0, Bend Range, Glide Source and the ornaments. The two delay lines are allocated in
 * setSampleRate, never in process.
 */

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "NullTuning.hpp"

namespace nullviolin {

static constexpr int kMaxEvents = 512;
static constexpr int kLo = 55, kHi = 100; // G3 to E7

struct MidiEv {
    uint32_t offset;
    double st, d1, d2;
};

class Violin {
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
        fHeld = 0.0; fKorder = 0.0; fSus = false; fGate = false;
        fNcur = -1.0; fNtgt = 60.0; fLev = 0.0; fEnv = 0.0; fBr = 0.0;
        fBendv = 0.0; fCc1 = fCc2 = fCc11 = fAt = 0.0;
        cc5 = 0.0; kgn = 1.0; okK = 0; oKind = 0; ot = 0.0; oo = 0.0; otg = 0.0; odip = 1.0; oFall = false; oUp = oDn = 0.0;
        fTn = 0.0; fVph = 0.0;
        fWa = fWb = 0;
        fToneY = 0.0;
        sf = 0.0; bo1 = bo2 = 0.0; r1a = r1b = r2a = r2b = r3a = r3b = 0.0;
    }

    // @slider (values as the JSFX sliders hold them)
    void setParams(const double* v)
    {
        tun.set(v[13], v[14]);
        mpe = v[15] >= 0.5;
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
        mpeR = rpR >= 0 ? rpR : v[16];
        fSrc = int(std::max(0.0, std::min(4.0, std::floor(v[0] + 0.5))));
        fAmt = v[1] / 100.0;
        slope = 2.4 - 1.4 * v[2] / 100.0;
        beta = v[3] / 100.0;
        // nearer the bridge the bow needs more pressure to hold the string: the slope follows the position
        slope *= std::pow(beta / 0.13, 0.7);
        body = v[4] / 100.0;
        fToneA = std::exp(-2.0 * M_PI * std::min(500.0 * std::pow(40.0, v[5] / 100.0), 0.45 * fSr) / fSr);
        fVib = v[6] / 100.0 * 0.4;
        fVrate = v[7];
        fVdel = v[8] * 0.001 * fSr;
        fVfade = 0.3 * fSr;
        fKa = 1.0 - std::exp(-4.6 / (v[9] * 0.001 * fSr));
        fKr = 1.0 - std::exp(-4.6 / (v[10] * 0.001 * fSr));
        fKg = v[11] > 0.0 ? 1.0 - std::exp(-4.6 / (v[11] * 0.001 * fSr)) : 1.0;
        // 11 dB below the first version (beta, 4.6): the suite's instrument level at the defaults
        fVol = std::pow(10.0, (v[12] - 11) / 20.0);
        bendR = v[17];
        glideSrc = int(std::max(0.0, std::min(2.0, std::floor(v[18] + 0.5))));
        glMs = v[11];
        orn = int(std::max(0.0, std::min(7.0, std::floor(v[19] + 0.5))));
        okeys = v[20] >= 0.5;
        if (!okeys)
            okK = 0;
        oSt = std::max(0.0, std::min(2.0, std::floor(v[21] + 0.5))) + 1.0;
        oT = v[22] * 0.001 * fSr;
        koo = 1.0 - std::exp(-4.6 / (0.003 * fSr));
        kof = 1.0 - std::exp(-4.6 / (v[22] * 0.002 * fSr));
        fKsm = 1.0 - std::exp(-1000.0 / (10.0 * fSr));
        // the string's loss at the bridge; the body's three resonances
        sfP = std::max(0.0, 0.75 - 0.2 * 22050.0 / fSr);
        resSet(275.0, 3.0, r1B, r1A1, r1A2);
        resSet(460.0, 3.0, r2B, r2A1, r2A2);
        resSet(2900.0, 1.5, r3B, r3A1, r3A2);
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

    // for the display: the note sounding (-1 for none) and the bow
    double noteNow() const { return fNcur >= 0.0 && fEnv > 0.001 ? std::floor(fNcur + 0.5) : -1.0; }
    double bowNow() const { return fBr; }

private:
    double rd(const std::vector<double>& b, int w, double d) const
    {
        double p = w - d;
        if (p < 0.0)
            p += fDL;
        const double i = std::floor(p);
        const double f = p - i;
        int j = int(i) + 1;
        if (j >= fDL)
            j = 0;
        return b[size_t(i)] + (b[size_t(j)] - b[size_t(i)]) * f;
    }

    double fold(double n) const
    {
        while (n < fNlo)
            n += 12.0;
        while (n > fNhi)
            n -= 12.0;
        return n;
    }

    // a resonance of the body (a band-pass of 0 dB at its peak, b (x - x2))
    void resSet(double f, double q, double& b, double& a1, double& a2) const
    {
        const double w = 2.0 * M_PI * std::min(f, 0.45 * fSr) / fSr;
        const double al = std::sin(w) / (2.0 * q);
        b = al / (1.0 + al);
        a1 = -2.0 * std::cos(w) / (1.0 + al);
        a2 = (1.0 - al) / (1.0 + al);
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
            fBendv = (d2 * 128.0 + d1 - 8192.0) / 8192.0;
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

        // the bow: the source (a controller smoothed over 10 ms) times Bow Speed, around the keys
        // MPE: the pressure of the sounding key's channel is the Aftertouch bow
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

        double y = 0.0;
        if (fNcur >= 0.0)
        {
            fNcur += (fNtgt - fNcur) * (glideSrc > 0 ? kgn : fKg);
            // the ornament: its note now (semitones from the note), slid into over 3 ms (a Fall
            // over twice Ornament Speed), and Kick's break in the bow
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
            // the left hand's vibrato, faded in after Vibrato Delay
            fVph += fVrate / fSr;
            fVph -= std::floor(fVph);
            const double vb = std::sin(2.0 * M_PI * fVph) * fVib * std::max(0.0, std::min(1.0, (fTn - fVdel) / fVfade));
            fTn += 1.0;
            // (a bend stays within an octave of the range)
            double np = mpe ? std::max(double(fNlo - 12), std::min(double(fNhi + 12), fNcur + mstR * CHB[0] + (wCh > 0 ? mpeR * CHB[wCh] : 0) + oo))
                            : std::max(double(fNlo - 12), std::min(double(fNhi + 12), fNcur + bendR * fBendv + oo));
            np += vb;
            const double f = 440.0 * std::pow(2.0, (np - 69.0) / 12.0);
            // the loop's length: a period, less the bridge filter's phase delay at f, a little
            // longer for the bow's own delay
            const double w = 2.0 * M_PI * std::min(f, 0.45 * fSr) / fSr;
            const double d = std::max(4.0, fSr / f - std::atan(sfP * std::sin(w) / (1.0 - sfP * std::cos(w))) / w + 0.3 - 3.5 * f / fSr);
            const double bv = 0.23 * fBr;
            const double db = std::max(4.0, d * beta);
            const double bo = rd(fB, fWb, db);
            sf = 0.95 * (1.0 - sfP) * bo + sfP * sf;
            const double brf = -sf;
            const double nrf = -rd(fA, fWa, std::max(1.0, d - db));
            const double dv = bv - (brf + nrf);
            // the bow's friction: (|dv x slope| + 0.75) ^ -4, at most 1, the slope relative to the bow's speed
            const double bt = std::min(1.0, std::pow(std::fabs(dv * slope * 0.15 / std::max(0.002, bv)) + 0.75, -4.0));
            const double nv = dv * bt;
            fA[size_t(fWa)] = brf + nv;
            if (++fWa >= fDL)
                fWa = 0;
            fB[size_t(fWb)] = nrf + nv;
            if (++fWb >= fDL)
                fWb = 0;
            // the body: the string at the bridge through three resonances
            const double bx = bo - bo2;
            bo2 = bo1;
            bo1 = bo;
            const double r1 = r1B * bx - r1A1 * r1a - r1A2 * r1b;
            r1b = r1a;
            r1a = r1;
            const double r2 = r2B * bx - r2A1 * r2a - r2A2 * r2b;
            r2b = r2a;
            r2a = r2;
            const double r3 = r3B * bx - r3A1 * r3a - r3A2 * r3b;
            r3b = r3a;
            r3a = r3;
            y = (bo * (1.0 - 0.7 * body) + body * (0.9 * r1 + 0.8 * r2 + 1.2 * r3)) * std::pow(f / 440.0, 0.45);
        }

        fToneY = y * (1.0 - fToneA) + fToneA * fToneY;
        return fToneY * fVol;
    }

    double fSr = 48000.0;
    nulltuning::Tuning tun;
    int fDL = 2896;
    std::vector<double> fA, fB;
    double fKH[128] = {};

    // MPE: the channel of each key held and of the sounding key, the channels' bend and pressure,
    // the RPN chosen on each channel, the member and master bend ranges
    int KC[128] = {}, wCh = 0;
    double CHB[16] = {}, CHP[16] = {}, RPM[16] = {}, RPL[16] = {};
    bool mpe = false, mpeWas = false;
    double mpeR = 48, mpeSm = 0, rpR = -1, mstR = 2;
    double fHeld = 0.0, fKorder = 0.0;
    bool fSus = false, fGate = false;
    double fNcur = -1.0, fNtgt = 60.0, fLev = 0.0, fEnv = 0.0, fBr = 0.0;
    double fBendv = 0.0, fCc1 = 0.0, fCc2 = 0.0, fCc11 = 0.0, fAt = 0.0;
    double fTn = 0.0, fVph = 0.0;
    int fWa = 0, fWb = 0, fSrc = 0, fNlo = kLo, fNhi = kHi;
    double fToneY = 0.0;
    double fAmt = 0.85, fToneA = 0.0, fVib = 0.14, fVrate = 5.5, fVdel = 0.0, fVfade = 1.0;
    double fKa = 0.0, fKr = 0.0, fKg = 1.0, fKsm = 0.0, fVol = 1.0;

    // the bow, the string and the body
    double slope = 1.7, beta = 0.13, body = 0.6, sfP = 0.5, sf = 0.0, bo1 = 0.0, bo2 = 0.0;
    double r1B = 0, r1A1 = 0, r1A2 = 0, r2B = 0, r2A1 = 0, r2A2 = 0, r3B = 0, r3A1 = 0, r3A2 = 0;
    double r1a = 0, r1b = 0, r2a = 0, r2b = 0, r3a = 0, r3b = 0;

    // Bend Range, Glide Source, the ornaments
    double bendR = 2.0, glMs = 30.0, cc5 = 0.0, kgn = 1.0;
    int glideSrc = 0, orn = 0, okK = 0, oKind = 0;
    bool okeys = false, oFall = false;
    double oSt = 2.0, oT = 2880.0, koo = 1.0, kof = 1.0, ot = 0.0, oo = 0.0, otg = 0.0, odip = 1.0, oUp = 0.0, oDn = 0.0;

    MidiEv fMq[kMaxEvents];
    uint32_t fMqN = 0, fMqI = 0;
    double fSi = 0.0;
};

} // namespace nullviolin
