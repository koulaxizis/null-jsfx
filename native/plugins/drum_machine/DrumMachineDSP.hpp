/*
 * NULL JSFX - Drum Machine, framework-independent DSP core
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * A port of DATA/Effects/null_jsfx/drum_machine.jsfx, computed in double like EEL2 and in the
 * same order: ten synthesized voices, the 16-step sequencer that follows the host's transport,
 * and MIDI notes on the General MIDI drum map. Comments name the JSFX variables.
 *
 * Call setSampleRate (the JSFX @init), setParams (@slider), then per block beginBlock (@block)
 * with the block's note-ons, and process. process writes eight outputs (the JSFX's pins): the
 * main pair, then with Outputs Groups the snare, hats and perc pairs (silent with Outputs Main).
 */

#pragma once

#include "DrumMachinePatterns.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace nulldrum {

static constexpr double kPi = 3.141592653589793; // EEL2 $pi
static constexpr int kNumSliders = 64;
static constexpr int kNumOutputs = 8;
static constexpr int kMaxNotes = 128;
// after 4.7: the User pattern's step conditions (kTracks x kSteps, 0 Always, 1 1:2, 2 2:2, 3 1:4,
// 4 2:4, 5 3:4, 6 4:4, 7 Fill, 8 Not Fill, 9 First, 10 Not First), its ratchets (the hits after
// the first, 0..3) and its track speeds (0 x1, 1 x1/2, 2 x1.5, 3 x2): the JSFX's STC, STR, SPD
static constexpr int kStepCond = 0;
static constexpr int kStepRatchet = kTracks * kSteps;
static constexpr int kStepSpeed = 2 * kTracks * kSteps;
static constexpr int kStepsSize = 2 * kTracks * kSteps + kTracks; // 330

// state-variable filter (TPT), as svf_set / svf in the JSFX
struct Svf {
    double g = 0, k = 0, a1 = 0, a2 = 0, a3 = 0, s1 = 0, s2 = 0, lp = 0, bp = 0, hp = 0;

