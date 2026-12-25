/*
 * NULL JSFX - Looper, framework-independent DSP core
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Port of DATA/Effects/null_jsfx/looper.jsfx, computed in double like EEL2, in its order of
 * operations. A phrase looper with a 60 s stereo loop: Mode acts when it changes (from the
 * parameter or from MIDI notes C1 D1 E1 F1 G1 under MIDI Control), never moving the parameter
 * itself. The loop lives in setSampleRate's buffers and survives reset() (a transport start, where
 * REAPER resets the plugin and the JSFX runs its null_tr()): only the position goes back to the
 * start and a running recording starts again. A new sample rate empties it, as in the JSFX.
 */

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace nulllooper {

struct MidiMsg {
    uint32_t frame;
    uint8_t status, d1, d2;
};

// the sliders as the JSFX holds them (doubles)
struct Params {
    double mode = 0, length = 0, feedback = 100, loopDb = 0, dryDb = 0, reverse = 0, speed = 1, fadeMs = 5, midi = 0;
};

// EEL2's fuzzy != (and ==): values closer than 1e-5 are equal
inline bool eelNe(double a, double b) noexcept { return std::fabs(a - b) >= 0.00001; }

class Looper {
public:
    // @init (null_init): new buffers, an empty loop
    void setSampleRate(double sr)
    {
        fSr = sr;
        fSize = int(std::min(std::ceil(sr * 60), 16775168.0));
        fL.assign(size_t(fSize), 0.0);
        fR.assign(size_t(fSize), 0.0);
        fLen = 0;
        fWlen = 0;
        fPos = 0;
        fSt = 0;
        fFixed = false;
        fModeSl = -1;
        fBars = 0;
    }

    // null_tr(): a transport start keeps the loop; it plays from its start, a recording restarts
    void reset()
    {
        fPos = 0;
        if (fSt == 1)
            startRec();
    }

    // the host's tempo and time signature, for the bar lengths (the JSFX's tempo, ts_num, ts_denom)
    void setTime(double tempo, double num, double denom) noexcept
    {
        fTempo = tempo;
        fNum = num;
        fDenom = denom;
    }

    // @slider (update())
    void setParams(const Params& p)
    {
        fP = p;
        fFb = p.feedback / 100;
        fLoopG = std::pow(10.0, p.loopDb / 20);
        fDryG = p.dryDb <= -60 ? 0.0 : std::pow(10.0, p.dryDb / 20);
        fRev = p.reverse >= 0.5;
        fSpd = p.speed < 0.5 ? 0.5 : p.speed < 1.5 ? 1.0 : 2.0;
        fFadeN = std::floor(p.fadeMs * fSr / 1000);
        fMidiOn = p.midi >= 0.5;
        if (eelNe(p.mode, fModeSl))
        {
            fModeSl = p.mode;
            setMode(p.mode);
        }
    }

    template <typename T>
    void process(const T* inL, const T* inR, T* outL, T* outR, uint32_t frames, const MidiMsg* midi, uint32_t midiCount)
    {
        uint32_t mi = 0;
        for (uint32_t n = 0; n < frames; ++n)
        {
            // MIDI Control: a note-on of C1, D1, E1, F1 or G1 sets the mode at its sample
            while (mi < midiCount && midi[mi].frame <= n)
            {
                const MidiMsg& m = midi[mi];
                if (fMidiOn && (m.status & 0xF0) == 0x90 && m.d2 > 0)
                {
                    const int k = m.d1;
                    if (k == 36) setMode(1);
                    else if (k == 38) setMode(2);
                    else if (k == 40) setMode(3);
                    else if (k == 41) setMode(0);
                    else if (k == 43) setMode(4);
                }
                ++mi;
            }

            const double inl = inL[n], inr = inR[n];
            double ol = inl * fDryG, orr = inr * fDryG;

            if (fSt == 1)
            {
                // recording: the input goes into the loop, the output is the input
                const int wi = int(std::floor(fPos));
                fL[size_t(wi)] = inl;
                fR[size_t(wi)] = inr;
                if (wi >= fWlen)
                    fWlen = wi + 1;
                fPos += 1;
                if (fFixed)
                {
                    if (fPos >= fLen)
                        fPos = 0;
                }
                else if (fPos >= fSize)
                {
                    // Free past 60 s: a 60 s loop that Record keeps replacing
                    fFixed = true;
                    fLen = fSize;
                    fPos = 0;
                }
            }
            else if (fSt >= 2 && fLen > 0)
            {
                const double fp = std::floor(fPos);
                const double fg = fFadeN > 0 ? std::min(1.0, std::min(fp + 1, double(fLen) - fp) / fFadeN) : 1.0;
                double ll, lr;
                if (fSt == 2 && fSpd == 1 && !fRev)
                {
                    // overdub at Normal speed forward
                    const int wi = int(fp);
                    if (wi > fWlen)
                    {
                        std::fill(fL.begin() + fWlen, fL.begin() + wi, 0.0);
                        std::fill(fR.begin() + fWlen, fR.begin() + wi, 0.0);
                    }
                    ll = wi < fWlen ? fL[size_t(wi)] : 0.0;
                    lr = wi < fWlen ? fR[size_t(wi)] : 0.0;
                    fL[size_t(wi)] = ll * fFb + inl;
                    fR[size_t(wi)] = lr * fFb + inr;
                    if (wi >= fWlen)
                        fWlen = wi + 1;
                    fPos += 1;
                }
                else
                {
                    double rp = fRev ? double(fLen) - 1 - fPos : fPos;
                    if (rp < 0)
                        rp += fLen;
                    ll = rd(fL, rp);
                    lr = rd(fR, rp);
                    fPos += fSpd;
                }
                if (fPos >= fLen)
                    fPos -= fLen;
                ol += ll * fLoopG * fg;
                orr += lr * fLoopG * fg;
            }

            outL[n] = static_cast<T>(ol);
            outR[n] = static_cast<T>(orr);
        }
    }

    // for the interface: read only
    int state() const noexcept { return fSt; }
    bool fixedLength() const noexcept { return fFixed; }
    int length() const noexcept { return fLen; }
    int recorded() const noexcept { return fWlen; }
    int capacity() const noexcept { return fSize; }
    double position() const noexcept { return fPos; }
    double bars() const noexcept { return fBars; }
    bool reversed() const noexcept { return fRev; }
    double speed() const noexcept { return fSpd; }
    double sampleRate() const noexcept { return fSr; }
    // the loop's peak over [a, b), from 8 samples across it, as the GFX draws it
    double peak(int a, int b) const noexcept
    {
        double p = 0;
        for (int k = 0; k < 8; ++k)
        {
            const int i = int(std::floor(a + double(b - a) * k / 8));
            if (i < fWlen && i < fSize)
                p = std::max(p, std::max(std::fabs(fL[size_t(i)]), std::fabs(fR[size_t(i)])));
        }
        return p;
    }

private:
    // start_rec()
    void startRec()
    {
        fSt = 1;
        fPos = 0;
        fWlen = 0;
        fBars = fP.length < 0.5 ? 0.0 : std::pow(2.0, std::floor(fP.length + 0.5) - 1);
        if (fBars > 0)
        {
            fFixed = true;
            const double beats = fBars * (fNum > 0 ? fNum : 4) * 4 / (fDenom > 0 ? fDenom : 4);
            fLen = int(std::min(double(fSize),
                                std::max(64.0, std::floor(beats * 60 / (fTempo > 0 ? fTempo : 120) * fSr + 0.5))));
        }
        else
        {
            fFixed = false;
            fLen = 0;
        }
    }

    // set_mode(m): 0 Stop, 1 Record, 2 Overdub, 3 Play, 4 Clear
    void setMode(double mv)
    {
        const int m = int(std::max(0.0, std::min(4.0, std::floor(mv + 0.5))));
        const int was = fSt;
        if (fSt == 1 && !fFixed && m != 1)
        {
            fLen = fWlen >= 64 ? fWlen : 0;
            fWlen = fLen;
        }
        if (m == 1)
            startRec();
        else if (m == 2)
        {
            if (fLen == 0)
                startRec();
            else
            {
                if (was == 1)
                    fPos = 0;
                fSt = 2;
            }
        }
        else if (m == 3)
        {
            if (was == 1)
                fPos = 0;
            fSt = 3;
        }
        else if (m == 4)
        {
            fLen = 0;
            fWlen = 0;
            fPos = 0;
            fSt = 0;
        }
        else
        {
            fPos = 0;
            fSt = 0;
        }
    }

    // rd(): the loop at position p, between the samples, silence where nothing was recorded
    double rd(const std::vector<double>& b, double p) const noexcept
    {
        const double fi = std::floor(p);
        const double f = p - fi;
        const int i = int(fi);
        int i2 = i + 1;
        if (i2 >= fLen)
            i2 = 0;
        const double a = i < fWlen ? b[size_t(i)] : 0.0;
        const double c = i2 < fWlen ? b[size_t(i2)] : 0.0;
        return a + (c - a) * f;
    }

    double fSr = 48000.0;
    std::vector<double> fL, fR;
    int fSize = 1, fLen = 0, fWlen = 0, fSt = 0;
    bool fFixed = false, fRev = false, fMidiOn = false;
    double fPos = 0, fModeSl = -1, fBars = 0;
    double fFb = 1, fLoopG = 1, fDryG = 1, fSpd = 1, fFadeN = 0;
    double fTempo = 120, fNum = 4, fDenom = 4;
    Params fP;
};

} // namespace nulllooper
