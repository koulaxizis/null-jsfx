/*
 * NULL JSFX - Sample Keys, framework-independent DSP core
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * A port of DATA/Effects/null_jsfx/sample_keys.jsfx, computed in double like EEL2 and in the
 * same order: 64 voices that read an instrument's notes with 4-point Hermite interpolation,
 * zones over the keyboard pitched from their root, velocity layers, round robin, loops, Attack,
 * Release, the sustain pedal, Transpose, Fine, Width, CC 11 expression and the mod wheel's
 * dynamics. Comments name the JSFX variables.
 *
 * An instrument is a nulldk::Kit (the same set format as the Drum Kit's; SampleKeysFiles.hpp
 * reads it off the audio thread). Call setSampleRate (the JSFX @init), setSet (a new
 * instrument, or none), setParams (@slider without the instrument loading), then per block
 * beginBlock (@block) with the block's MIDI and process.
 */

#pragma once

#include "../drum_kit/DrumKitDSP.hpp"

namespace nullsk {

using nulldk::Kit;
using nulldk::MidiEv;
using nulldk::kMaxEvents;
using nulldk::kZoneMax;
using nulldk::kZoneValues;
using nulldk::kMaxValues;

static constexpr int kVoices = 64; // NV

class SampleKeys {
public:
    struct Voice {
        bool on = false;     // V_ON
        double key = 0;      // V_KEY
        double zs = 0, ze = 0;
        double pos = 0, rate = 0;
        double gl = 0, gr = 0;
        double env = 0, age = 0;
        int st = 0;          // V_ST: 1 held, 2 held by the pedal, 3 let go
        double ls = 0, le = 0;
        double ll = 0, lr = 0;
        double att = 0;      // V_ATT
    };

    // the JSFX's @init: every voice stops, the pedal lifts
    void setSampleRate(double sr)
    {
        fSr = sr;
        for (Voice& v : fV)
            v = Voice();
        fAge = 0;
        fTl = fTr = 0;
        fSus = false;
        std::fill(fRrc, fRrc + kZoneMax, 0.0);
        fCc1 = fCc11 = 127;
        fExG = 1;
    }

    // a new instrument (or none: k.ok false): the voices stop (with their tail), the round
    // robin starts again. The set is swapped in; the old one comes back in k, to be freed off
    // the audio thread.
    void setSet(Kit& k)
    {
        killAll();
        std::swap(fSet.data, k.data);
        std::swap(fSet.channels, k.channels);
        std::swap(fSet.rate, k.rate);
        std::swap(fSet.frames, k.frames);
        std::swap(fSet.zones, k.zones);
        std::swap(fSet.ok, k.ok);
        for (int i = 0; i < kZoneMax * kZoneValues; ++i)
            std::swap(fSet.zt[i], k.zt[i]);
        if (!fSet.ok)
            fSet.zones = 0;
        std::fill(fRrc, fRrc + kZoneMax, 0.0);
    }

    // the instrument is being read: the JSFX reads it in @slider, so it is silent here until then
    void clearSet()
    {
        killAll();
        fSet.ok = false;
        fSet.zones = 0;
    }

    // slider1..slider11 (the JSFX @slider after the instrument)
    void setParams(const double* s)
    {
        fVol = std::pow(10.0, s[1] / 20);
        fVsens = s[2] / 100;
        fTransp = std::floor(s[3] + 0.5);
        fFine = s[4];
        fBaseR = fSet.rate / fSr;
        fAttInc = s[5] > 0 ? 1 / (s[5] * 0.001 * fSr) : 1;
        fRelC = std::exp(std::log(0.001) / (std::max(10.0, s[6]) * 0.001 * fSr));
        fUseSus = s[7] < 0.5;
        if (!fUseSus)
            pedalUp();
        fWid = s[8] / 100;
        fKt = std::exp(-1 / (0.002 * fSr));
        fUseX11 = s[9] >= 0.5;
        fUseDyn = s[10] >= 0.5;
        fExK = 1 - std::exp(-1 / (0.005 * fSr));
        exSet();
    }

    // @block: this block's MIDI (in time order), and a key let go and a key played from the
    // interface (note + 1, or 0)
    void beginBlock(const MidiEv* ev, uint32_t n, int previewOff, int preview)
    {
        fEv = ev;
        fNumEv = std::min<uint32_t>(n, uint32_t(kMaxEvents));
        fEvI = 0;
        fSi = 0;
        if (previewOff > 0)
            noteOff(double(previewOff - 1));
        if (preview > 0)
            noteOn(double(preview - 1), 100);
    }

