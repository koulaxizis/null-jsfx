/*
 * NULL JSFX - Riff (VST3/CLAP): the pattern (rf_gen in riff.jsfx) and the MIDI processing (its
 * @block), step for step, so the MIDI that goes out is the same message for message, at the
 * same sample
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>

namespace nullriff {

// scales: size, then the semitones (the Scale slider's order)
static const int kScales[23][8] = {
    { 7, 0, 2, 4, 5, 7, 9, 11 },  // Major
    { 7, 0, 2, 3, 5, 7, 8, 10 },  // Minor
    { 7, 0, 2, 3, 5, 7, 8, 11 },  // Harmonic Minor
    { 7, 0, 2, 3, 5, 7, 9, 11 },  // Melodic Minor
    { 7, 0, 2, 3, 5, 7, 9, 10 },  // Dorian
    { 7, 0, 1, 3, 5, 7, 8, 10 },  // Phrygian
    { 7, 0, 2, 4, 6, 7, 9, 11 },  // Lydian
    { 7, 0, 2, 4, 5, 7, 9, 10 },  // Mixolydian
    { 7, 0, 1, 3, 5, 6, 8, 10 },  // Locrian
    { 5, 0, 2, 4, 7, 9, 0, 0 },   // Major Pentatonic
    { 5, 0, 3, 5, 7, 10, 0, 0 },  // Minor Pentatonic
    { 6, 0, 3, 5, 6, 7, 10, 0 },  // Blues
    // the Greek dromoi (4.5), tempered: Dromos, when not Off, stands in for Scale
    { 7, 0, 1, 3, 5, 7, 8, 10 },  // Usak
    { 7, 0, 1, 4, 5, 7, 8, 10 },  // Hijaz
    { 7, 0, 1, 4, 5, 7, 8, 11 },  // Hijazkiar
    { 7, 0, 2, 3, 4, 7, 8, 10 },  // Sabah
    { 7, 0, 2, 4, 5, 7, 9, 10 },  // Rast
    { 7, 0, 2, 3, 6, 7, 9, 10 },  // Nikriz
    { 7, 0, 1, 4, 6, 7, 8, 11 },  // Pireotikos
    { 7, 0, 1, 3, 5, 7, 9, 10 },  // Kiourdi
    { 7, 0, 2, 3, 6, 7, 8, 11 },  // Niavent
    { 7, 0, 3, 4, 5, 7, 9, 11 },  // Houzam (after 4.6)
    { 7, 0, 3, 4, 5, 7, 8, 11 },  // Segiah (after 4.6)
};

static constexpr int kMaxSteps = 32;

struct Params {
    int key = 0, scale = 0, seed = 1, steps = 16, rate = 1, octs = 1, lock = 0;
    double dens = 0.75, nlen = 0.8, vrng = 0.3, acc = 0.25, vari = 0.5;
    double mut = 0.0;           // Mutate (0..1, 0 = Off)
    int mevery = 2;             // Mutate Every, in cycles (1, 2, 4, 8)
    bool leg = false;           // Legato
    bool chord = false;         // Pitch Source: Held Chord
    bool edit = false;          // Edit (4.5): the edited pattern plays, once there is one
    int rot = 0;                // Rotate (4.5): the pattern plays that many steps later (negative: earlier)
    int fol = 0;                // Follow (beta): 0 Off, 1 Key, 2 Changes
    int fsplit = 60;            // Split Key: the keys below it are follow notes (Key)
    int fch = 1;                // Follow Channel - 1: its notes are follow notes (Changes)
};

// the edited pattern (Edit, 4.5; riff.jsfx's EON..ETI and its @serialize): whole numbers, 32 steps
struct Edits {
    bool has = false;            // there are edits (e_has)
    int on[32] = {};             // the step plays
    int deg[32] = {};            // its degree above the root (0..63)
    int vel[32] = {};            // its velocity draw in thousandths (0..1000)
    int acc[32] = {};            // accented
    int tie[32] = {};            // tied into the note before it
};

// the edits as the DPF state "pattern" holds them: "1 has" and the 160 numbers in the JSFX's
// order (32 each of on, degree, velocity draw, accent, tie); "" = none
static std::string encodeEdits(const Edits& e)
{
    std::string s = e.has ? "1 1" : "1 0";
    const int* arr[5] = { e.on, e.deg, e.vel, e.acc, e.tie };
    for (int a = 0; a < 5; ++a)
        for (int i = 0; i < 32; ++i)
            s += " " + std::to_string(arr[a][i]);
    return s;
}

// back from the text (false: not a pattern of version 1), held to the ranges the JSFX holds
static bool decodeEdits(const char* text, Edits& e)
{
    long v[162];
    const char* c = text;
    for (int i = 0; i < 162; ++i)
    {
        char* end = nullptr;
        v[i] = std::strtol(c, &end, 10);
        if (end == c)
            return false;
        c = end;
    }
    if (v[0] != 1)
        return false;
    e.has = v[1] != 0;
    for (int i = 0; i < 32; ++i)
    {
        e.on[i] = v[2 + i] != 0;
        e.deg[i] = int(std::max(0L, std::min(63L, v[34 + i])));
        e.vel[i] = int(std::max(0L, std::min(1000L, v[66 + i])));
        e.acc[i] = v[98 + i] != 0;
        e.tie[i] = v[130 + i] != 0;
    }
    return true;
}

// Mutate Every's option to cycles
static int everyCycles(int opt)
{
    return opt == 0 ? 1 : opt == 1 ? 2 : opt == 2 ? 4 : 8;
}

// the step length in beats
static double stepBeats(int rate)
{
    return rate == 0 ? 0.5 : rate == 1 ? 0.25 : rate == 2 ? 0.125 : rate == 3 ? 1.0 / 3.0 : rate == 4 ? 1.0 / 6.0 : 1.0 / 12.0;
}

// semitones of degree j (0 = the tonic) of scale s, over the octaves
static int semi(int s, int j)
{
    const int m = kScales[s][0];
    const int o = j / m;
    return kScales[s][1 + j - o * m] + 12 * o;
}

// the pattern, always 32 steps
struct Pattern {
    bool on[kMaxSteps] = {};
    int deg[kMaxSteps] = {};
    double vr[kMaxSteps] = {};
    bool acc[kMaxSteps] = {};
    bool tie[kMaxSteps] = {}; // tied into the note before it (Edit)
    int top = 7; // the highest degree (the range's top root)
    double ms = 0.0; // the Mutate stream
};

// one Park-Miller step in exact doubles, a value in [0, 1)
static double pm(double& x)
{
    x *= 16807.0;
    x -= std::floor(x / 2147483647.0) * 2147483647.0;
    return x / 2147483648.0;
}

static void generate(const Params& p, Pattern& o)
{
    double rs = double(p.lock > 0 ? p.lock : p.seed) * 7919.0 + 13.0;
    double ps = double(p.seed) * 104729.0 + 71.0;
    for (int k = 0; k < 4; ++k)
    {
        pm(rs);
        pm(ps);
    }
    const int sz = kScales[p.scale][0];
    const int top = sz * p.octs;
    o.top = top;
    const int m = p.rate >= 3 ? 3 : 4;
    int prev = 0;
    for (int i = 0; i < kMaxSteps; ++i)
    {
        const double g = pm(rs), v = pm(rs), a = pm(rs);
        o.on[i] = i == 0 || g < p.dens;
        o.vr[i] = v;
        o.acc[i] = a < p.acc;
        const double p1 = pm(ps), p2 = pm(ps), p3 = pm(ps), p4 = pm(ps);
        int d;
        if (i == 0)
            d = 0;
        else if (i >= m && p1 >= p.vari)
            d = o.deg[i - m];
        else if (p2 < 0.3)
            d = sz * int(std::floor(p3 * double(p.octs + 1)));
        else if (p2 < 0.7)
        {
            d = prev + (p3 < 0.5 ? -1 : 1) * (1 + int(std::floor(p4 * 2.0)));
            if (d < 0)
                d = -d;
            if (d > top)
                d = 2 * top - d;
            d = std::max(0, std::min(top, d));
        }
        else
            d = int(std::floor(p3 * double(top + 1)));
        o.deg[i] = std::min(top, d);
        prev = o.deg[i];
    }
    for (int i = 0; i < kMaxSteps; ++i)
        o.tie[i] = false;
    o.ms = double(p.seed) * 48271.0 + 29.0;
    for (int k = 0; k < 4; ++k)
        pm(o.ms);
}

// Edit: the edited pattern in place of the seed's (the end of rf_gen; a degree above the range
// plays its top)
static void applyEdits(const Params& p, const Edits& e, Pattern& o)
{
    if (!p.edit || !e.has)
        return;
    for (int i = 0; i < kMaxSteps; ++i)
    {
        o.on[i] = e.on[i] != 0;
        o.deg[i] = std::min(o.top, e.deg[i]);
        o.vr[i] = double(e.vel[i]) / 1000.0;
        o.acc[i] = e.acc[i] != 0;
        o.tie[i] = i > 0 && e.tie[i] != 0;
    }
}

// the share of a velocity draw that is taken off (rf_vf): Velocity Range's, or all of an edited one
static double velShare(const Params& p, const Edits& e)
{
    return p.edit && e.has ? 1.0 : p.vrng;
}

// the steps after step i, in this cycle, tied into it (rf_tie)
static int tiedAfter(const Pattern& o, int i, int steps)
{
    int k = 0;
    for (int j = i + 1; j < steps && o.tie[j]; ++j)
        ++k;
    return k;
}

// Rotate (rf_ix, rf_col): the step of the pattern that plays at step c of a cycle, and the step of
// the cycle where step i of the pattern plays
static inline int patternStep(int c, int rot, int steps)
{
    const double j = double(c - rot);
    return int(j - double(steps) * std::floor(j / double(steps)));
}
static inline int cycleStep(int i, int rot, int steps) { return patternStep(i, -rot, steps); }

// one mutation (rf_mut): every step but the first draws three values, and Mutate's share of them
// plays or rests anew and takes a new note of the range
static void mutate(const Params& p, Pattern& o)
{
    const int top = kScales[p.scale][0] * p.octs;
    for (int i = 1; i < kMaxSteps; ++i)
    {
        const double r = pm(o.ms), g = pm(o.ms), d = pm(o.ms);
        if (r < p.mut)
        {
            o.on[i] = g < p.dens;
            o.deg[i] = std::min(top, int(std::floor(d * double(top + 1))));
        }
    }
}

// the note degree g above the root plays when key n leads (the root: the scale note at or below n)
static int noteFor(int n, int g, const Params& p)
{
    const int s = p.scale;
    const int pc = (n - p.key + 120) % 12;
    int d = kScales[s][0] - 1;
    while (d > 0 && kScales[s][1 + d] > pc)
        --d;
    return n - pc + semi(s, d + g);
}

// Follow (rf_fsh): the degrees the riff moves up, the follow note's degree in the scale (0 with none)
static int followShift(int fnote, const Params& p)
{
    const int s = p.scale;
    const int pc = (fnote - p.key + 120) % 12;
    int d = kScales[s][0] - 1;
    while (d > 0 && kScales[s][1 + d] > pc)
        --d;
    return p.fol > 0 && fnote >= 0 ? d : 0;
}

// ---- the MIDI processing ----------------------------------------------------------------------

class RiffProcessor
{
public:
    static constexpr int kKeysMax = 128;
    static constexpr int kOutMax = 8192;

    void setSampleRate(double sr) { fSr = sr; }

    // @init
    void reset()
    {
        fStn = 0;
        fRun = false;
        fCurNote = -1;
        fCurCh = 0;
        fCurOff = 0.0;
        fCurStep = -1;
        fPos = 0.0;
        fWasPlay = false;
        fNk = 0.0;
        fNst = 0.0;
        fLastK = -1000000000.0;
        fOutN = 0;
        fCyc = 0;
        fMutations = 0;
        fFnote = -1;
    }

    // @slider
    void setParams(const Params& p)
    {
        fP = p;
        generate(fP, fPat);
        applyEdits(fP, fEd, fPat);
        fCyc = 0;
        fMutations = 0;
    }

    // the edited pattern (the JSFX's @serialize when it reads: rf_gen() again)
    void setEdits(const Edits& e)
    {
        fEd = e;
        setParams(fP);
    }

    // the start of @block: the host's tempo, whether it plays and its beat position
    void begin(double tempo, bool playing, double beat)
    {
        fOutN = 0;
        fSpb = fSr * 60.0 / std::max(tempo, 1.0);
        fSb = stepBeats(fP.rate);
        fSl = fSb * fSpb;
        fPlay = playing;
        if (!fPlay && fWasPlay)
            stop(fPos);
        if (fPlay && !fWasPlay)
            fLastK = -1000000000.0;
        fWasPlay = fPlay;
        if (fPlay)
        {
            fB0 = beat;
            fNk = std::ceil(fB0 / fSb - 0.000001);
            if (fNk == fLastK)
                fNk += 1.0;
            fNst = fPos + (fNk * fSb - fB0) * fSpb;
        }
    }

    void input(uint32_t ofs, int a, int b, int c)
    {
        const double t = fPos + ofs;
        advance(t);
        in(t, a, b, c);
    }

    // the rest of the block, then what goes out: send(offset, status, d1, d2) in time order
    template <class Send>
    void end(uint32_t frames, Send&& send)
    {
        advance(fPos + frames);
        for (int i = 0; i < fOutN; ++i)
            send(fOut[i].ofs, fOut[i].a, fOut[i].b, fOut[i].c);
        fOutN = 0;
        fPos += frames;
    }

    const Pattern& pattern() const { return fPat; }
    int step() const { return fRun ? fCurStep : -1; }
    int root() const { return fRun && fStn > 0 ? fStk[fStn - 1] & 127 : -1; }
    int sounding() const { return fCurNote; }
    int mutations() const { return fMutations; }

private:
    struct Out { uint32_t ofs; int a, b, c; };

    void send(double t, int a, int b, int c)
    {
        if (fOutN < kOutMax)
            fOut[fOutN++] = Out { uint32_t(t - fPos), a, b, c };
    }

    int vel(int v0, int i) const
    {
        double x = double(v0) * (1.0 - velShare(fP, fEd) * fPat.vr[i]);
        if (fPat.acc[i])
            x += (127.0 - x) * 0.6;
        return int(std::max(1.0, std::min(127.0, std::floor(x + 0.5))));
    }

    void off(double t)
    {
        if (fCurNote >= 0)
        {
            send(t, 0x80 | fCurCh, fCurNote, 0);
            fCurNote = -1;
        }
    }

    void stop(double t)
    {
        off(t);
        fStn = 0;
        fRun = false;
        fCurStep = -1;
    }

    // Held Chord (rf_chord): degree g on the keys held, lowest first, then the octaves above
    int chordNote(int g) const
    {
        int chd[kKeysMax];
        int k = 0;
        for (int i = 0; i < fStn; ++i)
        {
            const int n = fStk[i] & 127;
            bool ins = true;
            for (int j = 0; ins && j < k; ++j)
                if (chd[j] == n)
                    ins = false;
            if (ins)
            {
                int j = k;
                while (j > 0 && chd[j - 1] > n)
                {
                    chd[j] = chd[j - 1];
                    --j;
                }
                chd[j] = n;
                ++k;
            }
        }
        const int gg = int(std::floor(double(g) * double(k) / double(kScales[fP.scale][0])));
        return chd[gg % k] + 12 * (gg / k);
    }

    void stepAt(double t, double ex)
    {
        const double never = 1152921504606846976.0; // 2^60
        const int steps = fP.steps;
        const int p = int(fNk - double(steps) * std::floor(fNk / double(steps)));
        if (p == 0 && fNk > 0.0)
        {
            ++fCyc;
            if (fP.mut > 0.0 && fCyc % fP.mevery == 0)
            {
                mutate(fP, fPat);
                ++fMutations;
            }
        }
        const int i = patternStep(p, fP.rot, steps); // Rotate (rf_ix)
        if (fRun && fPat.tie[i] && fCurNote >= 0)
            fCurStep = p; // a tied step (Edit): the note before goes on sounding
        else if (fRun)
        {
            fCurStep = p;
            if (!fP.leg)
                off(t);
            if (fPat.on[i])
            {
                const int s = fStk[fStn - 1];
                const int n = fP.chord ? chordNote(fPat.deg[i]) : noteFor(s & 127, fPat.deg[i] + followShift(fFnote, fP), fP);
                if (n >= 0 && n <= 127)
                {
                    if (fP.leg && fCurNote == n && fCurCh == s / 128)
                        fCurOff = never; // Legato: the same pitch is held
                    else
                    {
                        const int on0 = fCurNote, ch0 = fCurCh;
                        fCurCh = s / 128;
                        fCurNote = n;
                        send(t, 0x90 | fCurCh, n, vel(fStv[fStn - 1], i));
                        if (fP.leg && on0 >= 0)
                            send(t, 0x80 | ch0, on0, 0);
                        fCurOff = fP.leg ? never
                                         : std::max(t + 1.0, std::floor(ex + fSl * (double(tiedAfter(fPat, i, steps)) + fP.nlen) + 0.001));
                    }
                }
                else if (fP.leg)
                    off(t);
            }
            else if (fP.leg)
                off(t);
        }
        fLastK = fNk;
        fNk += 1.0;
        fNst = fPlay ? fPos + (fNk * fSb - fB0) * fSpb : fNst + fSl;
    }

    void advance(double tend)
    {
        const double never = 1152921504606846976.0; // 2^60
        // a step lands on the sample its exact time falls in (0.001 more, as in the JSFX)
        for (;;)
        {
            const double to = fCurNote >= 0 ? fCurOff : never;
            const double ts = (fPlay || fRun) ? std::max(fPos, std::floor(fNst + 0.001)) : never;
            if (to <= ts && to < tend)
                off(to);
            else if (ts < tend)
                stepAt(ts, fNst);
            else
                break;
        }
    }

    void del(int s)
    {
        int f = -1;
        for (int i = 0; f < 0 && i < fStn; ++i)
            if (fStk[i] == s)
                f = i;
        if (f < 0)
            return;
        for (int i = f; i + 1 < fStn; ++i)
        {
            fStk[i] = fStk[i + 1];
            fStv[i] = fStv[i + 1];
        }
        --fStn;
    }

    void in(double t, int a, int b, int c)
    {
        const int st = a & 0xF0, ch = a & 0x0F, s = ch * 128 + b;
        if (st == 0x90 && c > 0 && ((fP.fol == 1 && b < fP.fsplit) || (fP.fol == 2 && ch == fP.fch)))
        {
            // a follow note (Follow): the riff moves from its next step; Changes passes it on
            fFnote = b;
            if (fP.fol == 2)
                send(t, a, b, c);
        }
        else if (st == 0x90 && c > 0)
        {
            del(s);
            if (fStn < kKeysMax)
            {
                fStk[fStn] = s;
                fStv[fStn] = c;
                ++fStn;
            }
            if (!fRun)
            {
                fRun = true;
                if (!fPlay)
                {
                    fNk = 0.0;
                    fNst = t;
                }
            }
        }
        else if (st == 0x80 || st == 0x90)
        {
            del(s);
            if (fStn == 0 && fRun)
            {
                off(t);
                fRun = false;
                fCurStep = -1;
            }
            if (fP.fol == 2 && ch == fP.fch)
                send(t, a, b, c);
        }
        else if (st == 0xA0)
        {
            if (fStn > 0 && fCurNote >= 0 && fStk[fStn - 1] == s)
                send(t, 0xA0 | fCurCh, fCurNote, c);
        }
        else if (st == 0xB0 && (b == 120 || b == 123))
        {
            for (int i = 0; i < fStn;)
            {
                if (fStk[i] / 128 == ch)
                    del(fStk[i]);
                else
                    ++i;
            }
            if (fCurNote >= 0 && fCurCh == ch)
                off(t);
            if (fStn == 0 && fRun)
            {
                off(t);
                fRun = false;
                fCurStep = -1;
            }
            send(t, a, b, c);
        }
        else
            send(t, a, b, c);
    }

    Params fP;
    Edits fEd;
    Pattern fPat;
    double fSr = 44100.0;
    int fStk[kKeysMax] = {}, fStv[kKeysMax] = {};
    int fStn = 0;
    bool fRun = false;
    int fCurNote = -1, fCurCh = 0, fCurStep = -1;
    double fCurOff = 0.0;
    double fPos = 0.0;
    bool fWasPlay = false, fPlay = false;
    double fNk = 0.0, fNst = 0.0, fLastK = -1000000000.0;
    double fSpb = 0.0, fSb = 0.25, fSl = 0.0, fB0 = 0.0;
    int fCyc = 0, fMutations = 0;
    int fFnote = -1; // the last follow note (Follow), -1 = none yet
    Out fOut[kOutMax];
    int fOutN = 0;
};

} // namespace nullriff
