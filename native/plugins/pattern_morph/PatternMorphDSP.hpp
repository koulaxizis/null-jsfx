/*
 * NULL JSFX - Pattern Morph, framework-independent DSP core
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Port of DATA/Effects/null_jsfx/pattern_morph.jsfx, computed in double in the EEL2 order: two
 * step patterns A and B (32 steps of up to 8 notes, each note + 128 x velocity + 16384 x
 * channel), and every step plays B once Morph passes its rank (Seed's exact Park-Miller
 * sequence), else A. Capture A/B records the next Length steps of incoming note-ons into that
 * pattern, from the pattern's first step. Per sample, as the JSFX's @sample: a stop, the
 * capture's start and end, the MIDI that came in at that sample, the note-offs that are due, then
 * the notes of a step; send(ofs, a, b, c) gets them in that order.
 */

#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

namespace nullpm {

static constexpr int kSteps = 32;
static constexpr int kStepSize = 9;                    // count, then up to 8 notes
static constexpr int kPatternSize = kSteps * kStepSize; // 288 values
static constexpr int kStateSize = 2 * kPatternSize;     // A then B, as the JSFX's @serialize

struct Params {
    double morph = 0.0, seed = 1.0, capture = 0.0, steps = 16.0, rate = 2.0, gate = 50.0, thru = 0.0, run = 0.0;
};

// a note as a number (exact in the 32-bit floats of a saved project)
inline double pk(double n, double v, double c) noexcept { return n + 128 * v + 16384 * c; }

inline void pmSet(double* p, int i, double n, double v) noexcept
{
    double* a = p + i * kStepSize;
    if (a[0] < 8)
    {
        a[int(a[0]) + 1] = pk(n, v, 9);
        a[0] += 1;
    }
}

// pm_builtin: A a straight beat, B a broken one (General MIDI drums, channel 10)
inline void builtinPatterns(double* pa, double* pb) noexcept
{
    std::memset(pa, 0, sizeof(double) * kPatternSize);
    std::memset(pb, 0, sizeof(double) * kPatternSize);
    for (int i = 0; i < 32; i += 16)
    {
        pmSet(pa, i + 0, 36, 110); pmSet(pa, i + 8, 36, 100); pmSet(pa, i + 10, 36, 90);
        pmSet(pa, i + 4, 38, 105); pmSet(pa, i + 12, 38, 105);
        pmSet(pb, i + 0, 36, 115); pmSet(pb, i + 3, 36, 90); pmSet(pb, i + 7, 36, 95); pmSet(pb, i + 10, 36, 100);
        pmSet(pb, i + 4, 38, 110); pmSet(pb, i + 12, 38, 110); pmSet(pb, i + 15, 38, 55);
        pmSet(pb, i + 14, 46, 85);
    }
    for (int i = 0; i < 32; ++i)
    {
        if (!(i & 1))
            pmSet(pa, i, 42, (i & 3) ? 70 : 90);
        if (i % 16 != 14)
            pmSet(pb, i, 42, (i & 1) ? 60 : 85);
    }
}

// pm_ranks: Seed's Park-Miller sequence, one number per step
inline void ranks(double seed, double* rk) noexcept
{
    double x = seed;
    for (int i = 0; i < kSteps; ++i)
    {
        x *= 16807;
        x -= std::floor(x / 2147483647) * 2147483647;
        rk[i] = x / 2147483647;
    }
}

class PatternMorph {
public:
    static constexpr int kQueue = 256;

    PatternMorph() noexcept { builtinPatterns(fPa, fPb); }

    void setSampleRate(double sr) noexcept { fSr = sr > 0.0 ? sr : 48000.0; }

    // @slider
    void setParams(const Params& p) noexcept
    {
        fP = p;
        fMorph = p.morph / 100;
        if (p.seed != fSeedR)
        {
            fSeedR = p.seed;
            ranks(fSeedR, fRk);
        }
        fStepsN = p.steps;
        const int r = int(p.rate);
        fSb = r == 0 ? 1 : r == 1 ? 0.5 : r == 2 ? 0.25 : r == 3 ? 0.125 : r == 4 ? 1.0 / 3 : 1.0 / 6;
        fGate = p.gate / 100;
        fThru = p.thru >= 0.5;
        fAlways = p.run >= 0.5;
        // Capture: a new choice (from the host) starts it (A, B) or puts the built-in patterns
        // back; Off stops it. The JSFX sets its slider back to Off after a capture or Built-in;
        // here the interface does (done() counts them)
        if (p.capture != fCapSeen)
        {
            if (p.capture == 3)
            {
                builtinPatterns(fPa, fPb);
                fCapSt = 0;
                ++fDone;
                ++fChanged;
            }
            else if (p.capture >= 1)
            {
                fCapTg = p.capture;
                fCapSt = 1;
            }
            else
                fCapSt = 0;
            fCapSeen = p.capture;
        }
    }

