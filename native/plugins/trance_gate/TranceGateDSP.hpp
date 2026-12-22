/*
 * NULL JSFX - Trance Gate, framework-independent DSP core
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Port of DATA/Effects/null_jsfx/trance_gate.jsfx, computed in double like EEL2: a 16-step
 * gate. Sync: one step = Step Length at the host tempo, locked to the host's beat position
 * while the transport plays (re-read every block, as the JSFX's @block does), free-running
 * at the tempo when stopped. Free: Free Rate steps per second. The gain ramps linearly
 * toward 1 (on steps) or 1 - Depth (off steps) over Attack / Release.
 * Probability and Seed (appended in 2.4): below 100 % an "on" step opens the gate only when the
 * Park-Miller value for its position (seed + 1) * 16807^(step + 8) mod 2^31 - 1, computed exactly
 * in doubles as the JSFX does, is under Probability. At 100 % the original code runs.
 * Generate, Density and Style (appended in 4.0): On plays a pattern made from Seed, Density and
 * Style in place of the Step sliders (generatePattern, applied by paramsFrom so the interface
 * shows the same steps); Off keeps the original code.
 * Shape, Mutate and Mutate Every (appended 2026-11-18): Flow glides the gain from each step's level
 * to the next one's over the step (a raised cosine); Mutate plays, every Mutate Every cycles of 16
 * steps, a variation of the pattern drawn from Seed and the cycle's position (mutateInto). At Hard
 * and Mutate 0 the original code runs.
 */

#pragma once

#include <cmath>
#include <cstdint>

