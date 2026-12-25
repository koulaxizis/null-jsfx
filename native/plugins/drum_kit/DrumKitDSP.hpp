/*
 * NULL JSFX - Drum Kit, framework-independent DSP core
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * A port of DATA/Effects/null_jsfx/drum_kit.jsfx, computed in double like EEL2 and in the same
 * order: 32 voices that read a kit's hits with 4-point Hermite interpolation, velocity layers,
 * round robin, choke groups, per-pad level, pan and tune, Humanize (Park-Miller), group outputs.
 * Comments name the JSFX variables. A Kit File (4.8, DrumKitFiles.hpp readKitFile) is a Kit
 * like the others, whose zones each have their own rate (zr, the JSFX's ZRT).
 *
 * A kit is a Kit (DrumKitFiles.hpp reads it off the audio thread). Call setSampleRate (the
 * JSFX @init), setKit (a new kit, or none), setParams (@slider without the kit loading), then
 * per block beginBlock (@block) with the block's MIDI and process.
 */

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace nulldk {

static constexpr double kPi = 3.141592653589793; // EEL2 $pi
static constexpr int kVoices = 32;                // NV
static constexpr int kMaxEvents = 256;            // the JSFX's MIDI queue
static constexpr int kZoneMax = 1024;             // ZMAX
static constexpr int kZoneValues = 11;            // values per zone in the map
static constexpr int kZoneValues2 = 29;           // ZW: values per zone in a map of format 2 (Sample Keys)
static constexpr size_t kMaxValues = 33554432 - 65536 - 16; // SMAX

// EEL2's == (fuzzy, 1e-5)
inline bool eelEq(double a, double b) { return std::fabs(a - b) < 0.00001; }

struct MidiEv {
    uint32_t offset;
    uint8_t st, d1, d2;
};

// a kit: its hits (interleaved, the file_mem values) and its map
struct Kit {
    std::vector<float> data;
    int channels = 2;     // nch
    double rate = 44100;  // fsr
    double frames = 0;    // nfr
    int zones = 0;        // nz
    double zt[kZoneMax * kZoneValues] = {}; // ZT
    bool ok = false;      // kit_ok
    // Sample Keys' sets of format 2 (SampleKeysFiles.hpp; the Drum Kit reads format 1 only):
    // the format, every zone's 29 values, each zone's round robin group, the audio file the map
    // names (a path inside null_jsfx_keys)
    int format = 1;              // fmt
    std::vector<double> zx;      // ZT of format 2
    std::vector<int> zg;         // ZG
    std::string audio;           // #sk_path without "null_jsfx_keys/"
    // a Kit File's (4.8): each zone's rate over the kit's (ZRT; empty: 1), the lines whose
    // file did not play (kf_miss) and the seconds of its hits (kf_secs)
    std::vector<double> zr;
    int miss = 0;
    double secs = 0;
};

class DrumKit {
public:
    struct Voice {
        bool on = false;     // V_ON
        double key = 0;      // V_KEY
        double zs = 0, ze = 0;
        double pos = 0, rate = 0;
        double gl = 0, gr = 0;
        double env = 0, age = 0;
        int grp = 0;         // V_GRP
        double chk = 0;      // V_CHK
        double ll = 0, lr = 0;
        double zr = 1;       // V_ZR
    };

    // the JSFX's @init: every voice stops, the round robin starts again (its load_kit runs
    // in the first @slider after it)
    void setSampleRate(double sr)
    {
        fSr = sr;
        for (Voice& v : fV)
            v = Voice();
        fAge = 0;
        fTl = fTr = 0;
        fRs = 1;
        fLastSeed = -1;
        std::fill(fRrc, fRrc + kZoneMax, 0.0);
    }

    // a new kit (or none: k.ok false): the voices stop (with their tail), the round robin
    // starts again. The kit is swapped in; the old one comes back in k, to be freed off the
    // audio thread.
    void setKit(Kit& k)
    {
        killAll();
        std::swap(fKit.data, k.data);
        std::swap(fKit.channels, k.channels);
        std::swap(fKit.rate, k.rate);
        std::swap(fKit.frames, k.frames);
        std::swap(fKit.zones, k.zones);
        std::swap(fKit.ok, k.ok);
        for (int i = 0; i < kZoneMax * kZoneValues; ++i)
            std::swap(fKit.zt[i], k.zt[i]);
        std::swap(fKit.zr, k.zr);
        std::swap(fKit.miss, k.miss);
        std::swap(fKit.secs, k.secs);
        if (!fKit.ok)
            fKit.zones = 0;
        std::fill(fRrc, fRrc + kZoneMax, 0.0);
    }

    // the kit is being read: the JSFX reads it in @slider, so it is silent here until then
    void clearKit()
    {
        killAll();
        fKit.ok = false;
        fKit.zones = 0;
    }

    // slider1..slider56 (the JSFX @slider after the kit)
    void setParams(const double* s)
    {
        if (s[6] != fLastSeed)
        {
            fRs = std::max(1.0, std::floor(s[6]));
            fLastSeed = s[6];
        }
        fVol = std::pow(10.0, s[1] / 20);
        fVsens = s[2] / 100;
        fBaseR = fKit.rate / fSr;
        double x = s[4];
        if (x < 100)
        {
            x /= 10;
            x = std::pow(2.0, x);
            x *= 0.02 * fSr;
            fDecC = std::exp(-1 / x);
        }
        else
            fDecC = 1;
        fHum = s[5] / 100;
        fOuts = s[7] >= 0.5;
        fKt = std::exp(-1 / (0.002 * fSr));
        // pads()
        for (int i = 0; i < 16; ++i)
        {
            double* p = fPad[i];
            double lev = s[8 + i * 3];
            double pan = s[9 + i * 3];
            double st = s[10 + i * 3];
            lev = std::pow(10.0, lev / 20);
            pan = pan / 100;
            pan += 1;
            pan *= kPi / 4;
            p[0] = lev * std::sqrt(2.0) * std::cos(pan);
            p[1] = lev * std::sqrt(2.0) * std::sin(pan);
            st += s[3];
            const double r = std::pow(2.0, st / 12);
            p[2] = r * fBaseR;
        }
        // the voices that sound take the new tune
        for (Voice& v : fV)
            if (v.on)
                v.rate = fPad[padOf(v.key)][2] * v.zr;
    }

    // @block: this block's MIDI (in time order), and a pad heard from the interface (its key,
    // or 0)
    void beginBlock(const MidiEv* ev, uint32_t n, int preview)
    {
        fEv = ev;
        fNumEv = std::min<uint32_t>(n, kMaxEvents);
        fEvI = 0;
        fSi = 0;
        if (preview > 0)
            noteOn(double(preview), 100);
    }

    // @sample for a block; out: 8 channels (main, snare, hats, perc pairs)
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
                else if (st == 0xB0 && e.d1 == 120)
                    killAll();
                ++fEvI;
            }
            fSi += 1;

            double o[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
            for (Voice& v : fV)
            {
                if (!v.on)
                    continue;
                double p = v.pos;
                const double zs = v.zs, ze = v.ze;
                double e = v.env;
                double xl = herm(p, 0, zs, ze);
                double xr = herm(p, 1, zs, ze);
                xl *= e;
                xr *= e;
                xl *= v.gl;
                xr *= v.gr;
                v.ll = xl;
                v.lr = xr;
                const int g = fOuts ? v.grp : 0;
                o[g * 2] += xl;
                o[g * 2 + 1] += xr;
                e *= fDecC;
                v.env = e;
                p += v.rate;
                v.pos = p;
                if (p >= ze - 1 || e < 0.0001)
                    v.on = false;
            }
            // the steal tail plays on the main pins
            o[0] += fTl;
            o[1] += fTr;
            fTl *= fKt;
            fTr *= fKt;
            for (int c = 0; c < 8; ++c)
                out[c][s] = float(o[c] * fVol);
        }
    }

    bool kitOk() const { return fKit.ok; }
    int zones() const { return fKit.zones; }
    double kitRate() const { return fKit.rate; }
    double frames() const { return fKit.frames; }
    int missing() const { return fKit.miss; }
    double seconds() const { return fKit.secs; }
    const Voice& voice(int i) const { return fV[i]; }

    // keys outside 36..51 play with the settings of the nearest pad
    static int padOf(double key)
    {
        return int(std::max(36.0, std::min(51.0, key)) - 36);
    }