    void set(double fc, double q, double sr)
    {
        g = std::tan(kPi * (std::min(fc, 0.45 * sr) / sr));
        k = 1 / q;
        a1 = 1 / (1 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    void run(double x)
    {
        const double v3 = x - s2;
        const double v1 = a1 * s1 + a2 * v3;
        const double v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2 * v1 - s1;
        s2 = 2 * v2 - s2;
        lp = v2;
        bp = v1;
        hp = x - k * v1 - v2;
    }
};

inline double blep(double t, double dt)
{
    if (t < dt)
    {
        t /= dt;
        return t + (t - t * t - 1);
    }
    if (t > 1 - dt)
    {
        t = (t - 1) / dt;
        return t * t + t + t + 1;
    }
    return 0;
}

// band-limited square (PolyBLEP) at phase p with phase step dt
inline double square(double p, double dt)
{
    double q = p + 0.5;
    q -= std::floor(q);
    return (p < 0.5 ? 1 : -1) + (blep(p, dt) - blep(q, dt));
}

// the TR-808 metal: six squares
struct Metal {
    double d1 = 0, d2 = 0, d3 = 0, d4 = 0, d5 = 0, d6 = 0;
    double p1 = 0, p2 = 0, p3 = 0, p4 = 0, p5 = 0, p6 = 0;

    void set(double r, double sr)
    {
        d1 = 205.3 * (r / sr); d2 = 304.4 * (r / sr); d3 = 369.6 * (r / sr);
        d4 = 522.7 * (r / sr); d5 = 540 * (r / sr); d6 = 800 * (r / sr);
    }
    void reset() { p1 = 0; p2 = 0.13; p3 = 0.29; p4 = 0.41; p5 = 0.57; p6 = 0.73; }
    double run()
    {
        const double y = square(p1, d1) + square(p2, d2) + square(p3, d3)
                       + square(p4, d4) + square(p5, d5) + square(p6, d6);
        p1 += d1; p1 -= std::floor(p1);
        p2 += d2; p2 -= std::floor(p2);
        p3 += d3; p3 -= std::floor(p3);
        p4 += d4; p4 -= std::floor(p4);
        p5 += d5; p5 -= std::floor(p5);
        p6 += d6; p6 -= std::floor(p6);
        return y / 6;
    }
};

struct Tom {
    double f0 = 0, sw = 0, pc = 0, ac = 0, nc = 0;
    double ph = 0, env = 0, pe = 0, ne = 0;
    bool on = false;

    void trig(double v) { ph = 0; env = v; pe = 1; ne = v; on = true; }
    double run(double n, double sr)
    {
        double y = 0;
        if (on)
        {
            ph += f0 * ((1 + sw * pe) / sr);
            ph -= std::floor(ph);
            y = std::sin(2 * kPi * ph) * env + n * 0.08 * ne;
            pe *= pc;
            env *= ac;
            ne *= nc;
            if (env < 0.000001)
                on = false;
        }
        return y;
    }
};

struct Note {
    uint32_t offset;
    int note;
    double vel;
};

class DrumMachine {
public:
    DrumMachine()
    {
        defaultUser(fUser);
        defaultSong(fSong);
        for (int k = 1; k <= kNumFactory; ++k)
            factory(k, fFactory[k - 1], fFactory[k - 1] + kPatternSize);
        for (int i = 0; i < kNumSliders; ++i)
            fSl[i] = 0;
    }

    // @init: the sample rate, every voice quiet, the sequencer waiting for the next step
    void setSampleRate(double sr)
    {
        fSr = sr;
        reset();
    }

    // what null_init() resets (the JSFX's null_tr() runs it at every transport start, Bible II.1)
    void reset()
    {
        kOn = sOn = cOn = rOn = hOn = oOn = bOn = yOn = false;
        lt.on = ht.on = false;
        std::fill(fPend, fPend + kTracks, 0.0);
        std::fill(fRn, fRn + kTracks, 0.0);
        std::fill(fFs, fFs + kTracks, false);
        fLastS = fLastH = fLast3 = -1000;
        fSeed = 22222;
        grPh = 0; grHl = grHr = 0;
        std::fill(grH, grH + kNumOutputs, 0.0);
        prX = 0;
        songK = 0;
        fillMode = 0;
        fCyc = -1000000;
        fReqF = fReqE = false;
        // every voice as constructed (filters, envelopes, phases, coefficients): REAPER resets the
        // CLAP at every Play and render and the JSFX's null_init() clears them the same way; the next
        // setParams and hit set the coefficients again (Bible II.1)
        kF0 = kSw = kPc = kAc = kCc = kCl = kPh = kEnv = kPe = kCe = 0;
        sF1 = sF2 = sPc = sBc = sNc = sBg = sNg = sPh1 = sPh2 = sPe = sBe = sNe = 0;
        cPer = cBc = cTc = cTail = cT = cEnv = cVel = 0;
        rD1 = rD2 = rD3 = rC = rM = rPh1 = rPh2 = rPh3 = rEnv = 0;
        hMx = hC = hEnv = 0;
        oMx = oC = oKc = oEnv = 0;
        oChoke = false;
        bD1 = bD2 = bC1 = bC2 = bP1 = bP2 = bE1 = bE2 = 0;
        yMx = yC = yEnv = 0;
        sHp = cBp = hBp = hHp = oBp = oHp = bBp = yBp = yHp = Svf();
        hM = oM = yM = Metal();
        lt = ht = Tom();
    }

    // @slider, from the 64 slider values in order
    void setParams(const double* v)
    {
        std::copy(v, v + kNumSliders, fSl);
        const double sr = fSr;
        auto dcy = [sr](double tau) { return std::exp(-1 / (tau * sr)); };
        const double* s = fSl - 1; // s[n] = slider n

        fPat = std::floor(s[1] + 0.5);
        fSw = s[2] / 100;
        fAcc = s[3] / 100;
        fDrv = s[4] / 100;
        fDrvG = 1 + 3 * fDrv;
        fGrit = s[5] / 100;
        grStep = 48000 * (std::pow(1.0 / 6, fGrit) / sr);
        grQ = std::pow(2.0, 15 - 11 * fGrit);
        fVol = std::pow(10.0, s[6] / 20);

        // Probability (accented steps always play), Seed, Generate, Kit, Outputs
        fProb = s[57] / 100;
        if (std::fabs(s[58] - prLast) >= 0.00001) // EEL2 != is fuzzy
        {
            prX = 0;
            prLast = s[58];
        }
        fSeedV = std::max(1.0, std::floor(s[58] + 0.5));
        fGenOn = s[59] >= 0.5;
        if (fGenOn)
            generate(fGen, fSeedV, s[60], s[61]);
        fKit = std::max(0.0, std::min(double(kNumKits), std::floor(s[62] + 0.5)));
        fOuts = s[63] >= 0.5;
        fSongOn = s[64] >= 0.5;
        // a slider value with the Kit's offset (Manual: the value itself)
        const int kit = int(fKit);
        auto kp = [s, kit](int n, int t, int j, double lo, double hi) {
            return kit > 0 ? std::max(lo, std::min(hi, s[n] + kKits[kit - 1][t][j])) : s[n];
        };

        double r, d, o;
        panSet(0, kp(7, 0, 0, -40, 6), s[11]);
        kF0 = 48 * std::pow(2.0, kp(8, 0, 1, -12, 12) / 12);
        d = kp(9, 0, 2, 0, 100) / 100; o = kp(10, 0, 3, 0, 100) / 100;
        kSw = 1.5 + 4 * o;
        kPc = dcy(0.008 + 0.012 * (1 - o));
        kAc = dcy(0.06 + 1.4 * d * d);
        kCc = dcy(0.0015);
        kCl = 0.6 * o;

        panSet(1, kp(12, 1, 0, -40, 6), s[16]);
        r = std::pow(2.0, kp(13, 1, 1, -12, 12) / 12);
        d = kp(14, 1, 2, 0, 100) / 100; o = kp(15, 1, 3, 0, 100) / 100;
        sF1 = 185 * r; sF2 = 330 * r;
        sPc = dcy(0.012);
        sBc = dcy(0.02 + 0.12 * d);
        sNc = dcy(0.03 + 0.05 * d + 0.25 * d * d);
        sBg = 1 - 0.7 * o; sNg = 0.3 + 0.7 * o;
        sHp.set(1800 * r, 0.7, sr);

        panSet(2, kp(17, 2, 0, -40, 6), s[21]);
        r = std::pow(2.0, kp(18, 2, 1, -12, 12) / 12);
        d = kp(19, 2, 2, 0, 100) / 100; o = kp(20, 2, 3, 0, 100) / 100;
        cBp.set(1100 * r, 1.6, sr);
        cPer = std::floor(0.011 * sr);
        cBc = dcy(0.0045);
        cTc = dcy(0.05 + 0.05 * d + 0.5 * d * d);
        cTail = 0.25 + 0.75 * o;

        panSet(3, kp(22, 3, 0, -40, 6), s[26]);
        r = std::pow(2.0, kp(23, 3, 1, -12, 12) / 12);
        d = kp(24, 3, 2, 0, 100) / 100; o = kp(25, 3, 3, 0, 100) / 100;
        rD1 = 480 * (r / sr); rD2 = 1650 * (r / sr); rD3 = 2500 * (r / sr);
        rC = dcy(0.006 + 0.06 * d);
        rM = o;

        panSet(4, kp(27, 4, 0, -40, 6), s[31]);
        r = std::pow(2.0, kp(28, 4, 1, -12, 12) / 12);
        d = kp(29, 4, 2, 0, 100) / 100;
        hMx = kp(30, 4, 3, 0, 100) / 100;
        hM.set(r, sr);
        hBp.set(9000 * r, 1.2, sr);
        hHp.set(6500 * r, 0.7, sr);
        hC = dcy(0.008 + 0.07 * d);

        panSet(5, kp(32, 5, 0, -40, 6), s[36]);
        r = std::pow(2.0, kp(33, 5, 1, -12, 12) / 12);
        d = kp(34, 5, 2, 0, 100) / 100;
        oMx = kp(35, 5, 3, 0, 100) / 100;
        oM.set(r, sr);
        oBp.set(9000 * r, 1.2, sr);
        oHp.set(6500 * r, 0.7, sr);
        oC = dcy(0.06 + 0.05 * d + 0.9 * d * d);
        oKc = dcy(0.004);

        panSet(6, kp(37, 6, 0, -40, 6), s[41]);
        tomSet(lt, 95 * std::pow(2.0, kp(38, 6, 1, -12, 12) / 12), kp(39, 6, 2, 0, 100) / 100, kp(40, 6, 3, 0, 100) / 100);
        panSet(7, kp(42, 7, 0, -40, 6), s[46]);
        tomSet(ht, 165 * std::pow(2.0, kp(43, 7, 1, -12, 12) / 12), kp(44, 7, 2, 0, 100) / 100, kp(45, 7, 3, 0, 100) / 100);

        panSet(8, kp(47, 8, 0, -40, 6), s[51]);
        r = std::pow(2.0, kp(48, 8, 1, -12, 12) / 12);
        d = kp(49, 8, 2, 0, 100) / 100; o = kp(50, 8, 3, 0, 100) / 100;
        bD1 = 540 * (r / sr); bD2 = 800 * (r / sr);
        bBp.set((600 + 1800 * o) * r, 2.5, sr);
        bC1 = dcy(0.012);
        bC2 = dcy(0.04 + 0.4 * d);

        panSet(9, kp(52, 9, 0, -40, 6), s[56]);
        r = std::pow(2.0, kp(53, 9, 1, -12, 12) / 12);
        d = kp(54, 9, 2, 0, 100) / 100; o = kp(55, 9, 3, 0, 100) / 100;
        yM.set(r * 1.18, sr);
        yBp.set((5000 + 4000 * o) * r, 0.8, sr);
        yHp.set(4000 * r, 0.7, sr);
        yC = dcy(0.25 + 0.2 * d + 2.2 * d * d);
        yMx = 0.15 + 0.6 * o;
    }

    // the User pattern (kPatternSize values)
    double* user() { return fUser; }
    const double* user() const { return fUser; }

    // the song (kSongSize values)
    double* song() { return fSong; }

    // the User pattern's conditions, ratchets and speeds (kStepsSize values, after 4.7)
    double* steps() { return fSteps; }
    const double* steps() const { return fSteps; }

    // @block: the note-ons of the block (offsets within it, velocity 0..1), the transport
    void beginBlock(const Note* notes, uint32_t count, bool playing, double tempo, double beatPos, double origin = 0)
    {
        fNumNotes = std::min<uint32_t>(count, kMaxNotes);
        std::copy(notes, notes + fNumNotes, fNotes);
        fNoteIdx = 0;
        // the song's sections up to the first End (none: Song Off) and its length in bars
        fSongN = 0;
        fSongLen = 0;
        if (fSongOn)
        {
            for (int k = 0; k < kSongSections; ++k)
                if (fSong[k] >= 1 && fSongN == k)
                    ++fSongN;
            for (int k = 0; k < fSongN; ++k)
            {
                fSong[kSongSections + k] = std::max(1.0, std::min(16.0, std::floor(fSong[kSongSections + k] + 0.5)));
                fSongLen += fSong[kSongSections + k];
            }
        }
        fSeqOn = playing && (fPat > 0 || fSongN > 0);
        if (!fSeqOn)
        {
            fLastS = fLastH = fLast3 = -1000;
            songK = 0;
            fillMode = 0;
            fCyc = -1000000;
            fReqF = fReqE = false;
            std::fill(fFs, fFs + kTracks, false);
            std::fill(fRn, fRn + kTracks, 0.0);
        }
        // the User pattern: Fill or Not Fill steps (its own fill), tracks at x1.5 or x2 (after 4.7)
        fUf = fXs = false;
        for (int k = 0; k < kTracks * kSteps; ++k)
            if (fSteps[kStepCond + k] >= 7 && fSteps[kStepCond + k] <= 8 && fUser[k] > 0)
                fUf = true;
        for (int t = 0; t < kTracks; ++t)
            if (fSteps[kStepSpeed + t] >= 2)
                fXs = true;
        fPb = fGenOn && fPat > 0 ? fGen : fPat <= 1 ? fUser : fFactory[int(fPat) - 2];
        fInc = tempo / (60 * fSr);
        // the pattern starts again at every change of time signature (Π14); the song counts its bars
        // from the start of the project
        fB0 = fSongN > 0 ? beatPos : beatPos - origin;
        fFlamN = std::max(1.0, std::floor(0.018 * fSr));
        fRollN = std::max(1.0, std::floor(7.5 / tempo * fSr));
        fSi = 0;
    }

    void trig(int t, double v)
    {
        ++hits[t];
        switch (t)
        {
        case 0: kPh = 0; kEnv = v; kPe = 1; kCe = v; kOn = true; break;
        case 1: sPh1 = 0; sPh2 = 0; sPe = 1; sBe = v; sNe = v; sOn = true; break;
        case 2: cT = 0; cEnv = 1; cVel = v; cOn = true; break;
        case 3: rPh1 = 0; rPh2 = 0; rPh3 = 0; rEnv = v; rOn = true; break;
        case 4: hM.reset(); hEnv = v; hOn = true; oChoke = true; break;
        case 5: oM.reset(); oEnv = v; oOn = true; oChoke = false; break;
        case 6: lt.trig(v); break;
        case 7: ht.trig(v); break;
        case 8: bP1 = 0; bP2 = 0.25; bE1 = 0.7 * v; bE2 = 0.3 * v; bOn = true; break;
        case 9: yM.reset(); yEnv = v; yOn = true; break;
        default: break;
        }
    }

    // General MIDI drum notes to voices
    void noteOn(int n, double v)
    {
        // A1 and A#1 ask for a fill and an ending (4.7)
        if (n == 33) fReqF = true;
        else if (n == 34) fReqE = true;
        else if (n == 35 || n == 36) trig(0, v);
        else if (n == 38 || n == 40) trig(1, v);
        else if (n == 39) trig(2, v);
        else if (n == 37) trig(3, v);
        else if (n == 42 || n == 44) trig(4, v);
        else if (n == 46) trig(5, v);
        else if (n == 41 || n == 43 || n == 45) trig(6, v);
        else if (n == 47 || n == 48 || n == 50) trig(7, v);
        else if (n == 56) trig(8, v);
        else if (n == 49 || n == 51 || n == 52 || n == 55 || n == 57 || n == 59) trig(9, v);
    }

    // outs: kNumOutputs channels
    template <typename T>
    void process(T* const* outs, uint32_t frames)
    {
        const double sr = fSr;
        for (uint32_t i = 0; i < frames; ++i)
        {
            while (fNoteIdx < fNumNotes && fNotes[fNoteIdx].offset <= fSi)
            {
                noteOn(fNotes[fNoteIdx].note, fNotes[fNoteIdx].vel);
                ++fNoteIdx;
            }

            // delayed hits (flam, roll)
            for (int t = 0; t < kTracks; ++t)
            {
                if (fPend[t] > 0)
                {
                    fPend[t] -= 1;
                    if (fPend[t] < 0.5)
                        trig(t, fPVel[t]);
                }
            }

            // sixteenths, the odd ones moved later by Swing
            if (fSeqOn)
            {
                const double bb = fB0 + fSi * fInc;
                if (bb >= 0)
                {
                    // the ratchets' further hits (after 4.7), each when the position reaches it
                    for (int t = 0; t < kTracks; ++t)
                        if (fRn[t] > 0 && bb + 0.000001 >= fRs[t] + fRk[t] * fRl[t])
                        {
                            trig(t, fRv[t]);
                            fRv[t] *= 0.8;
                            fRk[t] += 1;
                            fRn[t] -= 1;
                        }
                    const double p8 = std::floor(bb * 2 + 0.000001);
                    const double s = p8 * 2 + (bb * 2 - p8 + 0.000001 >= fSw ? 1 : 0);
                    if (s != fLastS)
                    {
                        const bool odd = (int64_t(s) & 1) != 0;
                        if (fLastS > -1000 || bb - (odd ? p8 + fSw : p8) / 2 < 0.001)
                            playStep(s);
                        fLastS = s;
                    }
                    // tracks at x2 step at every half sixteenth (Swing keeps its share), at x1.5 on
                    // the sixteenth triplets (after 4.7)
                    if (fXs)
                    {
                        const bool odd = (int64_t(s) & 1) != 0;
                        const double m = (odd ? 1 + fSw : fSw) / 2;
                        const double h = s * 2 + (bb * 2 - p8 + 0.000001 >= m ? 1 : 0);
                        if (h != fLastH)
                        {
                            const bool hodd = (int64_t(h) & 1) != 0;
                            if (fLastH > -1000 || bb - (hodd ? p8 + m : odd ? p8 + fSw : p8) / 2 < 0.001)
                                playFast(h, 3, (hodd ? p8 + m : odd ? p8 + fSw : p8) / 2, (odd ? 1 - fSw : fSw) / 4);
                            fLastH = h;
                        }
                        const double h3 = std::floor(bb * 6 + 0.000001);
                        if (h3 != fLast3)
                        {
                            if (fLast3 > -1000 || bb * 6 - h3 < 0.006)
                                playFast(h3, 2, h3 / 6, 1.0 / 6);
                            fLast3 = h3;
                        }
                    }
                }
            }
            step = fSeqOn ? fLastS : -1;
            fSi += 1;

            fSeed *= 16807;
            fSeed -= std::floor(fSeed / 2147483647) * 2147483647;
            const double nz = fSeed / 1073741824 - 1;
            double outl = 0, outr = 0, y;

            if (kOn)
            {
                kPh += kF0 * ((1 + kSw * kPe) / sr);
                kPh -= std::floor(kPh);
                y = std::sin(2 * kPi * kPh) * kEnv + nz * kCe * kCl;
                kPe *= kPc; kEnv *= kAc; kCe *= kCc;
                if (kEnv < 0.000001) kOn = false;
                y *= 0.45 * fVl[0]; outl += y * fVpl[0]; outr += y * fVpr[0];
            }
            if (fOuts) { fGo[0] = outl; fGo[1] = outr; outl = outr = 0; }

            if (sOn)
            {
                sPh1 += sF1 * ((1 + 0.6 * sPe) / sr); sPh1 -= std::floor(sPh1);
                sPh2 += sF2 * ((1 + 0.6 * sPe) / sr); sPh2 -= std::floor(sPh2);
                sHp.run(nz);
                y = (std::sin(2 * kPi * sPh1) + 0.6 * std::sin(2 * kPi * sPh2)) * 0.6 * sBe * sBg + sHp.hp * sNe * sNg;
                sPe *= sPc; sBe *= sBc; sNe *= sNc;
                if (sBe + sNe < 0.000001) sOn = false;
                y *= 0.35 * fVl[1]; outl += y * fVpl[1]; outr += y * fVpr[1];
            }

            if (cOn)
            {
                double g;
                if (cT < 3 * cPer)
                {
                    if (cT == 0 || cT == cPer || cT == 2 * cPer) cEnv = 1;
                    g = cEnv; cEnv *= cBc;
                }
                else
                {
                    if (cT == 3 * cPer) cEnv = cTail;
                    g = cEnv; cEnv *= cTc;
                    if (cEnv < 0.000001) cOn = false;
                }
                cT += 1;
                cBp.run(nz);
                y = cBp.bp * g * cVel * 1.2 * fVl[2]; outl += y * fVpl[2]; outr += y * fVpr[2];
            }

            if (rOn)
            {
                rPh1 += rD1; rPh1 -= std::floor(rPh1);
                rPh2 += rD2; rPh2 -= std::floor(rPh2);
                rPh3 += rD3; rPh3 -= std::floor(rPh3);
                y = ((1 - rM) * (0.6 * std::sin(2 * kPi * rPh1) + 0.5 * std::sin(2 * kPi * rPh2) + 0.4 * nz * rEnv)
                     + rM * std::sin(2 * kPi * rPh3)) * rEnv;
                rEnv *= rC;
                if (rEnv < 0.000001) rOn = false;
                y *= 0.24 * fVl[3]; outl += y * fVpl[3]; outr += y * fVpr[3];
            }
            if (fOuts) { fGo[2] = outl; fGo[3] = outr; outl = outr = 0; }

            if (hOn)
            {
                hBp.run((1 - hMx) * hM.run() + hMx * nz);
                hHp.run(hBp.bp);
                y = hHp.hp * hEnv;
                hEnv *= hC;
                if (hEnv < 0.000001) hOn = false;
                y *= 0.68 * fVl[4]; outl += y * fVpl[4]; outr += y * fVpr[4];
            }

            if (oOn)
            {
                oBp.run((1 - oMx) * oM.run() + oMx * nz);
                oHp.run(oBp.bp);
                y = oHp.hp * oEnv;
                oEnv *= oChoke ? oKc : oC;
                if (oEnv < 0.000001) oOn = false;
                y *= 0.68 * fVl[5]; outl += y * fVpl[5]; outr += y * fVpr[5];
            }
            if (fOuts) { fGo[4] = outl; fGo[5] = outr; outl = outr = 0; }

            if (lt.on) { y = lt.run(nz, sr) * 0.38 * fVl[6]; outl += y * fVpl[6]; outr += y * fVpr[6]; }
            if (ht.on) { y = ht.run(nz, sr) * 0.38 * fVl[7]; outl += y * fVpl[7]; outr += y * fVpr[7]; }

            if (bOn)
            {
                bBp.run(square(bP1, bD1) + square(bP2, bD2));
                bP1 += bD1; bP1 -= std::floor(bP1);
                bP2 += bD2; bP2 -= std::floor(bP2);
                y = bBp.bp * (bE1 + bE2);
                bE1 *= bC1; bE2 *= bC2;
                if (bE2 < 0.000001) bOn = false;
                y *= 0.13 * fVl[8]; outl += y * fVpl[8]; outr += y * fVpr[8];
            }
            if (fOuts) { fGo[6] = outl; fGo[7] = outr; outl = outr = 0; }

            if (yOn)
            {
                yBp.run((1 - yMx) * yM.run() + yMx * nz);
                yHp.run(yBp.bp);
                y = yHp.hp * yEnv;
                yEnv *= yC;
                if (yEnv < 0.000001) yOn = false;
                y *= 0.6 * fVl[9]; outl += y * fVpl[9]; outr += y * fVpr[9];
            }
            if (fOuts) { fGo[4] += outl; fGo[5] += outr; }

            if (fOuts)
            {
                // Outputs Groups: each group through Drive, Grit and Volume on its own pair
                bool grT = false;
                if (fGrit > 0)
                {
                    grPh += grStep;
                    grT = grPh >= 1;
                    if (grT)
                        grPh -= std::floor(grPh);
                }
                for (int c = 0; c < kNumOutputs; ++c)
                {
                    double u = fGo[c];
                    if (fDrv > 0)
                    {
                        u = std::max(-3.0, std::min(3.0, u * fDrvG));
                        u = u * ((27 + u * u) / (27 + 9 * u * u) / (1 + fDrv));
                    }
                    if (fGrit > 0)
                    {
                        if (grT)
                            grH[c] = std::floor(u * grQ + 0.5) / grQ;
                        u = grH[c];
                    }
                    outs[c][i] = static_cast<T>(u * fVol);
                }
                continue;
            }

            // Drive: soft clipping of the whole kit
            if (fDrv > 0)
            {
                double u = std::max(-3.0, std::min(3.0, outl * fDrvG));
                outl = u * ((27 + u * u) / (27 + 9 * u * u) / (1 + fDrv));
                u = std::max(-3.0, std::min(3.0, outr * fDrvG));
                outr = u * ((27 + u * u) / (27 + 9 * u * u) / (1 + fDrv));
            }

            // Grit: sample-and-hold at a lower rate and fewer bits
            if (fGrit > 0)
            {
                grPh += grStep;
                if (grPh >= 1)
                {
                    grPh -= std::floor(grPh);
                    grHl = std::floor(outl * grQ + 0.5) / grQ;
                    grHr = std::floor(outr * grQ + 0.5) / grQ;
                }
                outl = grHl; outr = grHr;
            }

            outs[0][i] = static_cast<T>(outl * fVol);
            outs[1][i] = static_cast<T>(outr * fVol);
            for (int c = 2; c < kNumOutputs; ++c)
                outs[c][i] = 0;
        }
    }

    // for the interface: the step that plays (-1 when stopped), a count of each voice's hits, the
    // song's section that plays
    double step = -1;
    int songK = 0;
    int fillMode = 0; // 0 the pattern, 1 a fill, 2 an ending, 3 its last stroke, 4 silence, 5 the User pattern's own fill (after 4.7)
    // the step of the tracks at x2 and at x1.5 (-1000 when none plays)
    double halfStep() const { return fLastH; }
    double tripletStep() const { return fLast3; }
    uint32_t hits[kTracks] = {};

private:
    void panSet(int t, double lev, double p)
    {
        fVl[t] = std::pow(10.0, lev / 20);
        fVpl[t] = std::sqrt(2.0) * std::cos((p / 100 + 1) * (kPi / 4));
        fVpr[t] = std::sqrt(2.0) * std::sin((p / 100 + 1) * (kPi / 4));
    }

    void tomSet(Tom& tm, double f, double d, double o)
    {
        const double sr = fSr;
        auto dcy = [sr](double tau) { return std::exp(-1 / (tau * sr)); };
        tm.f0 = f;
        tm.sw = 0.15 + 1.6 * o;
        tm.pc = dcy(0.03 + 0.12 * o);
        tm.ac = dcy(0.05 + 0.6 * d * d + 0.1 * d);
        tm.nc = dcy(0.004);
    }

    // the speed of track t (after 4.7): only the User pattern has its own
    int trkSpd(int t) const { return fPb == fUser ? int(fSteps[kStepSpeed + t]) : 0; }

    // a track that gives way while a fill, an ending or its last stroke plays (the fill keeps
    // the kick's own pattern)
    bool trkHeld(int t) const
    {
        return ((fillMode == 1 || fillMode == 2) && wJ >= 0 || fillMode == 3 || fillMode == 4) && !(fillMode == 1 && t == 0);
    }

    // the fill zone, the ending, the last stroke on the one, then silence
    double fillV(int t, double v) const
    {
        const double j = wJ, z = wZ;
        if (fillMode == 1 && j >= 0)
            return t == 0 ? v : t == 1 ? (j < z - 2 ? 1 : 0) : t == 7 ? (j == z - 2 ? 1 : 0) : t == 6 ? (j == z - 1 ? 2 : 0) : 0;
        if (fillMode == 2 && j >= 0)
            return t == 1 ? (j < z - 1 ? 4 : 2) : t == 6 ? (j == z - 1 ? 2 : 0) : 0;
        if (fillMode == 3)
            return wS0 == 0 && (t == 0 || t == 9) ? 2 : 0;
        if (fillMode == 4)
            return 0;
        return v;
    }

    // a hit of value v on track t; a ratchet adds r more, evenly in the step that starts at st and
    // lasts ln (quarter notes), each 20 % softer than the one before (trg_v)
    void trgV(int t, double v, double r, double st, double ln)
    {
        if (v <= 0)
            return;
        const double vel = v == 2 ? 1 : 1 - 0.5 * fAcc;
        if (v == 3) { trig(t, vel * 0.5); fPend[t] = fFlamN; fPVel[t] = vel; }
        else if (v == 4) { trig(t, vel); fPend[t] = fRollN; fPVel[t] = vel * 0.8; }
        else
        {
            trig(t, vel);
            if (r > 0)
            {
                fRn[t] = r;
                fRk[t] = 1;
                fRs[t] = st;
                fRl[t] = ln / (r + 1);
                fRv[t] = vel * 0.8;
            }
        }
    }

    // track t at its own step ts (its value in the track's own length), a step from st for ln
    void playTrk(int t, double ts, double st, double ln)
    {
        const bool fact = fPb != fUser && fPb != fGen;
        double len = std::max(1.0, fPb[kTracks * kSteps + t]);
        if (!fact)
            len = std::min(16.0, len);
        const double n = std::floor(ts / len);
        const double i = ts - n * len;
        double v = i < kSteps ? fPb[t * kSteps + int(i)] : wPo[t * kSteps + int(i) - kSteps];
        // the track's first cycle since Play (for First and Not First)
        if (!fFs[t]) { fFs[t] = true; fFl[t] = n; }
        // conditions and ratchets (User pattern only)
        double r = 0;
        if (fPb == fUser && v > 0)
        {
            const int k = t * kSteps + int(i);
            const double c = fSteps[kStepCond + k];
            if (c > 0)
            {
                if (c <= 6)
                {
                    const double q = c <= 2 ? 2 : 4;
                    if (n - std::floor(n / q) * q != (c <= 2 ? c - 1 : c - 3))
                        v = 0;
                }
                else if (c == 7) { if (fillMode != 5) v = 0; }
                else if (c == 8) { if (fillMode == 5) v = 0; }
                else if (c == 9) { if (n != fFl[t]) v = 0; }
                else if (n == fFl[t]) v = 0;
            }
            r = std::max(0.0, std::min(3.0, fSteps[kStepRatchet + k]));
        }
        // Probability: an unaccented step plays when the draw is below it
        if (v > 0 && fProb < 1 && v != 2 && v != 5)
        {
            if (prX == 0)
            {
                prX = fSeedV;
                for (int k = 0; k < 3; ++k)
                    prX = pm(prX);
            }
            prX = pm(prX);
            if (prX / 2147483647 >= fProb)
                v = 0;
        }
        // Chance: a hit when the draw is below half of Probability
        if (v == 5)
        {
            if (prX == 0)
            {
                prX = fSeedV;
                for (int k = 0; k < 3; ++k)
                    prX = pm(prX);
            }
            prX = pm(prX);
            v = prX / 2147483647 < 0.5 * fProb ? 1 : 0;
        }
        if (trkHeld(t)) { v = fillV(t, v); r = 0; }
        trgV(t, v, r, st, ln);
    }

    // the tracks of speed sp (2 x1.5, 3 x2) at their own step k
    void playFast(double k, int sp, double st, double ln)
    {
        for (int t = 0; t < kTracks; ++t)
            if (trkSpd(t) == sp && !trkHeld(t))
                playTrk(t, k, st, ln);
    }

    // one sequencer step (a sixteenth) on every track
    void playStep(double s)
    {
        // Song: the section of this bar and its pattern
        if (fSongN > 0)
        {
            double b = std::floor(s / 16);
            b -= std::floor(b / fSongLen) * fSongLen;
            songK = 0;
            for (int k = 0; k < fSongN - 1; ++k)
                if (b >= fSong[kSongSections + songK])
                {
                    b -= fSong[kSongSections + songK];
                    ++songK;
                }
            const int p = int(fSong[songK]);
            fPb = p <= 1 ? fUser : fFactory[p - 2];
        }
        // a factory pattern's steps 17.. are in its overflow; the User and generated ones have 16
        const bool fact = fPb != fUser && fPb != fGen;
        wPo = fact ? fPb + kPatternSize : nullptr;
        // fills and endings (4.7; track speeds and the own fill after 4.7): the cycle is a bar in the song, else the pattern's
        // longest track (in sixteenths, at the track's speed); its last beat (4 steps, half of a
        // cycle under 8) is the fill zone (w_l, w_z, w_md, w_c in the JSFX); a User pattern with
        // Fill or Not Fill steps plays its own fill instead (5), for the whole next cycle
        double cl = 16;
        if (fSongN == 0)
        {
            cl = 1;
            for (int t = 0; t < kTracks; ++t)
            {
                double len = std::max(1.0, fPb[kTracks * kSteps + t]);
                if (!fact)
                    len = std::min(16.0, len);
                const int sp = trkSpd(t);
                if (sp > 0)
                    len = std::max(1.0, std::ceil((sp == 1 ? len * 2 : sp == 2 ? len / 1.5 : len / 2) - 0.000001));
                cl = std::max(cl, len);
            }
        }
        wZ = cl >= 8 ? 4 : std::floor(cl / 2);
        const double c = std::floor(s / cl);
        wS0 = s - c * cl;
        wJ = wS0 - (cl - wZ);
        const bool own = fUf && fPb == fUser;
        if (c != fCyc)
        {
            fCyc = c;
            fillMode = fillMode >= 2 && fillMode < 5 ? std::min(4, fillMode + 1) : 0;
            if (fillMode == 0 && fReqF && own) { fillMode = 5; fReqF = false; }
        }
        if ((fillMode < 2 || fillMode == 5) && fReqE && wJ <= 0) { fillMode = 2; fReqE = false; }
        if (fillMode == 0 && fReqF && !own && wJ <= 0) { fillMode = 1; fReqF = false; }
        // where the step starts and how long it lasts (Swing makes the even ones longer)
        const bool odd = (int64_t(s) & 1) != 0;
        const double st = (std::floor(s / 2) + (odd ? fSw : 0)) / 2;
        const double ln = (odd ? 1 - fSw : fSw) / 2;
        for (int t = 0; t < kTracks; ++t)
        {
            const int sp = trkSpd(t);
            if (sp == 0)
                playTrk(t, s, st, ln);
            // another speed: the fill plays on its sixteenths, else the track on its own steps
            else if (trkHeld(t))
                trgV(t, fillV(t, 0), 0, 0, 0);
            else if (sp == 1 && !odd)
                playTrk(t, s / 2, st, 0.5);
        }
    }

    double fSr = 48000;
    double fSl[kNumSliders];
    double fUser[kPatternSize];
    double fFactory[kNumFactory][kFactorySize];

    double fGen[kPatternSize] = {}; // the generated pattern
    double fSong[kSongSize];
    double fSteps[kStepsSize] = {}; // conditions, ratchets, speeds (after 4.7)
    bool fSongOn = false;
    int fSongN = 0;
    double fSongLen = 0;

    // @slider
    double fProb = 1, fSeedV = 1, fKit = 0, prX = 0, prLast = 0;
    bool fGenOn = false, fOuts = false;
    double fPat = 2, fSw = 0.5, fAcc = 0.5, fDrv = 0, fDrvG = 1, fGrit = 0, grStep = 1, grQ = 1, fVol = 1;
    double fVl[kTracks] = {}, fVpl[kTracks] = {}, fVpr[kTracks] = {};

    // @block and the sequencer
    Note fNotes[kMaxNotes];
    uint32_t fNumNotes = 0, fNoteIdx = 0, fSi = 0;
    bool fSeqOn = false;
    const double* fPb = fUser;
    double fInc = 0, fB0 = 0, fFlamN = 1, fRollN = 1, fLastS = -1000;
    double fPend[kTracks] = {}, fPVel[kTracks] = {};
    // ratchets: hits left, the next one, where the step starts, the gap, the velocity (RN, RK, RS,
    // RL, RV, in quarter notes); the first
    // cycle of each track since Play (FS, FL); the x2 and x1.5 steps (last_h, last_3); the fill
    // state of the step (w_j, w_z, w_s0, w_po); Fill steps, fast tracks (dm_uf, dm_xs)
    double fRn[kTracks] = {}, fRk[kTracks] = {}, fRs[kTracks] = {}, fRl[kTracks] = {}, fRv[kTracks] = {};
    bool fFs[kTracks] = {};
    double fFl[kTracks] = {};
    double fLastH = -1000, fLast3 = -1000;
    double wJ = 0, wZ = 0, wS0 = 0;
    const double* wPo = nullptr;
    bool fUf = false, fXs = false;
    double fCyc = -1000000; // the cycle of the last step (fills and endings)
    bool fReqF = false, fReqE = false;
    double fSeed = 22222;
    double grPh = 0, grHl = 0, grHr = 0;
    double fGo[kNumOutputs] = {}, grH[kNumOutputs] = {};

    // voices (JSFX names without the underscore)
    bool kOn = false, sOn = false, cOn = false, rOn = false, hOn = false, oOn = false, bOn = false, yOn = false;
    double kF0 = 0, kSw = 0, kPc = 0, kAc = 0, kCc = 0, kCl = 0, kPh = 0, kEnv = 0, kPe = 0, kCe = 0;
    double sF1 = 0, sF2 = 0, sPc = 0, sBc = 0, sNc = 0, sBg = 0, sNg = 0, sPh1 = 0, sPh2 = 0, sPe = 0, sBe = 0, sNe = 0;
    Svf sHp;
    double cPer = 0, cBc = 0, cTc = 0, cTail = 0, cT = 0, cEnv = 0, cVel = 0;
    Svf cBp;
    double rD1 = 0, rD2 = 0, rD3 = 0, rC = 0, rM = 0, rPh1 = 0, rPh2 = 0, rPh3 = 0, rEnv = 0;
    double hMx = 0, hC = 0, hEnv = 0;
    Metal hM;
    Svf hBp, hHp;
    double oMx = 0, oC = 0, oKc = 0, oEnv = 0;
    bool oChoke = false;
    Metal oM;
    Svf oBp, oHp;
    Tom lt, ht;
    double bD1 = 0, bD2 = 0, bC1 = 0, bC2 = 0, bP1 = 0, bP2 = 0, bE1 = 0, bE2 = 0;
    Svf bBp;
    double yMx = 0, yC = 0, yEnv = 0;
    Metal yM;
    Svf yBp, yHp;
};

} // namespace nulldrum
