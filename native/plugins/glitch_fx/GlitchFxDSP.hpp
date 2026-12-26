/*
 * NULL JSFX - Glitch FX, framework-independent DSP core
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Port of DATA/Effects/null_jsfx/glitch_fx.jsfx, computed in double like EEL2. Every 1/Rate
 * seconds an "event" grabs the latest slice of audio (Stutter Length, a 1/x note at the host
 * tempo) and loops it; Gate chops it, Pitch Shift replays it faster or slower, Reverse plays
 * some events backwards, Tape Stop slows some events to a halt and Granular loops a Hann
 * grain. Without Stutter the effects act on the live signal. The dice use the same exact
 * Park-Miller generator as the JSFX (prand), so both give the same output.
 * Trigger MIDI: held notes C3..F3 (60..65) play Stutter, Gate, Pitch Shift, Reverse, Tape Stop
 * and Granular, each note-on starts an event, the latest note's velocity scales the Mix; F#3,
 * G3 and G#3 (66..68, beta) add Filter Sweep, Crush and Half Speed on top, without a new event.
 * Auto Pattern (4.8, beta): while the transport plays (Trigger Auto), a pattern of Pattern Bars
 * bars plays the switched-on effects on the sixteenths, as the JSFX's pat_make() writes it, from
 * its own Park-Miller generator seeded by Pattern Seed and the pattern's block of bars.
 */

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace nullglitch {

static constexpr double kPiEel = 3.141592653589793; // EEL2 $pi

struct Params {
    double rate = 4.0;      // events per second
    double lengthDiv = 8.0; // stutter slice = a 1/x note
    bool stutter = true;
    double gateDepth = 30.0;
    bool gate = false;
    double pitchSt = 0.0;
    bool pitch = false;
    double revChance = 0.0;
    bool reverse = false;
    double tapeMs = 300.0;
    bool tape = false;
    double grainMs = 200.0;
    bool granular = false;
    double mixPct = 50.0;
    bool midi = false; // Trigger MIDI
    double sweepMs = 800.0; // F#3 Filter Sweep: 18 kHz to 200 Hz in this time
    double crushBits = 6.0; // G3 Crush
    bool autoPattern = false;
    double patBars = 2.0;
    double patDensity = 50.0;
    double patSeed = 1.0;
};

// the host's position for Auto Pattern: as the JSFX's play_state, qn_pos - qn_org and ts_num / ts_denom
struct Transport {
    bool playing = false;
    double qn = 0.0;  // quarter notes from the meter section's start, at the block's first frame
    double num = 4.0; // time signature (0: none reported)
    double den = 4.0;
};

// one MIDI message at its frame in the block
struct MidiMsg {
    uint32_t frame;
    uint8_t status, data1, data2;
};

// EEL2's x % y: both sides made positive and truncated to integers
inline double eelMod(double a, double b) noexcept
{
    const uint64_t ia = uint64_t(std::fabs(a)), ib = uint64_t(std::fabs(b));
    return ib ? double(ia % ib) : 0.0;
}

// The display (glitch_fx_gfx.jsfx draws the same): the level of the wet signal at time t
// (seconds) for the settings, ignoring the random Reverse and Tape Stop. Also gives the
// playhead inside the loop (0..1), or -1 when Stutter is off.
inline double displayLevel(const Params& p, double bpm, double t, double* head) noexcept
{
    const double evl = 1.0 / p.rate;
    const double sl = std::min(2.0, 240.0 / bpm / p.lengthDiv);
    const double ll = p.granular ? std::min(p.grainMs / 1000.0, sl) : sl;
    const double te = t - std::floor(t / evl) * evl;
    double env = 1.0;
    *head = -1.0;
    if (p.stutter)
    {
        double rp = te * (p.pitch ? std::pow(2.0, p.pitchSt / 12.0) : 1.0);
        rp -= std::floor(rp / ll) * ll;
        const double ph = rp / ll;
        env = p.granular ? 0.5 - 0.5 * std::cos(2.0 * M_PI * ph) : std::min(1.0, std::min(ph, 1.0 - ph) * ll / 0.003);
        *head = ph;
    }
    if (p.gate)
    {
        const double per = sl / 2.0;
        if (te - std::floor(te / per) * per > sl / 4.0)
            env *= 1.0 - p.gateDepth / 100.0;
    }
    return env;
}

class GlitchProcessor {
public:
    // @init: a 4 s stereo buffer, cleared, and the generator reseeded
    void setSampleRate(double sr)
    {
        fSr = sr;
        fSize = std::ceil(sr * 4.0);
        fL.assign(size_t(fSize), 0.0);
        fR.assign(size_t(fSize), 0.0);
        reset();
    }

    // the JSFX's null_init() without the allocation: a transport start (null_tr()) and @init
    void reset()
    {
        std::fill(fL.begin(), fL.end(), 0.0);
        std::fill(fR.begin(), fR.end(), 0.0);
        fW = 0;
        fEvCnt = 1000000000.0;
        fSliceStart = 0.0;
        fRead = 0.0;
        fSpeed = 1.0;
        fDir = 1.0;
        fTape = 0.0;
        fRRead = 0.0;
        fG1ph = 0.0; fG2ph = 0.5;
        fG1st = fG2st = 0.0;
        fSeed = 12345.0;
        for (int k = 0; k < 16; ++k)
            fHeld[k] = fHVel[k] = 0.0;
        fFsT = 0.0;
        fFs1l = fFs2l = fFs1r = fFs2r = 0.0;
        fCrC = 0.0;
        fCrL = fCrR = 0.0;
        fFsK = std::log(200.0 / 18000.0);
        fStamp = 0.0;
        fMNew = false;
        fMTgt = 0.0;
        fMAmt = 0.0;
        fMK = 1.0 - std::exp(-1.0 / (fSr * 0.005));
        for (int k = 0; k < kPatMax; ++k)
            fPatT[k] = 0.0;
        fPatCur = -1000000000.0;
        fPatLast = -1000000000.0;
        fPatNew = false;
        fPatMask = 0.0;
        fPatN = 1.0;
        fPatPsm = 0.0;
        fPat = false;
        updateParams();
    }

    // the effects the held MIDI notes play (bit k = note 60 + k), for the display
    int heldMask() const noexcept
    {
        int m = 0;
        for (int k = 0; k < 9; ++k)
            if (fHeld[k] > 0.0)
                m |= 1 << k;
        return m;
    }

    // Auto Pattern: 64 + the effects of the sixteenth now while it plays, else 0 (the display)
    int patternMask() const noexcept { return fPat ? 64 + int(fPatMask) : 0; }

    // @slider
    void setParams(const Params& p)
    {
        fP = p;
        updateParams();
    }

    template <typename T>
    void process(const T* inL, const T* inR, T* outL, T* outR, uint32_t frames, double tempo,
                 const MidiMsg* midi = nullptr, uint32_t midiCount = 0, const Transport& tr = Transport())
    {
        // Auto Pattern: where the block starts, in quarter notes from the meter section's start
        fPat = fP.autoPattern && !fP.midi && tr.playing;
        const double patQ0 = tr.qn;
        const double patQi = (tempo > 0.0 ? tempo : 120.0) / (60.0 * fSr);
        const double patBl = tr.num > 0.0 && tr.den > 0.0 ? tr.num * (4.0 / tr.den) : 4.0;
        fPatPs = std::max(1.0, std::floor(patBl * 4.0 + 0.5));
        uint32_t mi = 0;
        for (uint32_t i = 0; i < frames; ++i)
        {
            // MIDI notes due now: C3..F3 held / released, all notes off
            for (; mi < midiCount && midi[mi].frame <= i; ++mi)
                applyMidi(midi[mi]);
            if (fPat)
            {
                // Auto Pattern: the sixteenth now, a new pattern at each block of Pattern Bars bars
                // 1/1000 of a sample late, so a tie at a grid point falls the same way in every form
                const double q = patQ0 + double(i) * patQi + 0.001 * patQi;
                const double bar = std::floor(q / patBl);
                const double pb = std::floor(bar / fPatBars);
                if (pb != fPatCur || fPatPs != fPatPsm)
                {
                    patMake(pb);
                    fPatCur = pb;
                    fPatPsm = fPatPs;
                }
                const double st = std::min(fPatPs - 1.0, std::floor((q - bar * patBl) * 4.0));
                double ix = (bar - pb * fPatBars) * fPatPs + st;
                ix -= std::floor(ix / fPatN) * fPatN;
                fPatMask = fPatT[int(ix)];
                const double g = pb * 10000.0 + ix;
                if (g != fPatLast)
                {
                    fPatLast = g;
                    if (fPatMask > 0.0)
                        fPatNew = true;
                }
            }
            // the switches: the sliders, or under Trigger MIDI the held notes, or the pattern's step
            bool swSt, swGate, swPitch = false, swRev = false, swTape = false, swGran;
            bool swFs = false, swCr = false, swHs = false;
            if (fPat)
            {
                const int pm = int(fPatMask);
                swSt = (pm & 1) != 0; swGate = (pm & 2) != 0; swPitch = (pm & 4) != 0;
                swRev = (pm & 8) != 0; swTape = (pm & 16) != 0; swGran = (pm & 32) != 0;
                fMAmt += ((fPatMask > 0.0 ? 1.0 : 0.0) - fMAmt) * fMK;
                fMNew = fPatNew;
                fPatNew = false;
            }
            else if (fP.midi)
            {
                swSt = fHeld[0] > 0.0; swGate = fHeld[1] > 0.0; swPitch = fHeld[2] > 0.0;
                swRev = fHeld[3] > 0.0; swTape = fHeld[4] > 0.0; swGran = fHeld[5] > 0.0;
                swFs = fHeld[6] > 0.0; swCr = fHeld[7] > 0.0; swHs = fHeld[8] > 0.0;
                fMAmt += (fMTgt - fMAmt) * fMK;
            }
            else
            {
                swSt = fP.stutter; swGate = fP.gate; swGran = fP.granular;
            }

            const double s0 = inL[i], s1 = inR[i];
            fL[size_t(fW)] = s0;
            fR[size_t(fW)] = s1;

            const double bpm = tempo > 0.0 ? tempo : 120.0;
            const double sliceLen = std::max(16.0, std::min(fSize / 2.0, std::floor(fSr * (240.0 / bpm / fP.lengthDiv))));
            const double loopLen = swGran ? std::min(fGrainLen, sliceLen) : sliceLen;

            fEvCnt += 1.0;
            if (fP.midi || fPat)
            {
                // a note-on starts a new event; Reverse and Tape Stop follow their notes
                if (fMNew)
                {
                    fMNew = false;
                    fEvCnt = 0.0;
                    fSliceStart = fW - sliceLen;
                    fRead = 0.0;
                    fRRead = 0.0;
                }
                fDir = swRev ? -1.0 : 1.0;
                fTape = swTape ? 1.0 : 0.0;
            }
            else if (fEvCnt >= fEvLen)
            {
                fEvCnt = 0.0;
                fSliceStart = fW - sliceLen;
                fRead = 0.0;
                fRRead = 0.0;
                fDir = (fP.reverse && prand(100.0) < fRevChance) ? -1.0 : 1.0;
                fTape = (fP.tape && prand(100.0) < 30.0) ? 1.0 : 0.0;
            }

            fSpeed = fP.midi || fPat ? (swPitch ? fPitchM : 1.0) : fPitch;
            if (swHs)
                fSpeed *= 0.5;
            if (fTape != 0.0)
                fSpeed *= std::max(0.0, 1.0 - fEvCnt / fTapeLen);

            double wl, wr;
            if (swSt)
            {
                fRead += fSpeed;
                if (fRead >= loopLen)
                    fRead -= loopLen;
                const double pos = fDir > 0.0 ? fSliceStart + fRead : fSliceStart + (loopLen - 1.0 - fRead);
                wl = rd(fL, pos);
                wr = rd(fR, pos);
                const double ph = fRead / loopLen;
                const double win = swGran ? 0.5 - 0.5 * std::cos(2.0 * M_PI * ph)
                                               : std::min(1.0, std::min(ph, 1.0 - ph) * (loopLen / (0.003 * fSr)));
                wl *= win;
                wr *= win;
            }
            else if (swGran)
            {
                const double gstep = 1.0 / fGrainLen;
                fG1ph += gstep;
                if (fG1ph >= 1.0)
                {
                    fG1ph -= 1.0;
                    fG1st = fW - fGrainLen * (std::max(fSpeed, 1.0) + 1.0) - prand(fGrainLen);
                }
                fG2ph += gstep;
                if (fG2ph >= 1.0)
                {
                    fG2ph -= 1.0;
                    fG2st = fW - fGrainLen * (std::max(fSpeed, 1.0) + 1.0) - prand(fGrainLen);
                }
                const double gp1 = fDir > 0.0 ? fG1ph : 1.0 - fG1ph;
                const double gp2 = fDir > 0.0 ? fG2ph : 1.0 - fG2ph;
                const double gw1 = 0.5 - 0.5 * std::cos(2.0 * M_PI * fG1ph);
                const double gw2 = 0.5 - 0.5 * std::cos(2.0 * M_PI * fG2ph);
                const double p1 = fG1st + gp1 * fGrainLen * fSpeed, p2 = fG2st + gp2 * fGrainLen * fSpeed;
                wl = rd(fL, p1) * gw1 + rd(fL, p2) * gw2;
                wr = rd(fR, p1) * gw1 + rd(fR, p2) * gw2;
            }
            else if (fDir < 0.0)
            {
                fRRead += fSpeed;
                if (fRRead >= sliceLen)
                {
                    fRRead -= sliceLen;
                    fSliceStart = fW - sliceLen;
                }
                const double pos = fSliceStart + (sliceLen - 1.0 - fRRead);
                wl = rd(fL, pos);
                wr = rd(fR, pos);
                const double ph = fRRead / sliceLen;
                const double win = std::min(1.0, std::min(ph, 1.0 - ph) * (sliceLen / (0.003 * fSr)));
                wl *= win;
                wr *= win;
            }
            else
            {
                fRead += 1.0 - fSpeed;
                if (swHs)
                {
                    // Half Speed: falls behind the live signal, back to it before the buffer runs out
                    if (fRead < 0.0)
                        fRead = 0.0;
                    if (fRead >= fSize - 64.0)
                        fRead = 0.0;
                }
                else
                {
                    if (fRead < 0.0)
                        fRead += 0.05 * fSr;
                    if (fRead >= 0.05 * fSr)
                        fRead -= 0.05 * fSr;
                }
                wl = rd(fL, fW - 1.0 - fRead);
                wr = rd(fR, fW - 1.0 - fRead);
            }

            if (swGate)
            {
                if (eelMod(fEvCnt, std::max(16.0, sliceLen / 2.0)) > sliceLen / 4.0)
                {
                    wl *= 1.0 - fGateDepth;
                    wr *= 1.0 - fGateDepth;
                }
            }

            if (swCr)
            {
                // Crush: fewer bits, each value held fCrN samples
                if (fCrC == 0.0)
                {
                    double q = wl * fCrQ;
                    q += 0.5;
                    fCrL = std::floor(q) / fCrQ;
                    q = wr * fCrQ;
                    q += 0.5;
                    fCrR = std::floor(q) / fCrQ;
                }
                fCrC += 1.0;
                if (fCrC >= fCrN)
                    fCrC = 0.0;
                wl = fCrL;
                wr = fCrR;
            }
            else
                fCrC = 0.0;
            if (swFs)
            {
                // Filter Sweep: a resonant low-pass (TPT state-variable, k = 0.7), 18 kHz to 200 Hz
                double q = fFsT / fFsLen;
                q = std::min(1.0, q);
                q *= fFsK;
                double f = 18000.0 * std::exp(q);
                f = std::min(f, 0.45 * fSr);
                double g = kPiEel * f;
                g /= fSr;
                g = std::tan(g);
                q = g + 0.7;
                q *= g;
                const double a1 = 1.0 / (1.0 + q);
                const double a2 = g * a1;
                const double a3 = g * a2;
                q = wl - fFs2l;
                double v1 = a1 * fFs1l + a2 * q;
                double v2 = fFs2l + a2 * fFs1l + a3 * q;
                fFs1l = 2.0 * v1 - fFs1l;
                fFs2l = 2.0 * v2 - fFs2l;
                wl = v2;
                q = wr - fFs2r;
                v1 = a1 * fFs1r + a2 * q;
                v2 = fFs2r + a2 * fFs1r + a3 * q;
                fFs1r = 2.0 * v1 - fFs1r;
                fFs2r = 2.0 * v2 - fFs2r;
                wr = v2;
                fFsT += 1.0;
            }
            else
                fFs1l = fFs2l = fFs1r = fFs2r = 0.0;

            fW += 1.0;
            if (fW >= fSize)
                fW = 0.0;

            const double mx = fP.midi || fPat ? fMix * fMAmt : fMix;
            outL[i] = static_cast<T>(s0 * (1.0 - mx) + wl * mx);
            outR[i] = static_cast<T>(s1 * (1.0 - mx) + wr * mx);
        }
    }

private:
    void updateParams()
    {
        fEvLen = std::max(1.0, std::floor(fSr / fP.rate));
        fPitch = fP.pitch ? std::pow(2.0, fP.pitchSt / 12.0) : 1.0;
        fGateDepth = fP.gateDepth / 100.0;
        fRevChance = fP.revChance;
        fTapeLen = std::max(1.0, fSr * (fP.tapeMs / 1000.0));
        fGrainLen = std::max(16.0, std::floor(fSr * (fP.grainMs / 1000.0)));
        fMix = fP.mixPct / 100.0;
        fPitchM = std::pow(2.0, fP.pitchSt / 12.0);
        fFsLen = std::max(1.0, fSr * fP.sweepMs / 1000.0);
        fCrQ = std::pow(2.0, fP.crushBits - 1.0);
        fCrN = std::max(1.0, std::floor(fSr / 11025.0));
        // Auto Pattern: the effects switched on (bit k = note 60 + k; none = Stutter)
        fPatBars = std::max(1.0, std::floor(fP.patBars + 0.5));
        fPatEn = (fP.stutter ? 1 : 0) + (fP.gate ? 2 : 0) + (fP.pitch ? 4 : 0) + (fP.reverse ? 8 : 0) +
                 (fP.tape ? 16 : 0) + (fP.granular ? 32 : 0);
        fPatOne = 1;
        for (int k = 0; k < 6; ++k)
            if (fPatEn & (1 << k))
            {
                fPatOne = 1 << k;
                break;
            }
        fPatCur = -1000000000.0;
    }

    // the pattern of pattern block pb, as pat_make() in the JSFX: per step 0 (no event) or the effects
    void patMake(double pb) noexcept
    {
        fPSeed = fP.patSeed * 7919.0 + pb * 104729.0;
        fPSeed = fPSeed - std::floor(fPSeed / 2147483646.0) * 2147483646.0 + 1.0;
        pprand(1.0);
        fPatN = std::min(double(kPatMax), fPatPs * fPatBars);
        for (int i = 0; i < int(fPatN); ++i)
        {
            const bool ev = pprand(100.0) < fP.patDensity;
            int m = 0;
            for (int k = 0; k < 6; ++k)
            {
                const bool b = pprand(2.0) < 1.0;
                if (b && (fPatEn & (1 << k)))
                    m += 1 << k;
            }
            if (ev && m == 0)
                m = fPatOne;
            fPatT[i] = ev ? double(m) : 0.0;
        }
    }

    // the pattern's own generator, as pprand() in the JSFX
    double pprand(double x) noexcept
    {
        fPSeed *= 16807.0;
        fPSeed -= std::floor(fPSeed / 2147483647.0) * 2147483647.0;
        return fPSeed / 2147483648.0 * x;
    }

    void applyMidi(const MidiMsg& m) noexcept
    {
        const int st = m.status & 0xF0, d = m.data1 & 0x7F, n = d - 60;
        if (st == 0x90 && m.data2 > 0 && n >= 0 && n < 9)
        {
            fStamp += 1.0;
            fHeld[n] = fStamp;
            fHVel[n] = double(m.data2);
            // C3..F3 start a new event; the sweep starts again from the top, Half Speed from now
            if (n < 6)
                fMNew = true;
            else if (n == 6)
                fFsT = 0.0;
            else if (n == 8)
                fRead = 0.0;
        }
        else if ((st == 0x80 || st == 0x90) && n >= 0 && n < 9)
        {
            fHeld[n] = 0.0;
            if (n == 8)
                fRead = 0.0;
        }
        else if (st == 0xB0 && (d == 120 || d == 123))
        {
            for (int k = 0; k < 16; ++k)
                fHeld[k] = 0.0;
            fRead = 0.0;
        }
        // the latest held note's velocity sets the amount
        fMTgt = 0.0;
        double b = 0.0;
        for (int k = 0; k < 9; ++k)
            if (fHeld[k] > b)
            {
                b = fHeld[k];
                fMTgt = fHVel[k] / 127.0;
            }
    }

    // random value in [0, x): Park-Miller in exact doubles, as prand() in the JSFX
    double prand(double x) noexcept
    {
        fSeed *= 16807.0;
        fSeed -= std::floor(fSeed / 2147483647.0) * 2147483647.0;
        return fSeed / 2147483648.0 * x;
    }

    // the JSFX's rd(): linear interpolation with one wrap each way
    double rd(const std::vector<double>& buf, double p) const noexcept
    {
        if (p < 0.0)
            p += fSize;
        if (p >= fSize)
            p -= fSize;
        const double i = std::floor(p);
        const double f = p - i;
        double i2 = i + 1.0;
        if (i2 >= fSize)
            i2 = 0.0;
        const double a = buf[size_t(i)];
        return a + (buf[size_t(i2)] - a) * f;
    }

    Params fP;
    double fSr = 48000.0, fSize = 1.0, fW = 0.0;
    std::vector<double> fL, fR;
    double fEvCnt = 0.0, fSliceStart = 0.0, fRead = 0.0, fSpeed = 1.0, fDir = 1.0, fTape = 0.0, fRRead = 0.0;
    double fG1ph = 0.0, fG2ph = 0.5, fG1st = 0.0, fG2st = 0.0, fSeed = 12345.0;
    double fHeld[16] = {}, fHVel[16] = {}, fStamp = 0.0, fMTgt = 0.0, fMAmt = 0.0, fMK = 0.0, fPitchM = 1.0;
    bool fMNew = false;
    double fFsT = 0.0, fFsLen = 1.0, fFsK = 0.0, fFs1l = 0.0, fFs2l = 0.0, fFs1r = 0.0, fFs2r = 0.0;
    double fCrC = 0.0, fCrN = 1.0, fCrQ = 32.0, fCrL = 0.0, fCrR = 0.0;
    static constexpr int kPatMax = 1024;
    double fPatT[kPatMax] = {};
    double fPatCur = -1000000000.0, fPatLast = -1000000000.0, fPatMask = 0.0, fPatN = 1.0, fPatPs = 16.0, fPatPsm = 0.0;
    double fPatBars = 2.0, fPSeed = 1.0;
    int fPatEn = 1, fPatOne = 1;
    bool fPatNew = false, fPat = false;
    double fEvLen = 1.0, fPitch = 1.0, fGateDepth = 0.0, fRevChance = 0.0, fTapeLen = 1.0, fGrainLen = 16.0, fMix = 0.5;
};

} // namespace nullglitch