    // @sample for a block; out: left, right
    void process(float* const* out, uint32_t frames)
    {
        for (uint32_t s = 0; s < frames; ++s)
        {
            while (fEvI < fNumEv && double(fEv[fEvI].offset) <= fSi)
            {
                const MidiEv& e = fEv[fEvI];
                const int st = e.st & 0xF0;
                if (st == 0x90 && e.d2 > 0)
                    noteOn(double(e.d1), double(e.d2));
                else if (st == 0x80 || st == 0x90)
                    noteOff(double(e.d1));
                else if (st == 0xB0)
                {
                    if (e.d1 == 64)
                    {
                        if (fUseSus)
                        {
                            if (e.d2 >= 64)
                                fSus = true;
                            else if (fSus)
                                pedalUp();
                        }
                    }
                    else if (e.d1 == 11)
                    {
                        fCc11 = double(e.d2);
                        exSet();
                    }
                    else if (e.d1 == 1)
                    {
                        fCc1 = double(e.d2);
                        exSet();
                    }
                    else if (e.d1 == 121)
                    {
                        fCc1 = fCc11 = 127;
                        exSet();
                    }
                    else if (e.d1 == 120)
                        killAll();
                    else if (e.d1 == 123)
                        releaseAll();
                }
                ++fEvI;
            }
            fSi += 1;

            double o0 = 0, o1 = 0;
            for (Voice& v : fV)
            {
                if (!v.on)
                    continue;
                double p = v.pos;
                const double zs = v.zs, ze = v.ze;
                double e = v.env;
                e *= v.att;
                double xl = herm(p, 0, zs, ze);
                double xr = herm(p, 1, zs, ze);
                xl *= e;
                xr *= e;
                xl *= v.gl;
                xr *= v.gr;
                v.ll = xl;
                v.lr = xr;
                o0 += xl;
                o1 += xr;
                const double a = v.att;
                if (a < 1)
                    v.att = std::min(1.0, a + fAttInc);
                if (v.st == 3)
                    v.env *= fRelC;
                p += v.rate;
                // the loop, for as long as the note sounds
                if (v.le > 0 && p >= v.le)
                    p -= v.le - v.ls;
                v.pos = p;
                if (p >= ze - 1 || v.env < 0.0001)
                    v.on = false;
            }
            // the steal tail
            o0 += fTl;
            o1 += fTr;
            fTl *= fKt;
            fTr *= fKt;
            // width: the side times Width
            double m = o0 + o1;
            m *= 0.5;
            double sd = o0 - o1;
            sd *= 0.5 * fWid;
            // the expression gain glides to its target
            fExG += (fExT - fExG) * fExK;
            const double ex = fVol * fExG;
            out[0][s] = float((m + sd) * ex);
            out[1][s] = float((m - sd) * ex);
        }
    }

    bool setOk() const { return fSet.ok; }
    int zones() const { return fSet.zones; }
    double setRate() const { return fSet.rate; }
    double frames() const { return fSet.frames; }
    bool sustain() const { return fSus; }
    // the root key of zone i (the keys the interface marks as sampled)
    double root(int i) const { return fSet.zt[i * kZoneValues + 2]; }
    const Voice& voice(int i) const { return fV[i]; }

private:
    // smp(): sample value at frame i of channel c, held inside the zone zs..ze
    double smp(double i, int c, double zs, double ze) const
    {
        i = std::max(zs, std::min(ze - 1, i));
        const double idx = i * fSet.channels + std::min(c, fSet.channels - 1);
        const size_t k = size_t(idx + 0.00001); // EEL2 memory index (a whole number here)
        return idx >= 0 && k < fSet.data.size() ? double(fSet.data[k]) : 0.0;
    }

    // herm(): 4-point Hermite at frame q of channel c
    double herm(double q, int c, double zs, double ze) const
    {
        const double i = std::floor(q);
        const double f = q - i;
        const double xm = smp(i - 1, c, zs, ze), x0 = smp(i, c, zs, ze), x1 = smp(i + 1, c, zs, ze), x2 = smp(i + 2, c, zs, ze);
        const double c1 = 0.5 * (x1 - xm);
        const double c2 = xm - 2.5 * x0 + (2 * x1 - 0.5 * x2);
        const double c3 = 0.5 * (x2 - xm) + 1.5 * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }

    // ex_set(): the expression gain's target from CC 11 and the mod wheel
    void exSet()
    {
        fExT = 1;
        if (fUseX11)
            fExT = std::pow(fCc11 / 127, 2.0);
        if (fUseDyn)
            fExT *= std::pow(10.0, -1.5 * (1 - fCc1 / 127));
    }

    void vKill(Voice& v)
    {
        if (v.on)
        {
            fTl += v.ll;
            fTr += v.lr;
        }
        v.on = false;
    }

    void killAll()
    {
        for (Voice& v : fV)
            vKill(v);
    }

    // every note let go (all notes off), the pedal too
    void releaseAll()
    {
        for (Voice& v : fV)
            if (v.on)
                v.st = 3;
        fSus = false;
    }

    void noteOff(double n)
    {
        for (Voice& v : fV)
            if (v.on && v.key == n && v.st == 1)
                v.st = fSus ? 2 : 3;
    }

    void pedalUp()
    {
        fSus = false;
        for (Voice& v : fV)
            if (v.on && v.st == 2)
                v.st = 3;
    }

    static bool match(const double* zb, double t, double vel)
    {
        return t >= zb[0] && t <= zb[1] && vel >= zb[3] && vel <= zb[4];
    }

    void noteOn(double n, double v)
    {
        // the key played, moved by Transpose, picks the zone; its layer is the velocity's, or
        // with Mod Wheel on Dynamics the mod wheel's
        const double t = std::max(0.0, std::min(127.0, n + fTransp));
        const double vl = fUseDyn ? std::max(1.0, fCc1) : v;
        int cnt = 0, first = -1;
        for (int i = 0; i < fSet.zones; ++i)
            if (match(fSet.zt + i * kZoneValues, t, vl))
            {
                if (first < 0)
                    first = i;
                ++cnt;
            }
        if (cnt <= 0)
            return;
        const int pick = int(int64_t(fRrc[first]) % int64_t(cnt));
        fRrc[first] += 1;
        int c = 0, z = -1;
        for (int i = first; z < 0 && i < fSet.zones; ++i)
            if (match(fSet.zt + i * kZoneValues, t, vl))
            {
                if (c == pick)
                    z = i;
                ++c;
            }
        const double* zb = fSet.zt + z * kZoneValues;
        // the key struck again: its sounding note is let go
        for (Voice& o : fV)
            if (o.on && o.key == n)
                o.st = 3;
        // a free voice, else the oldest
        int b = -1;
        for (int i = 0; i < kVoices && b < 0; ++i)
            if (!fV[i].on)
                b = i;
        if (b < 0)
        {
            double ba = -1;
            for (int i = 0; i < kVoices; ++i)
                if (ba < 0 || fV[i].age < ba)
                {
                    ba = fV[i].age;
                    b = i;
                }
        }
        Voice& vb = fV[b];
        vKill(vb);
        fAge += 1;
        double g = v / 127;
        g *= fVsens;
        g += 1 - fVsens;
        vb.on = true;
        vb.key = n;
        vb.zs = zb[6];
        vb.ze = zb[6] + zb[7];
        vb.pos = zb[6];
        vb.rate = std::pow(2.0, (t - zb[2]) / 12 + fFine / 1200) * fBaseR;
        vb.gl = g;
        vb.gr = g;
        vb.env = 1;
        vb.age = fAge;
        vb.st = 1;
        if (zb[9] > 0)
        {
            vb.ls = zb[6] + zb[8];
            vb.le = zb[6] + zb[8] + zb[9];
        }
        else
            vb.ls = vb.le = 0;
        vb.ll = vb.lr = 0;
        vb.att = fAttInc >= 1 ? 1 : 0;
    }

    double fSr = 44100;
    Kit fSet;
    Voice fV[kVoices];
    double fRrc[kZoneMax] = {};
    double fAge = 0, fTl = 0, fTr = 0;
    double fVol = 1, fVsens = 0.7, fTransp = 0, fFine = 0, fBaseR = 1, fAttInc = 1, fRelC = 1, fWid = 1, fKt = 0;
    bool fUseSus = true, fSus = false;
    double fCc1 = 127, fCc11 = 127, fExT = 1, fExG = 1, fExK = 1; // cc1, cc11, ex_t, ex_g, ex_k
    bool fUseX11 = true, fUseDyn = false;
    const MidiEv* fEv = nullptr;
    uint32_t fNumEv = 0, fEvI = 0;
    double fSi = 0;
};

} // namespace nullsk