namespace nulltrance {

struct Params {
    bool steps[16] = {};
    bool freeMode = false;
    int stepLength = 2;    // 0..3: 1/4, 1/8, 1/16, 1/32
    double freeRate = 8.0; // steps per second
    double attackMs = 5.0, releaseMs = 40.0, depthPct = 100.0;
    double probPct = 100.0, seed = 0.0;
    bool generate = false;
    double densityPct = 50.0;
    int style = 0;         // 0..4: Trance, Offbeat, Stutter, Half Time, Random
    bool flow = false;     // Shape: Flow
    double mutPct = 0.0;   // Mutate
    int mutEvery = 2;      // Mutate Every, in cycles (1, 2, 4, 8)
};

// (x * y) mod 2147483647, exact in doubles (y split into 16-bit halves), as the JSFX's pm_mul
inline double pmMul(double x, double y) noexcept
{
    const double hi = std::floor(y / 65536.0);
    double r = x * hi;
    r -= std::floor(r / 2147483647.0) * 2147483647.0;
    r = r * 65536.0 + x * (y - hi * 65536.0);
    r -= std::floor(r / 2147483647.0) * 2147483647.0;
    if (r < 0.0)
        r += 2147483647.0;
    if (r >= 2147483647.0)
        r -= 2147483647.0;
    return r;
}

// the Park-Miller value (0..1) for step i of seed sd, as the JSFX's pm_step
inline double pmStep(double i, double sd) noexcept
{
    double e = i - std::floor(i / 2147483646.0) * 2147483646.0 + 8.0;
    double b = 16807.0, p = sd + 1.0;
    while (e > 0.0)
    {
        if (e - std::floor(e / 2.0) * 2.0 > 0.0)
            p = pmMul(p, b);
        b = pmMul(b, b);
        e = std::floor(e / 2.0);
    }
    return p / 2147483647.0;
}

// one Park-Miller step (x * 16807 mod 2^31 - 1, exact in doubles), as the JSFX's gen_pm
inline double genPm(double x) noexcept
{
    x *= 16807.0;
    return x - std::floor(x / 2147483647.0) * 2147483647.0;
}

// Generate: per style, the weight of each step (1..9, '.' never), as the JSFX's gen_w
inline const char* genWeights(int st) noexcept
{
    static const char* const kW[] = { "9.69.69.9.69.6.9", "3.9.3.9.3.9.3.95", "99993...99993.3.", "9.6.....9.6...3.",
                                      "5555555555555555" };
    return kW[st < 0 ? 0 : st > 4 ? 4 : st];
}

// the generated pattern into p.steps, as the JSFX's gen_make (always 16 draws)
inline void generatePattern(Params& p) noexcept
{
    const int st = p.style < 0 ? 0 : p.style > 4 ? 4 : p.style;
    const double d = p.densityPct / 100.0;
    double x = p.seed * 7.0 + st * 1000.0 + 12345.0;
    for (int i = 0; i < 4; ++i)
        x = genPm(x);
    const char* str = genWeights(st);
    for (int i = 0; i < 16; ++i)
    {
        x = genPm(x);
        const char c = str[i];
        const double w = c >= '1' && c <= '9' ? double(c - '0') / 9.0 : 0.0;
        p.steps[i] = x / 2147483647.0 < std::fmin(1.0, w * 2.0 * d);
    }
}

// Mutate: the variation of cycle block m (the JSFX's tg_mut), from the steps p.steps
inline void mutateInto(const Params& p, double m, bool* pm) noexcept
{
    const double d = p.densityPct / 100.0, mut = p.mutPct / 100.0;
    const char* str = genWeights(p.style);
    for (int i = 0; i < 16; ++i)
    {
        if (m == 0.0)
            pm[i] = p.steps[i];
        else if (pmStep(m * 64.0 + i * 2.0 + 7919.0, p.seed) < mut)
        {
            const char c = str[i];
            const double w = c >= '1' && c <= '9' ? double(c - '0') / 9.0 : 0.0;
            pm[i] = p.generate ? pmStep(m * 64.0 + i * 2.0 + 7920.0, p.seed) < std::fmin(1.0, w * 2.0 * d) : !p.steps[i];
        }
        else
            pm[i] = p.steps[i];
    }
}

// The display (trance_gate_gfx.jsfx draws the same): the gain over the 16 steps as the
// attack / release ramps shape it, as a polyline of up to 3 points per step. step = the
// step duration in seconds. Writes up to 49 (t in steps, gain) points, returns the count.
inline int displayEnvelope(const Params& p, double step, double* ts, double* gs) noexcept
{
    const double depth = p.depthPct / 100.0;
    const double up = step * 1000.0 / p.attackMs, down = step * 1000.0 / p.releaseMs; // gain change per step
    double g = 1.0;
    int n = 0;
    for (int pass = 0; pass < 2; ++pass)
        for (int k = 0; k < 16; ++k)
        {
            const double target = 1.0 - depth * (p.steps[k] ? 0.0 : 1.0);
            if (pass == 1)
            {
                ts[n] = k; gs[n] = g; ++n;
            }
            const double rate = target > g ? up : down;
            const double need = std::fabs(target - g) / rate; // steps to reach the target
            if (need < 1.0)
            {
                if (pass == 1)
                {
                    ts[n] = k + need; gs[n] = target; ++n;
                }
                g = target;
            }
            else
                g += target > g ? rate : -rate;
        }
    ts[n] = 16.0; gs[n] = g; ++n;
    return n;
}

class TranceGateProcessor {
public:
    // @init
    void setSampleRate(double sr)
    {
        fSr = sr;
        fStepPos = 0.0;
        fGain = 1.0;
        fCur = 0;
        fRndPos = 0.0;
        fRndKeep = 1.0;
        fRndKeepN = 1.0;
        updateParams();
    }

    // @slider
    void setParams(const Params& p)
    {
        fP = p;
        updateParams();
    }

    int currentStep() const noexcept { return fCur; }
    bool stepKept() const noexcept { return fProb >= 1.0 || fRndKeep != 0.0; } // Probability let this step play