    // a reset of the plugin (REAPER at Play, Record and render): the position starts again and a
    // note still sounding ends at the first sample, as the JSFX ends it at the stop; the patterns
    // and a capture that waits stay, as in the JSFX (ext_noinit)
    void reset() noexcept
    {
        fQn = fQi = 0;
        fLastS = -1000.0;
        fFb = 0.0;
        if (fOffLeft > 0)
            fOffLeft = 1;
        fCurStep = -1;
        fWasRun = false;
        if (fCapSt == 2)
            fCapSt = 1;
    }

    // the saved patterns (A then B) in, or out
    void load(const double* v) noexcept
    {
        std::memcpy(fPa, v, sizeof(fPa));
        std::memcpy(fPb, v + kPatternSize, sizeof(fPb));
        ++fChanged;
    }
    void save(double* v) const noexcept
    {
        std::memcpy(v, fPa, sizeof(fPa));
        std::memcpy(v + kPatternSize, fPb, sizeof(fPb));
    }

    // @block: the host's transport, then the messages that came in (offsets clamped to the block)
    void begin(uint32_t frames, bool playing, double tempo, double beat) noexcept
    {
        fQn = fQi = 0;
        fFrames = frames;
        fRun = playing || fAlways;
        fBInc = tempo / (60 * fSr);
        fB0 = playing ? beat : fFb;
        fFb = fB0 + double(frames) * fBInc;
        fLen = std::fmax(1.0, std::floor(fGate * fSb * (60 / tempo) * fSr));
        fSi = 0;
    }
    void input(uint32_t ofs, int a, int b, int c) noexcept
    {
        if (fQn >= kQueue)
            return;
        Msg& m = fQ[fQn++];
        m.ofs = fFrames > 0 ? (ofs < fFrames ? ofs : fFrames - 1) : 0;
        m.a = a;
        m.b = b;
        m.c = c;
    }

    // one sample of @sample (the audio passes through untouched)
    template <class Send>
    void processSample(Send&& send) noexcept
    {
        const uint32_t si = fSi;
        if (!fRun && fWasRun)
        {
            off(si, send);
            fLastS = -1000.0;
            fCurStep = -1;
            if (fCapSt == 2)
                fCapSt = 1;
        }
        fWasRun = fRun;
        if (fRun)
        {
            fBb = fB0 + double(si) * fBInc;
            fU = fBb / fSb;
            fCq = std::floor(fU + 0.5 + 0.000001);
            if (fCapSt == 1 && fBb >= 0 && fCq - std::floor(fCq / fStepsN) * fStepsN == 0)
            {
                fCapSt = 2;
                fCapQ0 = fCq;
                std::memset(fPc, 0, sizeof(fPc));
            }
            if (fCapSt == 2 && fCq >= fCapQ0 + fStepsN)
            {
                std::memcpy(fCapTg == 2 ? fPb : fPa, fPc, sizeof(fPc));
                fCapSt = 0;
                ++fDone;
                ++fChanged;
            }
        }
        while (fQi < fQn && fQ[fQi].ofs <= si)
        {
            const Msg& m = fQ[fQi];
            const int st = m.a & 0xF0;
            if (st == 0xB0 && (m.b == 120 || m.b == 123))
                off(si, send);
            double& pass = fPass[(m.b & 127) + 128 * (m.a & 15)];
            if (st == 0x90 && m.c > 0)
            {
                if (fRun && fCapSt == 2 && fCq - fCapQ0 >= 0 && fCq - fCapQ0 < fStepsN)
                    rec(int(fCq - fCapQ0), m.a, m.b, m.c);
                if (fThru || fCapSt > 0)
                {
                    send(si, m.a, m.b, m.c);
                    pass = 1;
                }
            }
            else if (st == 0x80 || st == 0x90)
            {
                // a note-off goes on when its note-on did (or with Thru)
                if (fThru || pass != 0)
                    send(si, m.a, m.b, m.c);
                pass = 0;
            }
            else
                send(si, m.a, m.b, m.c);
            ++fQi;
        }
        if (fOffLeft > 0)
        {
            fOffLeft -= 1;
            if (fOffLeft == 0)
            {
                fOffLeft = 1;
                off(si, send);
            }
        }
        if (fRun && fBb >= 0)
        {
            const double s = std::floor(fU + 0.000001);
            if (s != fLastS)
            {
                if (fLastS > -1000 || fU - s < 0.004)
                    step(si, s, send);
                fLastS = s;
            }
        }
        ++fSi;
    }

