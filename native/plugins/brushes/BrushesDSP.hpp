/*
 * NULL JSFX - Brushes, framework-independent DSP core
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * A port of DATA/Effects/null_jsfx/brushes.jsfx, computed in double in the EEL2 order (Bible
 * R9, B32: `/` binds tighter than `*`): the taps (a noise band, the snare's wires and three
 * partials in six voices), the swirl (noise through a band-pass that goes round with the circle),
 * the groove that follows the host's transport, the MIDI keys, the room. Comments name the JSFX
 * variables.
 *
 * Call setSampleRate and reset (the JSFX @init), setParams (@slider), then per block beginBlock
 * (@block) with the block's MIDI and the transport, and process.
 */

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace nullbrushes {

static constexpr double kPi = 3.141592653589793; // EEL2 $pi
static constexpr int kNumSliders = 21;
static constexpr int kMaxEvents = 256;
static constexpr int kVoices = 6;

struct MidiEv {
    uint32_t offset;
    uint8_t st, d1, d2;
};

// the ready grooves of null_init (grv): grid (0 sixteenths, 1 triplets), steps, taps, swirl
struct Groove {
    int grid, steps;
    const char* taps;
    const char* swirl;
};
static const Groove kGrooves[8] = {
    { 0, 16, "0000300000003010", "3222322232223222" }, // Ballad
    { 1, 12, "200302200302", "323323323323" },         // Jazz Swing
    { 0, 16, "2002002000202000", "2121212121212121" }, // Bossa
    { 0, 12, "000020002000", "322232223222" },         // Waltz
    { 1, 12, "201301201301", "221221221221" },         // Shuffle
    { 0, 16, "1213121312131213", "1010101010101010" }, // Train
    { 0, 16, "1010301010103011", "2222222222222222" }, // Brush Pop
    { 0, 16, "3001002030010020", "2222222222222222" }, // Laiko Slow
};

inline double pmStep(double& s)
{
    s *= 16807.0;
    s -= std::floor(s / 2147483647.0) * 2147483647.0;
    return s;
}

class Brushes {
public:
    // the pattern playing (PT): taps 0..15, swirl 16..31, read by the interface
    double pt[32] = {};
    int patSteps = 16, patGrid = 0;
    int step = -1;        // pc_step
    double circle = 0.0;  // cph
    double swirlLevel = 0.0; // sw_e

    void setSampleRate(double sr)
    {
        fSr = sr;
        fRMax = int(std::ceil(0.04 * sr)) + 2;
        fRB.assign(size_t(12 * fRMax), 0.0);
    }

    // null_init()
    void reset()
    {
        for (Voice& v : fV)
            v = Voice();
        for (int j = 0; j < 12; ++j)
            fRL[j] = fRP[j] = fRF[j] = 0.0;
        std::fill(fRB.begin(), fRB.end(), 0.0);
        fTvN = 5;
        fSeed = fS[6] * 7919 + 13;
        fSdLast = fS[6];
        fNzS = 22222;
        fNwS = 33333;
        fLastS = -1000;
        fTpOn = false;
        fTpWait = 0;
        fTpG = 0;
        fSwE = fSwGr = fSwIc1 = fSwIc2 = 0;
        fSkN = -1;
        fSkG = 0;
        fCph = fFb = 0;
        step = -1;
        circle = 0;
        swirlLevel = 0;
    }

    // the sliders as the JSFX holds them (slider1..slider21); the first call before reset()
    void setParams(const double* s)
    {
        for (int i = 0; i < kNumSliders; ++i)
            fS[i] = s[i];
    }

    // update()
    void update()
    {
        drumSet(int(fS[0]));
        fGroove = int(fS[1]);
        fTr = std::pow(2.0, fS[11] / 12);
        fDsc = std::pow(2.0, (fS[12] - 50) / 50);
        const double x = std::pow(2.0, (fS[10] - 50) / 50);
        svfC(fDnF * x, fDnQ, fNbK, fNbA1, fNbA2, fNbA3);
        fWk = std::exp(-2 * kPi * (std::min(fDwF, 0.45 * fSr) / fSr));
        fSwFc = fSwF * x;
        fSwK = 1 / fSwQ;
        fCn = dcy(fDnT);
        fCw = dcy(fDwT);
        fC1 = dcy(fP1T);
        fC2 = dcy(fP2T);
        fC3 = dcy(fP3T);
        fD1 = fP1F * (fTr / fSr);
        fD2 = fP2F * (fTr / fSr);
        fD3 = fP3F * (fTr / fSr);
        fD1 = std::min(fD1, 0.45);
        fD2 = std::min(fD2, 0.45);
        fD3 = std::min(fD3, 0.45);
        fSwing = 0.5 + fS[4] / 100 / 6;
        fHum = fS[5] / 100;
        if (fSdLast != fS[6])
        {
            fSeed = fS[6] * 7919 + 13;
            fSdLast = fS[6];
        }
        fTl = fS[7] / 100;
        fSl = fS[8] / 100;
        fCb = fS[9] == 0 ? 1 : fS[9] == 1 ? 2 : 4;
        fWd = fS[13] / 100;
        fRoom = fS[14] / 100;
        fRmWet = 0.12 * fRoom;
        fVs = fS[15] / 100;
        fVol = std::pow(10.0, fS[16] / 20);
        fKs = 1 - std::exp(-1 / (0.04 * fSr));
        fKg = 1 - std::exp(-2 * kPi * (25 / fSr));
        static const double kLen[12] = { 17.3, 21.1, 24.7, 28.9, 17.9, 21.8, 25.3, 29.6, 5.1, 1.7, 5.6, 1.9 };
        for (int j = 0; j < 12; ++j)
        {
            const double xl = kLen[j] * fSr;
            fRL[j] = std::max(1.0, std::min(double(fRMax - 1), std::floor(xl / 1000)));
            if (fRP[j] >= fRL[j])
                fRP[j] = 0;
        }
        // the pattern that plays: a groove's, else Custom's from the four hidden sliders
        if (fGroove >= 2)
        {
            const Groove& g = kGrooves[fGroove - 2];
            for (int i = 0; i < 16; ++i)
            {
                pt[i] = i < int(std::char_traits<char>::length(g.taps)) ? double(g.taps[i] - 48) : 0.0;
                pt[16 + i] = i < int(std::char_traits<char>::length(g.swirl)) ? double(g.swirl[i] - 48) : 0.0;
            }
            patSteps = g.steps;
            patGrid = g.grid;
        }
        else
        {
            for (int i = 0; i < 8; ++i)
            {
                const double g = std::pow(4.0, double(i));
                pt[i] = double(int64_t(std::floor(fS[17] / g)) % 4);
                pt[8 + i] = double(int64_t(std::floor(fS[18] / g)) % 4);
                pt[16 + i] = double(int64_t(std::floor(fS[19] / g)) % 4);
                pt[24 + i] = double(int64_t(std::floor(fS[20] / g)) % 4);
            }
            patSteps = int(std::max(1.0, std::min(16.0, std::floor(fS[3] + 0.5))));
            patGrid = int(fS[2]);
        }
    }

    // @block: the MIDI of the block, the transport (beats from the section's start)
    void beginBlock(const MidiEv* ev, uint32_t n, bool playing, double tempo, double beat0)
    {
        fMqN = std::min<uint32_t>(n, kMaxEvents);
        std::copy(ev, ev + fMqN, fMq);
        fMqI = 0;
        fPlaying = playing;
        fBInc = (tempo > 0 ? tempo : 120) / (60 * fSr);
        fB0 = beat0;
        fSi = 0;
    }

    void process(float** out, uint32_t frames)
    {
        for (uint32_t i = 0; i < frames; ++i)
        {
            double l, r;
            sample(l, r);
            out[0][i] = float(l);
            out[1][i] = float(r);
        }
    }

private:
    struct Voice {
        double on = 0, g = 0, en = 0, ew = 0, n1 = 0, n2 = 0, hw = 0, p1 = 0, p2 = 0, p3 = 0, e1 = 0, e2 = 0, e3 = 0;
    };

    void drumSet(int d)
    {
        if (d == 0)
        {
            fDnF = 2500; fDnQ = 0.8; fDnT = 70; fDnL = 0.9; fDwF = 4000; fDwT = 160; fDwL = 0.45;
            fP1F = 190; fP1T = 90; fP1L = 0.3; fP2F = 330; fP2T = 60; fP2L = 0.15; fP3F = 480; fP3T = 40; fP3L = 0.06;
            fSwF = 3200; fSwQ = 0.9;
        }
        else if (d == 1)
        {
            fDnF = 900; fDnQ = 0.9; fDnT = 60; fDnL = 0.6; fDwF = 3000; fDwT = 20; fDwL = 0;
            fP1F = 82; fP1T = 350; fP1L = 0.55; fP2F = 140; fP2T = 180; fP2L = 0.2; fP3F = 225; fP3T = 90; fP3L = 0.08;
            fSwF = 1800; fSwQ = 0.8;
        }
        else if (d == 2)
        {
            fDnF = 6000; fDnQ = 1; fDnT = 50; fDnL = 0.5; fDwF = 7000; fDwT = 300; fDwL = 0.25;
            fP1F = 380; fP1T = 1600; fP1L = 0.1; fP2F = 1210; fP2T = 900; fP2L = 0.12; fP3F = 2650; fP3T = 500; fP3L = 0.07;
            fSwF = 6500; fSwQ = 1.1;
        }
        else if (d == 3)
        {
            fDnF = 7500; fDnQ = 1.2; fDnT = 45; fDnL = 0.7; fDwF = 8000; fDwT = 90; fDwL = 0.5;
            fP1F = 520; fP1T = 60; fP1L = 0.03; fP2F = 1650; fP2T = 40; fP2L = 0.03; fP3F = 3700; fP3T = 30; fP3L = 0.02;
            fSwF = 8000; fSwQ = 1.2;
        }
        else
        {
            fDnF = 700; fDnQ = 0.7; fDnT = 50; fDnL = 0.5; fDwF = 2500; fDwT = 20; fDwL = 0;
            fP1F = 105; fP1T = 280; fP1L = 0.6; fP2F = 175; fP2T = 140; fP2L = 0.22; fP3F = 260; fP3T = 70; fP3L = 0.08;
            fSwF = 2000; fSwQ = 0.8;
        }
    }

    double dcy(double ms) const { return std::exp(-6.907755278982137 / std::max(1.0, ms * (fDsc / 1000) * fSr)); }

    void svfC(double f, double q, double& k, double& a1, double& a2, double& a3) const
    {
        const double g = std::tan(kPi * (std::min(f, 0.45 * fSr) / fSr));
        k = 1 / q;
        a1 = 1 / (1 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    double prand() { return pmStep(fSeed) / 2147483648.0; }

    void tap(double g)
    {
        fTvN = fTvN >= 5 ? 0 : fTvN + 1;
        Voice& v = fV[fTvN];
        v.on = 1;
        v.g = g;
        v.en = 1;
        v.ew = 1;
        v.n1 = v.n2 = v.hw = 0;
        v.p1 = v.p2 = v.p3 = 0;
        v.e1 = fP1L;
        v.e2 = fP2L;
        v.e3 = fP3L;
    }

    double comb(int j, double x)
    {
        double* b = fRB.data() + j * fRMax;
        const int p = int(fRP[j]);
        const double y = b[p];
        fRF[j] = y + 0.35 * (fRF[j] - y);
        b[p] = x + fRF[j] * 0.74;
        fRP[j] += 1;
        if (fRP[j] >= fRL[j])
            fRP[j] = 0;
        return y;
    }

    double allpass(int j, double x)
    {
        double* b = fRB.data() + j * fRMax;
        const int p = int(fRP[j]);
        const double y = b[p];
        const double o = y - 0.5 * x;
        b[p] = x + 0.5 * o;
        fRP[j] += 1;
        if (fRP[j] >= fRL[j])
            fRP[j] = 0;
        return o;
    }

    void sample(double& outL, double& outR)
    {
        while (fMqI < fMqN && double(fMq[fMqI].offset) <= double(fSi))
        {
            const int ms = fMq[fMqI].st & 0xF0;
            const int mn = fMq[fMqI].d1;
            const int mv = fMq[fMqI].d2;
            if (ms == 0x90 && mv > 0)
            {
                const double x = 1 - fVs + fVs * (double(mv) / 127);
                if (mn < 60)
                    tap(x);
                else
                {
                    fSkN = mn;
                    fSkG = x;
                }
            }
            else if ((ms == 0x80 || ms == 0x90) && mn == fSkN)
            {
                fSkN = -1;
                fSkG = 0;
            }
            else if (ms == 0xB0 && (mn == 120 || mn == 123))
            {
                fSkN = -1;
                fSkG = 0;
            }
            ++fMqI;
        }

        // the groove: a step plays when the position enters it
        double swT = 0;
        double bb;
        if (fPlaying)
            bb = fB0 + double(fSi) * fBInc;
        else
        {
            bb = fFb;
            fFb += fBInc;
        }
        if (fPlaying && fGroove > 0 && bb >= 0)
        {
            double s, s0;
            if (patGrid == 1)
            {
                s = std::floor(bb * 3 + 0.000001);
                s0 = s / 3;
            }
            else
            {
                const double p8 = std::floor(bb * 2 + 0.000001);
                s = p8 * 2 + (bb * 2 - p8 + 0.000001 >= fSwing ? 1 : 0);
                s0 = ((int64_t(s) & 1) ? p8 + fSwing : p8) / 2;
            }
            const double pn = double(patSteps);
            const int st = int(s - std::floor(s / pn) * pn);
            if (s != fLastS)
            {
                // at a start, only when it starts on the step's beginning
                if (fLastS > -1000 || bb - s0 < 0.001)
                {
                    const double r1 = prand();
                    const double r2 = prand();
                    if (fTpOn)
                    {
                        tap(fTpG);
                        fTpOn = false;
                    }
                    if (pt[st] > 0)
                    {
                        fTpG = (pt[st] == 1 ? 0.35 : pt[st] == 2 ? 0.65 : 1) * (1 - 0.3 * fHum * r1);
                        fTpWait = std::floor(fHum * 0.015 * fSr * r2);
                        fTpOn = true;
                    }
                }
                fLastS = s;
            }
            swT = pt[16 + st] / 3;
            step = st;
        }
        else
        {
            fLastS = -1000;
            step = -1;
        }
        if (fTpOn)
        {
            if (fTpWait <= 0)
            {
                tap(fTpG);
                fTpOn = false;
            }
            else
                fTpWait -= 1;
        }
        ++fSi;

        // the circle: locked to the song while it plays, else at the tempo
        fCph = bb / fCb;
        fCph -= std::floor(fCph);

        const double nz = pmStep(fNzS) / 1073741824.0 - 1;
        const double nw = pmStep(fNwS) / 1073741824.0 - 1;

        // the taps
        double x = 0;
        for (Voice& v : fV)
        {
            if (v.on == 0)
                continue;
            const double a = nz - v.n2;
            const double b = fNbA1 * v.n1 + fNbA2 * a;
            const double c = v.n2 + fNbA2 * v.n1 + fNbA3 * a;
            v.n1 = 2 * b - v.n1;
            v.n2 = 2 * c - v.n2;
            double y = b * fDnL * v.en;
            v.hw = nz + fWk * (v.hw - nz);
            y += (nz - v.hw) * fDwL * v.ew;
            y += std::sin(2 * kPi * v.p1) * v.e1 + std::sin(2 * kPi * v.p2) * v.e2 + std::sin(2 * kPi * v.p3) * v.e3;
            v.p1 += fD1;
            v.p1 -= std::floor(v.p1);
            v.p2 += fD2;
            v.p2 -= std::floor(v.p2);
            v.p3 += fD3;
            v.p3 -= std::floor(v.p3);
            x += y * v.g;
            v.en *= fCn;
            v.ew *= fCw;
            v.e1 *= fC1;
            v.e2 *= fC2;
            v.e3 *= fC3;
            if (v.en + v.ew + v.e1 + v.e2 + v.e3 < 0.00001)
                v.on = 0;
        }
        x *= fTl;

        // the swirl: its level smoothed, the band going round with the circle
        fSwE += (std::max(swT, fSkG) - fSwE) * fKs;
        fSwGr += (std::fabs(nw) - fSwGr) * fKg;
        const double c = std::sin(2 * kPi * fCph);
        double y;
        if (fSwE > 0.00001)
        {
            const double g = std::tan(kPi * (std::min(fSwFc * std::pow(2.0, 0.5 * c), 0.45 * fSr) / fSr));
            const double a1 = 1 / (1 + g * (g + fSwK));
            const double a2 = g * a1;
            const double a3 = g * a2;
            const double a = nw - fSwIc2;
            const double b = a1 * fSwIc1 + a2 * a;
            const double d = fSwIc2 + a2 * fSwIc1 + a3 * a;
            fSwIc1 = 2 * b - fSwIc1;
            fSwIc2 = 2 * d - fSwIc2;
            y = b * fSwE * (0.6 + 0.8 * fSwGr) * fSl * 0.3;
        }
        else
        {
            y = 0;
            fSwIc1 = 0;
            fSwIc2 = 0;
        }
        const double p = 0.5 * fWd * c;
        double ol = x + y * (1 - p);
        double orr = x + y * (1 + p);

        if (fRoom > 0)
        {
            double wl = comb(0, ol) + comb(1, ol) + comb(2, ol) + comb(3, ol);
            double wr = comb(4, orr) + comb(5, orr) + comb(6, orr) + comb(7, orr);
            wl = allpass(9, allpass(8, wl));
            wr = allpass(11, allpass(10, wr));
            ol += wl * fRmWet;
            orr += wr * fRmWet;
        }
        outL = ol * fVol;
        outR = orr * fVol;
        circle = fCph;
        swirlLevel = fSwE;
    }

    double fSr = 44100;
    double fS[kNumSliders] = {};
    // drum_set
    double fDnF = 0, fDnQ = 1, fDnT = 0, fDnL = 0, fDwF = 0, fDwT = 0, fDwL = 0;
    double fP1F = 0, fP1T = 0, fP1L = 0, fP2F = 0, fP2T = 0, fP2L = 0, fP3F = 0, fP3T = 0, fP3L = 0, fSwF = 0, fSwQ = 1;
    // update
    int fGroove = 0;
    double fTr = 1, fDsc = 1, fNbK = 0, fNbA1 = 0, fNbA2 = 0, fNbA3 = 0, fWk = 0, fSwFc = 0, fSwK = 1;
    double fCn = 0, fCw = 0, fC1 = 0, fC2 = 0, fC3 = 0, fD1 = 0, fD2 = 0, fD3 = 0;
    double fSwing = 0.5, fHum = 0, fSdLast = 0, fTl = 0, fSl = 0, fCb = 2, fWd = 0, fRoom = 0, fRmWet = 0, fVs = 0,
           fVol = 1, fKs = 0, fKg = 0;
    // state
    Voice fV[kVoices];
    int fTvN = 5;
    double fSeed = 0, fNzS = 22222, fNwS = 33333, fLastS = -1000;
    bool fTpOn = false;
    double fTpWait = 0, fTpG = 0, fSwE = 0, fSwGr = 0, fSwIc1 = 0, fSwIc2 = 0;
    int fSkN = -1;
    double fSkG = 0, fCph = 0, fFb = 0;
    // the room
    int fRMax = 1;
    double fRL[12] = {}, fRP[12] = {}, fRF[12] = {};
    std::vector<double> fRB;
    // the block
    MidiEv fMq[kMaxEvents] = {};
    uint32_t fMqN = 0, fMqI = 0;
    uint32_t fSi = 0;
    bool fPlaying = false;
    double fBInc = 0, fB0 = 0;
};

} // namespace nullbrushes