    template <typename T>
    void process(const T* inL, const T* inR, T* outL, T* outR, uint32_t frames, double tempo, bool playing,
                 double beatPos)
    {
        // @block
        const double bpm = tempo > 0.0 ? tempo : 120.0;
        if (fP.freeMode)
            fStepInc = fP.freeRate / fSr;
        else
        {
            fStepInc = bpm / 60.0 * (fStepsPerBeat / fSr);
            if (playing)
            {
                fStepPos = beatPos * fStepsPerBeat;
                fRndPos = fStepPos;
            }
        }
        for (uint32_t i = 0; i < frames; ++i)
        {
            fStepPos += fStepInc;
            fRndPos += fStepInc;
            if (fStepPos >= 16.0)
                fStepPos -= 16.0;
            // a step within 1/1000 of a sample starts here (CLAP's fixed-point position, Bible II.2)
            const double s = std::floor(fStepPos + 0.001 * fStepInc);
            const double rs = std::floor(fRndPos + 0.001 * fStepInc);
            const double cur = s - 16.0 * std::floor(s / 16.0);
            fCur = int(cur + 0.0001);
            double on, onN;
            if (fMut > 0.0)
            {
                // Mutate: a new variation at every cycle block
                const double mb = std::floor(rs / (16.0 * fP.mutEvery));
                if (std::fabs(mb - fMbLast) >= 0.00001) // EEL2 != is fuzzy
                {
                    fMbLast = mb;
                    mutateInto(fP, mb, fPm);
                }
                on = fPm[fCur & 15] ? 1.0 : 0.0;
                onN = fPm[(fCur + 1) & 15] ? 1.0 : 0.0;
            }
            else
            {
                on = fP.steps[fCur & 15] ? 1.0 : 0.0;
                onN = fP.steps[(fCur + 1) & 15] ? 1.0 : 0.0;
            }
            double kc = 1.0, kn = 1.0;
            if (fProb < 1.0)
            {
                // Probability: a new draw whenever the step changes
                const double ri = rs;
                if (std::fabs(ri - fRndLast) >= 0.00001) // EEL2 != is fuzzy
                {
                    fRndLast = ri;
                    fRndKeep = pmStep(ri, fP.seed) < fProb ? 1.0 : 0.0;
                    if (fP.flow)
                        fRndKeepN = pmStep(ri + 1.0, fP.seed) < fProb ? 1.0 : 0.0;
                }
                kc = fRndKeep;
                kn = fRndKeepN;
            }
            double target = 1.0 - fDepth * (1.0 - on * kc);
            if (fP.flow)
            {
                // Flow: from this step's level to the next one's over the step
                const double tn = 1.0 - fDepth * (1.0 - onN * kn);
                const double tf = fStepPos - s;
                target += (tn - target) * (0.5 - 0.5 * std::cos(3.141592653589793 * tf));
            }
            if (target > fGain)
            {
                fGain += fAttack;
                if (fGain > target)
                    fGain = target;
            }
            else
            {
                fGain -= fRelease;
                if (fGain < target)
                    fGain = target;
            }
            outL[i] = static_cast<T>(inL[i] * fGain);
            outR[i] = static_cast<T>(inR[i] * fGain);
        }
    }

private:
    void updateParams()
    {
        fStepsPerBeat = std::pow(2.0, double(fP.stepLength));
        fAttack = 1.0 / std::fmax(1.0, fSr * fP.attackMs * 0.001);
        fRelease = 1.0 / std::fmax(1.0, fSr * fP.releaseMs * 0.001);
        fDepth = fP.depthPct / 100.0;
        fProb = fP.probPct / 100.0;
        fRndLast = -0.5;
        fMut = fP.mutPct / 100.0;
        fMbLast = -0.5;
    }

    Params fP;
    double fSr = 48000.0, fStepPos = 0.0, fStepInc = 0.0, fGain = 1.0;
    double fStepsPerBeat = 4.0, fAttack = 0.0, fRelease = 0.0, fDepth = 1.0;
    double fRndPos = 0.0, fRndLast = -0.5, fRndKeep = 1.0, fProb = 1.0;
    double fRndKeepN = 1.0, fMut = 0.0, fMbLast = -0.5;
    bool fPm[16] = {};
    int fCur = 0;
};

} // namespace nulltrance