    // for the display
    int currentStep() const noexcept { return fCurStep; }
    bool running() const noexcept { return fRun; }
    int captureState() const noexcept { return fCapSt; }
    int captureTarget() const noexcept { return int(fCapTg); }
    int captureStep() const noexcept { return int(fCq - fCapQ0); }
    double count(int pattern, int i) const noexcept
    {
        const double* p = pattern == 0 ? fPa : pattern == 1 ? fPb : fPc;
        return p[i * kStepSize];
    }
    // counts every capture and Built-in (the interface then sets Capture back to Off), and
    // every change of the patterns (for the saved state)
    uint32_t done() const noexcept { return fDone; }
    uint32_t changed() const noexcept { return fChanged; }

private:
    struct Msg { uint32_t ofs; int a, b, c; };

    // pm_off: the notes of the current step end
    template <class Send>
    void off(uint32_t ofs, Send& send) noexcept
    {
        if (fOffLeft > 0)
        {
            for (int i = 0; i < fNSnd; ++i)
                send(ofs, 0x80 | int(std::floor(fSnd[i] / 128)), int(fSnd[i]) & 127, 0);
            fOffLeft = 0;
            fNSnd = 0;
        }
    }

    // pm_step: step s of the running position, from A or B as Morph and its rank say
    template <class Send>
    void step(uint32_t ofs, double s, Send& send) noexcept
    {
        const int i = int(s - std::floor(s / fStepsN) * fStepsN);
        fCurStep = i;
        fCurB = fRk[i] < fMorph;
        off(ofs, send);
        if (fCapSt == 0)
        {
            const double* a = (fCurB ? fPb : fPa) + i * kStepSize;
            for (int j = 0; j < int(a[0]); ++j)
            {
                double x = a[j + 1];
                const double c = std::floor(x / 16384);
                x -= c * 16384;
                const int n = int(x) & 127;
                send(ofs, 0x90 | int(c), n, int(std::floor(x / 128)));
                fSnd[fNSnd] = n + 128 * c;
                fNSnd += 1;
            }
            if (fNSnd > 0)
                fOffLeft = fLen;
        }
    }

    // pm_rec: a note-on into step k of the pattern being captured (once per note and channel)
    void rec(int k, int st, int n, int v) noexcept
    {
        double* a = fPc + k * kStepSize;
        const double x = pk(n, v, st & 15);
        bool dup = false;
        for (int j = 0; j < int(a[0]); ++j)
            if ((int(a[j + 1]) & 127) == n && std::floor(a[j + 1] / 16384) == (st & 15))
                dup = true;
        if (!dup && a[0] < 8)
        {
            a[int(a[0]) + 1] = x;
            a[0] += 1;
        }
    }

    double fSr = 48000.0;
    Params fP;
    double fMorph = 0, fSeedR = -1, fStepsN = 16, fSb = 0.25, fGate = 0.5;
    bool fThru = false, fAlways = false, fRun = false, fWasRun = false, fCurB = false;
    double fCapSeen = 0, fCapTg = 1, fCapQ0 = 0;
    int fCapSt = 0;
    double fLastS = -1000.0, fFb = 0.0, fB0 = 0.0, fBInc = 0.0, fBb = 0.0, fU = 0.0, fCq = 0.0;
    double fOffLeft = 0, fLen = 1;
    int fCurStep = -1, fNSnd = 0;
    double fSnd[8] = {};
    double fPa[kPatternSize] = {}, fPb[kPatternSize] = {}, fPc[kPatternSize] = {};
    double fRk[kSteps] = {};
    double fPass[2048] = {};
    uint32_t fDone = 0, fChanged = 0;
    Msg fQ[kQueue] = {};
    int fQn = 0, fQi = 0;
    uint32_t fSi = 0, fFrames = 0;
};

} // namespace nullpm