private:
    // smp(): sample value at frame i of channel c, held inside the zone zs..ze
    double smp(double i, int c, double zs, double ze) const
    {
        i = std::max(zs, std::min(ze - 1, i));
        const double idx = i * fKit.channels + std::min(c, fKit.channels - 1);
        const size_t k = size_t(idx + 0.00001); // EEL2 memory index (a whole number here)
        return idx >= 0 && k < fKit.data.size() ? double(fKit.data[k]) : 0.0;
    }

    // herm(): 4-point Hermite at frame q of channel c
    double herm(double q, int c, double zs, double ze) const
    {
        const double i = std::floor(q);
        const double f = q - i;
        const double xm = smp(i - 1, c, zs, ze), x0 = smp(i, c, zs, ze), x1 = smp(i + 1, c, zs, ze), x2 = smp(i + 2, c, zs, ze);
        const double c1 = 0.5 * (x1 - xm);
        const double c2 = xm - 2.5 * x0 + 2 * x1 - 0.5 * x2;
        const double c3 = 0.5 * (x2 - xm) + 1.5 * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }

    // pm(): one Park-Miller step
    double pm()
    {
        fRs *= 16807;
        fRs -= std::floor(fRs / 2147483647) * 2147483647;
        return fRs / 2147483647;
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

    static bool match(const double* zb, double n, double vel)
    {
        return n >= zb[0] && n <= zb[1] && vel >= zb[3] && vel <= zb[4];
    }

    void noteOn(double n, double v)
    {
        double vel = v;
        if (fHum > 0)
        {
            double p = pm();
            p -= 0.5;
            p *= fHum * 64;
            vel = std::floor(vel + p + 0.5);
            vel = std::max(1.0, std::min(127.0, vel));
        }
        // the zones of this key and velocity: the first one keeps the round robin count
        int cnt = 0, first = -1;
        for (int i = 0; i < fKit.zones; ++i)
            if (match(fKit.zt + i * kZoneValues, n, vel))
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
        for (int i = first; z < 0 && i < fKit.zones; ++i)
            if (match(fKit.zt + i * kZoneValues, n, vel))
            {
                if (c == pick)
                    z = i;
                ++c;
            }
        const double* zb = fKit.zt + z * kZoneValues;
        // choke: a hit of a group stops the hits of the group's other keys
        if (zb[10] > 0)
            for (Voice& o : fV)
                if (o.on && o.chk == zb[10] && o.key != n)
                    vKill(o);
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
        double g = vel / 127;
        g *= fVsens;
        g += 1 - fVsens;
        const double* p = fPad[padOf(n)];
        vb.on = true;
        vb.key = n;
        vb.zs = zb[6];
        vb.ze = zb[6] + zb[7];
        vb.pos = zb[6];
        const double zr = size_t(z) < fKit.zr.size() ? fKit.zr[size_t(z)] : 1.0; // ZRT[z]
        vb.rate = p[2] * zr;
        vb.zr = zr;
        vb.gl = g * p[0];
        vb.gr = g * p[1];
        vb.env = 1;
        vb.age = fAge;
        vb.grp = n == 35 || n == 36 ? 0 : zb[10] == 1 ? 2 : n >= 37 && n <= 40 ? 1 : 3;
        vb.chk = zb[10];
        vb.ll = vb.lr = 0;
    }

    double fSr = 44100;
    Kit fKit;
    Voice fV[kVoices];
    double fPad[16][3] = {};
    double fRrc[kZoneMax] = {};
    double fAge = 0, fTl = 0, fTr = 0, fRs = 1, fLastSeed = -1;
    double fVol = 1, fVsens = 0.5, fBaseR = 1, fDecC = 1, fHum = 0, fKt = 0;
    bool fOuts = false;
    const MidiEv* fEv = nullptr;
    uint32_t fNumEv = 0, fEvI = 0;
    double fSi = 0;
};

} // namespace nulldk
