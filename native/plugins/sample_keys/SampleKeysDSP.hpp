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
 * A set of format 2 (an SFZ instrument converted by tools/sfz2null.js) plays every zone that
 * matches a key, each with its volume, pan, tune, key and velocity tracking, envelope (delay,
 * attack, hold, decay, sustain, release), loop mode, release trigger, random and sequential
 * round robin and group/off_by: the JSFX's note_on2, z_pick, z_start, release_hit and its
 * format 2 branch of @sample.
 *
 * An instrument is a nulldk::Kit (the same set format as the Drum Kit's; SampleKeysFiles.hpp
 * reads it off the audio thread). Call setSampleRate (the JSFX @init), setSet (a new
 * instrument, or none), setParams (@slider without the instrument loading), then per block
 * beginBlock (@block) with the block's MIDI and process.
 */

#pragma once

#include "../drum_kit/DrumKitDSP.hpp"
#include "NullTuning.hpp"

namespace nullsk {

using nulldk::Kit;
using nulldk::MidiEv;
using nulldk::kMaxEvents;
using nulldk::kZoneMax;
using nulldk::kZoneValues;
using nulldk::kZoneValues2;
using nulldk::kMaxValues;
using nulldk::eelEq;

static constexpr int kVoices = 64; // NV
static constexpr int kPickMax = 64; // the zones one key plays (ZL)

// zone values of format 2 (after the 11 of format 1)
enum {
    Z_VOL = 11, Z_PAN, Z_TUNE, Z_KT, Z_VT, Z_DLY, Z_ATT, Z_HOLD, Z_DEC, Z_SUS, Z_REL, Z_LM, Z_TRIG,
    Z_LOR, Z_HIR, Z_GRP, Z_OFF, Z_SEQ
};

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
        // format 2: stage (0 delay, 1 attack, 2 hold, 3 decay and sustain, 4 release), samples
        // left in the stage, attack step, hold samples, decay coefficient, sustain level,
        // release coefficient, loop mode, off_by, the pan matrix
        double stg = 0, cnt = 0, ai = 0, hn = 0, dc = 0, sl = 0, rc = 0, lm = 0, ob = 0;
        double pll = 1, plr = 0, prl = 0, prr = 1;
        // MPE (4.5): channel, smoothed pressure
        int ch = 0;
        double pr = 0;
    };

    // the JSFX's @init (and its null_tr() at a transport start, Bible II.1): every voice stops,
    // the pedal lifts, the round robin starts again
    void setSampleRate(double sr)
    {
        tun.loadUser(); // Tuning User 1-8: the Scala files, read here off the audio thread
        fSr = sr;
        for (Voice& v : fV)
            v = Voice();
        fAge = 0;
        fTl = fTr = 0;
        fSus = false;
        std::fill(fRrc, fRrc + kZoneMax, 0.0);
        std::fill(fZs, fZs + kZoneMax, 0.0); // with fStamp 0, as the JSFX's null_tr()
        fCc1 = fCc11 = 127;
        fExG = 1;
        fSeed = 1;
        fStamp = 0;
        fAttS = 0;
        fRelK = 1;
        fVelK = 1;
        std::fill(fNvel, fNvel + 128, 0.0);
        std::fill(CHB, CHB + 16, 0.0);
        std::fill(CHP, CHP + 16, 0.0);
        std::fill(RPM, RPM + 16, 127.0);
        std::fill(RPL, RPL + 16, 127.0);
        kCh = 0; mpeWas = false; rpR = -1; mstR = 2;
        chfSet();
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
        std::swap(fSet.format, k.format);
        std::swap(fSet.zx, k.zx);
        std::swap(fSet.zg, k.zg);
        std::swap(fSet.audio, k.audio);
        if (!fSet.ok)
            fSet.zones = 0;
        if (fSet.format == 2 && (fSet.zx.size() < size_t(fSet.zones) * kZoneValues2 || fSet.zg.size() < size_t(fSet.zones)))
            fSet.zones = 0;
        std::fill(fRrc, fRrc + kZoneMax, 0.0);
        std::fill(fZs, fZs + kZoneMax, 0.0);
        fStamp = 0;
    }

    // the instrument is being read: the JSFX reads it in @slider, so it is silent here until then
    void clearSet()
    {
        killAll();
        fSet.ok = false;
        fSet.zones = 0;
        fSet.format = 1;
    }

    // slider1..slider11 (the JSFX @slider after the instrument; Source and Set File choose the set)
    void setParams(const double* s)
    {
        tun.set(s[12], s[13]); // Tuning, Tuning Root (slider14, slider15)
        mpe = s[14] >= 0.5;
        mpeSm = 1 - std::exp(-1000 / (5 * fSr));
        // MPE (slider16, slider17) turned on or off starts from neutral channels and the default bend ranges
        if (mpe != mpeWas)
        {
            std::fill(CHB, CHB + 16, 0.0);
            std::fill(CHP, CHP + 16, 0.0);
            std::fill(RPM, RPM + 16, 127.0);
            std::fill(RPL, RPL + 16, 127.0);
            rpR = -1;
            mstR = 2;
        }
        mpeWas = mpe;
        mpeR = rpR >= 0 ? rpR : s[15];
        chfSet();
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
        // format 2: Attack adds to a zone's attack, Release scales its release, Velocity its tracking
        fAttS = s[5] * 0.001;
        fRelK = std::max(10.0, s[6]) / 300;
        fVelK = s[2] / 70;
    }

    // @block: this block's MIDI (in time order), and a key let go and a key played from the
    // interface (note + 1, or 0)
    void beginBlock(const MidiEv* ev, uint32_t n, int previewOff, int preview)
    {
        fEv = ev;
        fNumEv = std::min<uint32_t>(n, uint32_t(kMaxEvents));
        fEvI = 0;
        fSi = 0;
        kCh = 0;
        if (previewOff > 0)
            noteOff(double(previewOff - 1));
        if (preview > 0)
            keyOn(double(preview - 1), 100);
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
                const int ch = e.st & 0x0F;
                kCh = mpe ? ch : 0;
                if (mpe && (st == 0xE0 || (st == 0xD0 && ch > 0)))
                {
                    // MPE: the master channel's bend moves every voice, a member channel's bend
                    // and pressure its own voices
                    if (st == 0xE0)
                    {
                        CHB[ch] = (double(e.d2) * 128 + double(e.d1) - 8192) / 8192;
                        chfSet();
                    }
                    else
                        CHP[ch] = double(e.d1) / 127;
                }
                else if (st == 0x90 && e.d2 > 0)
                    keyOn(double(e.d1), double(e.d2));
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
                    else if (mpe)
                    {
                        rpn(ch, double(e.d1), double(e.d2));
                        chfSet();
                    }
                }
                ++fEvI;
            }
            fSi += 1;

            double o0 = 0, o1 = 0;
            for (Voice& v : fV)
            {
                if (!v.on)
                    continue;
                if (fSet.format == 2)
                {
                    voice2(v, o0, o1);
                    continue;
                }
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
                if (mpe)
                {
                    v.pr += (CHP[v.ch] - v.pr) * mpeSm;
                    xl *= 1 + v.pr;
                    xr *= 1 + v.pr;
                }
                v.ll = xl;
                v.lr = xr;
                o0 += xl;
                o1 += xr;
                const double a = v.att;
                if (a < 1)
                    v.att = std::min(1.0, a + fAttInc);
                if (v.st == 3)
                    v.env *= fRelC;
                p += mpe ? v.rate * CHF[v.ch] : v.rate;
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
    int format() const { return fSet.format; }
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
        bool hit = false;
        for (Voice& v : fV)
            if (v.on && v.key == n && v.st == 1 && (!mpe || v.ch == kCh))
            {
                v.st = fSus ? 2 : 3;
                hit = true;
            }
        // format 2: the key's release zones, unless the pedal holds it
        if (fSet.format == 2 && hit && !fSus)
            releaseHit(n);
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
            if (o.on && o.key == n && (!mpe || o.ch == kCh))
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
        vb.rate = std::pow(2.0, (t + tun.semis(t) - zb[2]) / 12 + fFine / 1200) * fBaseR;
        vb.ch = kCh;
        vb.pr = CHP[kCh];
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

    // a key played: format 2 plays every zone that matches, format 1 one zone
    void keyOn(double n, double v)
    {
        if (fSet.format == 2)
            noteOn2(n, v);
        else
            noteOn(n, v);
    }

    // v_take(): a free voice, else the oldest; what it played fades out
    Voice& vTake()
    {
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
        return vb;
    }

    // sk_rand(): the next random number in 0..1 (a Park-Miller step)
    double skRand()
    {
        fSeed *= 16807;
        fSeed -= std::floor(fSeed / 2147483647) * 2147483647;
        return fSeed / 2147483647;
    }

    const double* zone2(int z) const { return fSet.zx.data() + size_t(z) * kZoneValues2; }

    // z_start(): zone z sounds for key n (t: moved by Transpose), velocity v
    void zStart(int z, double n, double t, double v)
    {
        const double* zb = zone2(z);
        // a zone of a group cuts the voices whose off_by is that group (20 ms)
        if (!eelEq(zb[Z_GRP], 0))
            for (Voice& o : fV)
                if (o.on && eelEq(o.ob, zb[Z_GRP]))
                {
                    o.stg = 4;
                    o.st = 3;
                    o.lm = 0;
                    o.rc = std::exp(-1 / (0.005 * fSr));
                }
        Voice& vb = vTake();
        // velocity tracking: (v / 127)^2 at 100 %, scaled by Velocity (70 % = the set's own)
        double vt = zb[Z_VT] * fVelK;
        vt = std::max(-100.0, std::min(100.0, vt)) / 100;
        double x = v / 127;
        x *= x;
        double g = vt >= 0 ? 1 - vt + vt * x : 1 + vt * x;
        g *= std::pow(10.0, zb[Z_VOL] / 20);
        vb.on = true;
        vb.key = n;
        vb.zs = zb[6];
        vb.ze = zb[6] + zb[7];
        vb.pos = zb[6];
        vb.rate = std::pow(2.0, ((t + tun.semis(t) - zb[2]) * zb[Z_KT] + zb[Z_TUNE] + fFine) / 1200) * fBaseR;
        vb.ch = kCh;
        vb.pr = CHP[kCh];
        vb.gl = g;
        vb.gr = g;
        vb.env = 0;
        vb.age = fAge;
        vb.st = 1;
        if (zb[9] > 0 && zb[Z_LM] >= 2)
        {
            vb.ls = zb[6] + zb[8];
            vb.le = zb[6] + zb[8] + zb[9];
        }
        else
            vb.ls = vb.le = 0;
        vb.ll = vb.lr = 0;
        vb.att = 1;
        // the envelope: delay, attack (plus Attack), hold, decay to sustain, release (times Release)
        vb.cnt = std::floor(zb[Z_DLY] * fSr + 0.5);
        vb.stg = vb.cnt > 0 ? 0 : 1;
        const double a = zb[Z_ATT] + fAttS;
        vb.ai = 1 / (std::max(0.001, a) * fSr);
        vb.hn = std::floor(zb[Z_HOLD] * fSr + 0.5);
        double d = zb[Z_DEC];
        vb.dc = d > 0 ? std::exp(-1 / (d * 0.25 * fSr)) : 0;
        vb.sl = std::max(0.0, std::min(100.0, zb[Z_SUS])) / 100;
        d = std::max(0.001, zb[Z_REL]) * fRelK;
        vb.rc = std::exp(-1 / (std::max(0.001, d * 0.25) * fSr));
        vb.lm = zb[Z_LM];
        vb.ob = zb[Z_OFF];
        // pan as Web Audio's stereo panner: -100 all left, 100 all right, 0 as recorded
        const double pn = std::max(-100.0, std::min(100.0, zb[Z_PAN])) / 100;
        const double kPi = 3.141592653589793; // $pi
        if (eelEq(pn, 0))
        {
            vb.pll = 1; vb.plr = 0; vb.prl = 0; vb.prr = 1;
        }
        else if (pn < 0)
        {
            x = (pn + 1) * kPi * 0.5;
            vb.pll = 1; vb.plr = std::cos(x); vb.prl = 0; vb.prr = std::sin(x);
        }
        else
        {
            x = pn * kPi * 0.5;
            vb.pll = std::cos(x); vb.plr = 0; vb.prl = std::sin(x); vb.prr = 1;
        }
    }

    // z_pick(): the zones of trigger tr (0 attack, 1 release) that sound for key n, velocity v,
    // into fZl; returns how many (at most 64)
    int zPick(double n, double v, double tr)
    {
        const double t = std::max(0.0, std::min(127.0, n + fTransp));
        const double vl = fUseDyn ? std::max(1.0, fCc1) : v;
        const double r = skRand();
        fStamp += 1;
        int cnt = 0;
        for (int i = 0; i < fSet.zones; ++i)
        {
            const double* zb = zone2(i);
            bool ok = eelEq(zb[Z_TRIG], tr) && t >= zb[0] && t <= zb[1] && vl >= zb[3] && vl <= zb[4];
            ok = ok && r >= zb[Z_LOR] && (r < zb[Z_HIR] || zb[Z_HIR] >= 1);
            const double s = zb[Z_SEQ];
            if (ok && s > 1)
            {
                const int g = fSet.zg[size_t(i)];
                // EEL2's %: whole numbers
                const double m = double(int64_t(fRrc[g]) % std::max<int64_t>(1, int64_t(s)));
                ok = eelEq(m + 1, zb[5]);
                fZs[g] = fStamp;
            }
            if (ok && cnt < kPickMax)
                fZl[cnt++] = i;
        }
        // every sequence counted by this note moves on
        for (int i = 0; i < fSet.zones; ++i)
            if (eelEq(fZs[i], fStamp))
                fRrc[i] += 1;
        return cnt;
    }

    // note_on2(): a key plays every zone that matches it
    void noteOn2(double n, double v)
    {
        const double t = std::max(0.0, std::min(127.0, n + fTransp));
        fNvel[int(n) & 127] = v;
        const int cnt = zPick(n, v, 0);
        if (cnt <= 0)
            return;
        // the key struck again: its sounding note is let go
        for (Voice& o : fV)
            if (o.on && o.key == n && (!mpe || o.ch == kCh))
                o.st = 3;
        for (int i = 0; i < cnt; ++i)
            zStart(fZl[i], n, t, v);
    }

    // release_hit(): a key let go plays its release zones; they answer no note-off (key -1)
    void releaseHit(double n)
    {
        const double t = std::max(0.0, std::min(127.0, n + fTransp));
        const double v = fNvel[int(n) & 127];
        const int cnt = zPick(n, v, 1);
        const double a0 = fAge;
        for (int i = 0; i < cnt; ++i)
            zStart(fZl[i], n, t, v);
        for (Voice& o : fV)
            if (o.on && o.age > a0)
                o.key = -1;
    }

    // @sample's format 2 branch for one voice: the pan matrix, the zone's envelope, its loop mode
    void voice2(Voice& v, double& o0, double& o1)
    {
        double p = v.pos;
        const double zs = v.zs, ze = v.ze;
        double e = v.env;
        const double xl = herm(p, 0, zs, ze);
        const double xr = herm(p, 1, zs, ze);
        double yl = v.pll * xl + v.plr * xr;
        double yr = v.prl * xl + v.prr * xr;
        yl *= e;
        yr *= e;
        yl *= v.gl;
        yr *= v.gr;
        if (mpe)
        {
            v.pr += (CHP[v.ch] - v.pr) * mpeSm;
            yl *= 1 + v.pr;
            yr *= 1 + v.pr;
        }
        v.ll = yl;
        v.lr = yr;
        o0 += yl;
        o1 += yr;
        // let go: the release, except in a one-shot zone
        if (eelEq(v.st, 3) && v.stg < 4 && !eelEq(v.lm, 1))
            v.stg = 4;
        double sg = v.stg;
        if (eelEq(sg, 0))
        {
            v.cnt -= 1;
            if (v.cnt <= 0)
                v.stg = 1;
        }
        else if (eelEq(sg, 1))
        {
            e += v.ai;
            if (e >= 1)
            {
                e = 1;
                v.stg = 2;
                v.cnt = v.hn;
            }
        }
        else if (eelEq(sg, 2))
        {
            v.cnt -= 1;
            if (v.cnt <= 0)
                v.stg = 3;
        }
        else if (eelEq(sg, 3))
            e = v.sl + (e - v.sl) * v.dc;
        else
            e *= v.rc;
        v.env = e;
        // the note starts after its delay
        if (sg > 0)
            p += mpe ? v.rate * CHF[v.ch] : v.rate;
        // continuous loops repeat while the voice sounds, sustain loops until the release
        if (v.le > 0 && p >= v.le && (eelEq(v.lm, 2) || v.stg < 4))
            p -= v.le - v.ls;
        v.pos = p;
        sg = v.stg;
        if (p >= ze - 1 || (e < 0.0001 && (eelEq(sg, 4) || (eelEq(sg, 3) && v.sl < 0.0001))))
            v.on = false;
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

    // MPE: each channel's pitch factor, from the master bend and its own
    void chfSet()
    {
        for (int c = 0; c < 16; ++c)
            CHF[c] = std::pow(2.0, (mstR * CHB[0] + (c > 0 ? mpeR * CHB[c] : 0)) / 12);
    }

    double fSr = 44100;
    nulltuning::Tuning tun; // Tuning, Tuning Root (4.5)
    // MPE (4.5): the channel of the key being played, the channels' bend, pressure and pitch
    // factor, the RPN chosen on each channel, the member and master bend ranges
    int kCh = 0;
    double CHB[16] = {}, CHP[16] = {}, CHF[16] = {}, RPM[16] = {}, RPL[16] = {};
    bool mpe = false, mpeWas = false;
    double mpeR = 48, mpeSm = 0, rpR = -1, mstR = 2;
    Kit fSet;
    Voice fV[kVoices];
    double fRrc[kZoneMax] = {};
    double fAge = 0, fTl = 0, fTr = 0;
    double fVol = 1, fVsens = 0.7, fTransp = 0, fFine = 0, fBaseR = 1, fAttInc = 1, fRelC = 1, fWid = 1, fKt = 0;
    bool fUseSus = true, fSus = false;
    double fCc1 = 127, fCc11 = 127, fExT = 1, fExG = 1, fExK = 1; // cc1, cc11, ex_t, ex_g, ex_k
    bool fUseX11 = true, fUseDyn = false;
    // format 2: seed, stamp, att_s, rel_k, vel_k; ZS, ZL, NVEL
    double fSeed = 1, fStamp = 0, fAttS = 0, fRelK = 1, fVelK = 1;
    double fZs[kZoneMax] = {};
    int fZl[kPickMax] = {};
    double fNvel[128] = {};
    const MidiEv* fEv = nullptr;
    uint32_t fNumEv = 0, fEvI = 0;
    double fSi = 0;
};

} // namespace nullsk
