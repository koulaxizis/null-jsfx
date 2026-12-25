/*
 * NULL JSFX - Foley, framework-independent DSP core
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * A port of DATA/Effects/null_jsfx/foley.jsfx, computed in double in the EEL2 order (Bible
 * R9, B32: `/` binds tighter than `*`, `-` tighter than `+`): the six sounds (Wind, Rain, Fire,
 * Stream, Whoosh, Typewriter) from noise, sixteen event voices and two whoosh slots, the MIDI
 * keys and mod wheel, Tone, Distance and the room. Comments name the JSFX variables. Every
 * random draw is made in the JSFX's order (function arguments left to right, so the C++ draws
 * them into locals first).
 *
 * Call setSampleRate and reset (the JSFX @init), setParams and update (@slider), then per block
 * beginBlock (@block) with the block's MIDI, and process.
 */

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace nullfoley {

static constexpr double kPi = 3.141592653589793; // EEL2 $pi
static constexpr int kNumSliders = 12;
static constexpr int kMaxEvents = 256;
static constexpr int kVoices = 16;

struct MidiEv {
    uint32_t offset;
    uint8_t st, d1, d2;
};

inline double pmStep(double& s)
{
    s *= 16807.0;
    s -= std::floor(s / 2147483647.0) * 2147483647.0;
    return s;
}

class Foley {
public:
    // for the display: the Intensity playing (ie) and whether the mod wheel leads (mw_on)
    double intensity = 0.0;
    bool modWheel = false;

    void setSampleRate(double sr)
    {
        fSr = sr;
        fRMax = int(std::ceil(0.06 * sr)) + 2;
        fRB.assign(size_t(12 * fRMax), 0.0);
    }

    // the sliders as the JSFX holds them (slider1..slider12); the first call before reset()
    void setParams(const double* s)
    {
        for (int i = 0; i < kNumSliders; ++i)
            fS[i] = s[i];
    }

    // null_init()
    void reset()
    {
        for (Voice& v : fV)
            v = Voice();
        for (int j = 0; j < 12; ++j)
            fRL[j] = fRP[j] = fRF[j] = 0.0;
        std::fill(fRB.begin(), fRB.end(), 0.0);
        fSeed = fS[9] * 7919 + 17;
        fSdLast = fS[9];
        fNlS = 11111;
        fNrS = 44444;
        fEvN = 15;
        fIe = fS[2] / 100;
        fMwOn = false;
        fMwV = 0;
        fInLast = fS[2];
        fHeld = 0;
        fHeldG = 0;
        fGE = 0;
        fGs = 0.5; fGsT = 0.5; fGsN = 0;
        fFl = 0.5; fFlT = 0.5; fFlN = 0;
        fSbl = 0.5; fSblT = 0.5; fSblN = 0;
        fSbr = 0.5; fSbrT = 0.5; fSbrN = 0;
        fWl = fWr = fSl = fSr2 = Bp();
        fHl = fHr = fLl = fLr = fNh = fNhL = 0;
        fDl = fDr = fTl = fTr = 0;
        fWhK = 0;
        fWhDir = 1;
        for (Whoosh& w : fWh)
            w = Whoosh();
        fAuN = std::floor(0.05 * fSr);
        fTwK = 0;
        fTwLine = 40;
        intensity = fIe;
        modWheel = false;
    }

    // update()
    void update()
    {
        fSnd = int(fS[0]);
        fNotes = fS[1] >= 0.5;
        if (fInLast != fS[2])
        {
            fMwOn = false;
            fInLast = fS[2];
        }
        fVa = fS[3] / 100;
        fWhLen = std::max(1.0, std::floor(fS[4] / 1000 * fSr));
        fDist = fS[5] / 100;
        fWd = fS[6] / 100;
        fTone = fS[7] / 100;
        fMw = fS[8] >= 0.5;
        if (fSdLast != fS[9])
        {
            fSeed = fS[9] * 7919 + 17;
            fSdLast = fS[9];
        }
        fVs = fS[10] / 100;
        fVol = std::pow(10.0, fS[11] / 20);
        fKIe = 1 - std::exp(-1 / (0.05 * fSr));
        fKGs = 1 - std::exp(-1 / (0.35 * fSr));
        fKFl = 1 - std::exp(-1 / (0.02 * fSr));
        fKSb = 1 - std::exp(-1 / (0.008 * fSr));
        fKAt = 1 - std::exp(-1 / (0.03 * fSr));
        fKRl = 1 - std::exp(-1 / (0.3 * fSr));
        fKHp = std::exp(-2 * kPi * (std::min(1500.0, 0.45 * fSr) / fSr));
        fKLp = 1 - std::exp(-2 * kPi * (std::min(140.0, 0.45 * fSr) / fSr));
        fKD = 1 - std::exp(-2 * kPi * (std::min(20000 * std::pow(2.0, -4.5 * fDist), 0.45 * fSr) / fSr));
        fKT = 1 - std::exp(-2 * kPi * (std::min(800.0, 0.45 * fSr) / fSr));
        fGLo = std::pow(2.0, -0.75 * fTone);
        fGHi = std::pow(2.0, 0.75 * fTone);
        fGD = 1 - 0.5 * fDist;
        fRmWet = 0.3 * fDist;
        static const double kLen[12] = { 29.7, 37.1, 41.1, 43.7, 30.5, 36.6, 40.3, 44.9, 5.1, 1.7, 5.6, 1.9 };
        for (int j = 0; j < 12; ++j)
        {
            const double x = kLen[j] * fSr;
            fRL[j] = std::max(1.0, std::min(double(fRMax - 1), std::floor(x / 1000)));
            if (fRP[j] >= fRL[j])
                fRP[j] = 0;
        }
    }

    // @block: the MIDI of the block
    void beginBlock(const MidiEv* ev, uint32_t n)
    {
        fMqN = std::min<uint32_t>(n, kMaxEvents);
        std::copy(ev, ev + fMqN, fMq);
        fMqI = 0;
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
        intensity = fIe;
        modWheel = fMwOn;
    }

private:
    struct Voice {
        double on = 0, wait = 0, amp = 0, ek = 0, ph = 0, f = 0, fs = 0, sn = 0, nn = 0, gl = 0, gr = 0;
    };
    struct Bp {
        double s1 = 0, s2 = 0;
    };
    struct Whoosh {
        double t = -1, g = 0, d = 1, s1 = 0, s2 = 0;
    };

    double prand() { return pmStep(fSeed) / 2147483648.0; }

    // ev(wait, amp, ms, hz, fs, sn, nn, p)
    void ev(double wait, double amp, double ms, double hz, double fs, double sn, double nn, double p)
    {
        fEvN = fEvN >= 15 ? 0 : fEvN + 1;
        Voice& v = fV[fEvN];
        v.on = 1;
        v.wait = wait;
        v.amp = amp;
        v.ek = std::exp(-6.907755278982137 / std::max(1.0, ms / 1000 * fSr));
        v.ph = 0;
        v.f = std::min(0.45, hz / fSr);
        v.fs = fs;
        v.sn = sn;
        v.nn = nn;
        v.gl = 0.5 - 0.5 * p * fWd;
        v.gr = 0.5 + 0.5 * p * fWd;
    }

    // whoosh(g)
    void whoosh(double g)
    {
        fWhK = 1 - fWhK;
        Whoosh& w = fWh[fWhK != 0 ? 1 : 0];
        w.t = 0;
        w.g = g;
        w.d = fWhDir;
        w.s1 = 0;
        w.s2 = 0;
        fWhDir = -fWhDir;
    }

    // key(g, space)
    void key(double g, bool space)
    {
        const double p = prand() * 2 - 1;
        ev(0, g * 0.9, 3, 0, 1, 0, 1, p);
        const double hz = space ? 90 : 160 + 60 * prand();
        ev(0, g * (space ? 0.8 : 0.45), space ? 30 : 16, hz, 0.9995, 1, 0, p);
        ev(std::floor((0.018 + 0.012 * prand()) * fSr), g * 0.3, 4, 0, 1, 0, 1, p);
    }

    // bell(g)
    void bell(double g)
    {
        ev(0, g * 0.35, 700, 2093, 1, 1, 0, 0.6);
        ev(0, g * 0.15, 400, 2960, 1, 1, 0, 0.6);
        double i = 1;
        for (int n = 0; n < 9; ++n)
        {
            ev(std::floor((0.12 + i * 0.032) * fSr), g * 0.3, 5, 0, 1, 0, 1, 0.6 - i * 0.12);
            i += 1;
        }
    }

    // bp_run(x, g, k)
    static double bpRun(Bp& b, double x, double g, double k)
    {
        const double a1 = 1 / (1 + g * (g + k));
        const double a2 = g * a1;
        const double a3 = g * a2;
        const double v3 = x - b.s2;
        const double v1 = a1 * b.s1 + a2 * v3;
        const double v2 = b.s2 + a2 * b.s1 + a3 * v3;
        b.s1 = 2 * v1 - b.s1;
        b.s2 = 2 * v2 - b.s2;
        return v1;
    }

    double comb(int j, double x)
    {
        double* b = fRB.data() + j * fRMax;
        const int p = int(fRP[j]);
        const double y = b[p];
        fRF[j] = y + 0.35 * (fRF[j] - y);
        b[p] = x + fRF[j] * 0.8;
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

    // a whoosh slot's sample (wh0_* / wh1_*)
    void runWhoosh(Whoosh& w, double nl, double& yl, double& yr)
    {
        if (w.t < 0)
            return;
        const double x = w.t / fWhLen;
        const double e = std::sin(kPi * x);
        const double g = std::tan(kPi * (std::min(250 * (1 + 9 * e) * (0.6 + 0.8 * fIe), 0.45 * fSr) / fSr));
        const double a1 = 1 / (1 + g * (g + 1));
        const double a2 = g * a1;
        const double a3 = g * a2;
        const double v3 = nl - w.s2;
        const double v1 = a1 * w.s1 + a2 * v3;
        const double v2 = w.s2 + a2 * w.s1 + a3 * v3;
        w.s1 = 2 * v1 - w.s1;
        w.s2 = 2 * v2 - w.s2;
        const double y = v1 * e * e * w.g * (0.5 + 0.5 * fIe) * 1.4;
        const double p = w.d * fWd * (2 * x - 1);
        yl += y * (0.5 - 0.5 * p);
        yr += y * (0.5 + 0.5 * p);
        w.t += 1;
        if (w.t >= fWhLen)
            w.t = -1;
    }

    // a movement: a target drawn every few ms, the value gliding to it (gs, fl, sbl, sbr)
    void move(double& v, double& t, double& n, double lo, double span, double k)
    {
        if (n <= 0)
        {
            t = prand();
            n = std::floor((lo + span * prand()) * fSr);
        }
        else
            n -= 1;
        v += (t - v) * k;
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
                fHeld += 1;
                fHeldG = x;
                if (fSnd == 4)
                    whoosh(x);
                else if (fSnd == 5)
                {
                    if (mn >= 84)
                        bell(x);
                    else
                        key(x, mn < 48);
                }
            }
            else if (ms == 0x80 || ms == 0x90)
                fHeld = std::max(0.0, fHeld - 1);
            else if (ms == 0xB0)
            {
                if (mn == 1 && fMw)
                {
                    fMwOn = true;
                    fMwV = double(mv) / 127;
                }
                if (mn == 120 || mn == 123)
                    fHeld = 0;
            }
            ++fMqI;
        }
        fSi += 1;

        fIe += ((fMwOn ? fMwV : fS[2] / 100) - fIe) * fKIe;
        const double gt = fNotes ? (fHeld > 0 ? fHeldG : 0) : 1;
        fGE += (gt - fGE) * (gt > fGE ? fKAt : fKRl);

        move(fGs, fGsT, fGsN, 0.4, 1.2, fKGs);
        move(fFl, fFlT, fFlN, 0.03, 0.07, fKFl);
        move(fSbl, fSblT, fSblN, 0.025, 0.055, fKSb);
        move(fSbr, fSbrT, fSbrN, 0.025, 0.055, fKSb);
        const double md = 1 + fVa * (fGs - 0.5) * 1.2;

        pmStep(fNlS);
        const double nl = fNlS / 1073741824 - 1;
        pmStep(fNrS);
        const double nr = fNrS / 1073741824 - 1;
        fNhL = nl + fKHp * (fNhL - nl);
        fNh = nl - fNhL;
        fLl += (nl - fLl) * fKLp;
        fLr += (nr - fLr) * fKLp;

        double yl = 0, yr = 0;
        const double u = prand();
        if (fSnd == 1)
        {
            if (u < (20 + 600 * fIe) * (md / fSr) * fGE)
            {
                const double r1 = prand(), r2 = prand();
                const double amp = (0.15 + 0.85 * r1 * r2) * 0.5;
                const double ms = 2 + 4 * prand();
                const double hz = 1800 + 4200 * prand();
                const double p = prand() * 2 - 1;
                ev(0, amp, ms, hz, 0.99995, 1, 0.3, p);
            }
        }
        else if (fSnd == 2)
        {
            if (u < (4 + 90 * fIe) * (md / fSr) * fGE)
            {
                if (prand() < 0.12)
                {
                    const double amp = 0.6 + 0.4 * prand();
                    const double hz = 220 + 200 * prand();
                    const double p = prand() * 2 - 1;
                    ev(0, amp, 18, hz, 0.9997, 1, 0.5, p);
                }
                else
                {
                    const double r1 = prand(), r2 = prand(), r3 = prand();
                    const double amp = 0.2 + 0.8 * r1 * r2 * r3;
                    const double ms = 0.6 + 2.4 * prand();
                    const double p = prand() * 2 - 1;
                    ev(0, amp, ms, 0, 1, 0, 1, p);
                }
            }
        }
        else if (fSnd == 3)
        {
            if (u < (8 + 40 * fIe) * (md / fSr) * fGE)
            {
                const double amp = 0.15 + 0.2 * prand();
                const double hz = 300 + 600 * prand();
                const double p = prand() * 2 - 1;
                ev(0, amp, 18, hz, 1.00012, 1, 0, p);
            }
        }
        else if (fSnd == 4)
        {
            if (!fNotes)
            {
                if (fAuN <= 0)
                {
                    whoosh(1);
                    fAuN = std::floor(fWhLen * (1.5 + 2 * (1 - fIe)) * (1 + fVa * (prand() - 0.5)));
                }
                else
                    fAuN -= 1;
            }
        }
        else if (fSnd == 5)
        {
            if (!fNotes)
            {
                if (fAuN <= 0)
                {
                    fTwK += 1;
                    if (fTwK >= fTwLine)
                    {
                        bell(1);
                        fTwK = 0;
                        fTwLine = 30 + std::floor(prand() * 25);
                        fAuN = std::floor(0.9 * fSr);
                    }
                    else
                    {
                        const double g = 0.6 + 0.4 * prand();
                        const bool space = prand() < 0.15;
                        key(g, space);
                        fAuN = std::floor(fSr / (2 + 8 * fIe) * (1 + fVa * (prand() - 0.5) * 1.2));
                    }
                }
                else
                    fAuN -= 1;
            }
        }

        if (fSnd == 0)
        {
            const double f = (250 + 1250 * fIe) * std::pow(2.0, 1.2 * fVa * (fGs - 0.5));
            const double g = std::tan(kPi * (std::min(f, 0.45 * fSr) / fSr));
            const double k = 1 / (1.5 + 3 * fIe);
            const double a = (0.25 + 0.35 * fIe) * md * fGE;
            yl = bpRun(fWl, nl, g, k) * a * 0.9 + fLl * 0.6 * a;
            yr = bpRun(fWr, nr, g, k) * a * 0.9 + fLr * 0.6 * a;
        }
        else if (fSnd == 1)
        {
            fHl = nl + fKHp * (fHl - nl);
            fHr = nr + fKHp * (fHr - nr);
            const double a = (0.04 + 0.08 * fIe) * fGE;
            yl = (nl - fHl) * a;
            yr = (nr - fHr) * a;
        }
        else if (fSnd == 2)
        {
            const double a = (0.25 + 0.5 * fIe) * md * (0.6 + 0.8 * fFl) * fGE;
            yl = fLl * a;
            yr = fLr * a;
        }
        else if (fSnd == 3)
        {
            const double a = (0.3 + 0.5 * fIe) * fGE;
            double g = std::tan(kPi * (std::min(400 + 1400 * fSbl, 0.45 * fSr) / fSr));
            yl = bpRun(fSl, nl, g, 1.0 / 6) * a * 0.8 + fLl * 0.3 * a;
            g = std::tan(kPi * (std::min(400 + 1400 * fSbr, 0.45 * fSr) / fSr));
            yr = bpRun(fSr2, nr, g, 1.0 / 6) * a * 0.8 + fLr * 0.3 * a;
        }

        runWhoosh(fWh[0], nl, yl, yr);
        runWhoosh(fWh[1], nl, yl, yr);

        {
            const double x = 0.5 + 0.5 * fWd;
            const double y = 0.5 - 0.5 * fWd;
            const double a = yl * x + yr * y;
            yr = yr * x + yl * y;
            yl = a;
        }

        for (Voice& v : fV)
        {
            if (v.on == 0)
                continue;
            if (v.wait > 0)
                v.wait -= 1;
            else
            {
                const double y = v.amp * (v.sn * std::sin(2 * kPi * v.ph) + v.nn * fNh);
                v.ph += v.f;
                v.ph -= std::floor(v.ph);
                v.f = std::min(0.45, v.f * v.fs);
                v.amp *= v.ek;
                yl += y * v.gl;
                yr += y * v.gr;
                if (v.amp < 0.00001)
                    v.on = 0;
            }
        }

        fTl += (yl - fTl) * fKT;
        fTr += (yr - fTr) * fKT;
        yl = fTl * fGLo + (yl - fTl) * fGHi;
        yr = fTr * fGLo + (yr - fTr) * fGHi;
        fDl += (yl - fDl) * fKD;
        fDr += (yr - fDr) * fKD;
        double ol = fDl * fGD;
        double orr = fDr * fGD;
        if (fRmWet > 0)
        {
            double wl0 = comb(0, ol) + comb(1, ol) + comb(2, ol) + comb(3, ol);
            double wr0 = comb(4, orr) + comb(5, orr) + comb(6, orr) + comb(7, orr);
            wl0 = allpass(9, allpass(8, wl0));
            wr0 = allpass(11, allpass(10, wr0));
            ol += wl0 * fRmWet;
            orr += wr0 * fRmWet;
        }
        outL = ol * fVol;
        outR = orr * fVol;
    }

    double fSr = 44100;
    int fRMax = 1;
    std::vector<double> fRB;
    double fRL[12] = {}, fRP[12] = {}, fRF[12] = {};
    double fS[kNumSliders] = {};
    Voice fV[kVoices];
    Whoosh fWh[2];
    Bp fWl, fWr, fSl, fSr2;
    MidiEv fMq[kMaxEvents] = {};
    uint32_t fMqN = 0, fMqI = 0;
    double fSi = 0;
    double fSeed = 0, fSdLast = 0, fNlS = 0, fNrS = 0;
    int fEvN = 15;
    double fIe = 0, fMwV = 0, fInLast = 0, fHeld = 0, fHeldG = 0, fGE = 0;
    bool fMwOn = false;
    double fGs = 0.5, fGsT = 0.5, fGsN = 0, fFl = 0.5, fFlT = 0.5, fFlN = 0;
    double fSbl = 0.5, fSblT = 0.5, fSblN = 0, fSbr = 0.5, fSbrT = 0.5, fSbrN = 0;
    double fHl = 0, fHr = 0, fLl = 0, fLr = 0, fNh = 0, fNhL = 0;
    double fDl = 0, fDr = 0, fTl = 0, fTr = 0;
    int fWhK = 0;
    double fWhDir = 1;
    double fAuN = 0, fTwK = 0, fTwLine = 40;
    // update()
    int fSnd = 0;
    bool fNotes = false, fMw = true;
    double fVa = 0, fWhLen = 1, fDist = 0, fWd = 0, fTone = 0, fVs = 0, fVol = 1;
    double fKIe = 0, fKGs = 0, fKFl = 0, fKSb = 0, fKAt = 0, fKRl = 0, fKHp = 0, fKLp = 0, fKD = 0, fKT = 0;
    double fGLo = 1, fGHi = 1, fGD = 1, fRmWet = 0;
};

} // namespace nullfoley
