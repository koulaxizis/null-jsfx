/*
 * NULL JSFX - Loop Mix, framework-independent DSP core
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * A port of DATA/Effects/null_jsfx/loop_mix.jsfx, computed in double in the EEL2 order (Bible
 * R9, B32: `/` binds tighter than `*`, `-` tighter than `+`): up to four loops (or the four
 * built-in ones) cut into slices, every slice of the output taken from one of them by the
 * Park-Miller choices of pick(), with the fades, the transport and the MIDI variation of the
 * JSFX. Comments name the JSFX variables.
 *
 * The loop files are read off the audio thread (SamplerRead.hpp, as the JSFX's file_riff +
 * file_mem) and swapped in with setLoop() at the start of a block. Call setSampleRate (which
 * makes the built-in loops), setParams and update (@slider), then per block beginBlock (@block)
 * and process.
 */

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace nullloopmix {

static constexpr double kPi = 3.141592653589793; // EEL2 $pi
static constexpr int kNumParams = 13;            // slider5..slider17
static constexpr int kMaxEvents = 256;
static constexpr size_t kMaxValues = 7900000;    // LMAX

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

// what pick() reads: the settings and the loops that play
struct PickIn {
    double sd = 1, vr = 0, va = 0, sh = 0, dn = 1, rv = 0, rp = 0, pc = 0, ns = 16;
    int nl = 0;
    int li[4] = { 0, 1, 2, 3 };
};

// pick(s, blk): the choices for slice s of reroll block blk
struct Pick {
    int src = 0;
    double pos = 0;
    bool on = false, rev = false, rep = false;
    int pit = 0;
};

inline Pick pick(const PickIn& in, double s, double blk)
{
    double ps = in.sd * 7919 + (in.vr + 128) * 1009 + blk * 7777 + s * 131 + 1;
    auto sprand = [&ps]() { return pmStep(ps) / 2147483648.0; };
    sprand();
    const double d1 = sprand(), d2 = sprand(), d3 = sprand(), d4 = sprand(), d5 = sprand();
    const double d6 = sprand(), d7 = sprand(), d8 = sprand(), d9 = sprand();
    Pick p;
    p.src = d1 < in.va ? in.li[int(std::min(double(in.nl - 1), std::floor(d2 * in.nl)))] : in.li[0];
    p.pos = d3 < in.sh ? std::min(in.ns - 1, std::floor(d4 * in.ns)) : s;
    p.on = d5 < in.dn;
    p.rev = d6 < in.rv;
    p.rep = d7 < in.rp;
    p.pit = d8 < in.pc ? (d9 < 0.5 ? 1 : -1) : 0;
    return p;
}

class LoopMix {
public:
    // for the display: the slice playing (s, -1 none), its reroll block, the choices' inputs,
    // whether the built-in loops play (bi), the number of beats into the pattern (bb)
    int step = -1;
    double block = 0;
    PickIn in;
    bool builtin = false;

    // the built-in loops are made here (bi_make), at the rate
    void setSampleRate(double sr)
    {
        fSr = sr;
        fBiN = int(std::max(64.0, std::floor(2 * sr)));
        for (int k = 0; k < 4; ++k)
            fBi[k].assign(size_t(fBiN), 0.0);
        biMake();
        list();
    }

    // a loop file (interleaved values, ch channels; empty: none) and its path: swapped in, the
    // old ones go back, to be freed off the audio thread (lm_load)
    void setLoop(int k, std::vector<float>& data, int ch, std::string& path)
    {
        fFile[k].swap(data);
        fPath[k].swap(path);
        fFileCh[k] = ch;
        size_t n = 0;
        if (ch > 0)
        {
            n = std::min(fFile[k].size(), kMaxValues - kMaxValues % size_t(ch));
            n -= n % size_t(ch);
        }
        fLK[k] = ch > 0 && n >= size_t(64 * ch);
        fLR[k] = fLK[k] ? double(n / size_t(ch)) : 0;
        list();
        update();
    }

    void setParams(const double* s)
    {
        for (int i = 0; i < kNumParams; ++i)
            fS[i] = s[i];
    }

    // null_tr()
    void reset()
    {
        in.vr = 0;
        fCurKey = -1;
        fFb = 0;
        step = -1;
    }

    // update()
    void update()
    {
        fBars = fS[0] == 0 ? 1 : fS[0] == 1 ? 2 : fS[0] == 2 ? 4 : 8;
        fLbt = fBars * 4;
        in.ns = fS[1] == 0 ? 8 : fS[1] == 1 ? 16 : 32;
        in.va = fS[2] / 100;
        in.sh = fS[3] / 100;
        in.dn = fS[4] / 100;
        in.rv = fS[5] / 100;
        in.rp = fS[6] / 100;
        in.pc = fS[7] / 100;
        in.sd = fS[8];
        fRr = fS[9] == 0 ? 0 : fS[9] == 1 ? 1 : fS[9] == 2 ? 2 : 4;
        fGt = fS[10] / 100;
        fInOn = fS[11] < 0.5;
        fVol = std::pow(10.0, fS[12] / 20);
        for (int k = 0; k < 4; ++k)
            fLF[k] = builtin ? fBars * fBiN : fLR[k];
        fCurKey = -1;
    }

    // @block
    void beginBlock(const MidiEv* ev, uint32_t n, bool playing, double tempo, double beat0)
    {
        fMqN = std::min<uint32_t>(n, kMaxEvents);
        std::copy(ev, ev + fMqN, fMq);
        fMqI = 0;
        fPlaying = playing;
        fBInc = (tempo > 0 ? tempo : 120) / (60 * fSr);
        fB0 = beat0;
        fFf = std::min(0.25, std::max(0.000001, 0.0025 * fSr * fBInc * (in.ns / fLbt)));
        fSi = 0;
    }

    void process(const float* inL, const float* inR, float* outL, float* outR, uint32_t frames)
    {
        for (uint32_t i = 0; i < frames; ++i)
        {
            double l = inL[i], r = inR[i];
            sample(l, r);
            outL[i] = float(l);
            outR[i] = float(r);
        }
    }

    double beats() const { return fBb; }
    double loopBeats() const { return fLbt; }
    double reroll() const { return fRr; }
    bool loaded(int k) const { return fLK[k]; }

private:
    // a hit of the built-in loops into bar b (hit)
    void hit(std::vector<double>& b, int st, int kind, double lvl, double f)
    {
        const int nf = fBiN;
        const double n = std::floor((kind == 1 ? 0.35 : kind == 2 ? 0.22 : kind == 3 ? 0.06 : kind == 4 ? 0.04
                                     : kind == 5 ? 0.09 : kind == 8 ? 0.24 : 0.3) * fSr);
        double i = 0, ph = 0, np = 0;
        for (int c = 0; c < int(n); ++c)
        {
            const double t = i / fSr;
            double y;
            if (kind == 1)
            {
                y = std::sin(2 * kPi * ph) * std::exp(-9 * t) * lvl * 0.9;
                ph += (48 + 110 * std::exp(-30 * t)) / fSr;
            }
            else if (kind == 2)
            {
                const double g = gnoise();
                y = (g * 0.55 * std::exp(-20 * t) + std::sin(2 * kPi * 185 * t) * 0.45 * std::exp(-28 * t)) * lvl;
            }
            else if (kind == 3)
            {
                const double x = gnoise();
                const double d = x - np;
                np = x;
                y = d * 0.25 * std::exp(-80 * t) * lvl;
            }
            else if (kind == 4)
            {
                const double a = std::sin(2 * kPi * 1650 * t) * std::exp(-140 * t) * 0.5;
                y = (a + gnoise() * std::exp(-300 * t) * 0.25) * lvl;
            }
            else if (kind == 5)
            {
                const double x = gnoise();
                const double d = x - np;
                np = x;
                y = std::sin(kPi * (t / 0.09));
                y = d * 0.18 * y * y * lvl;
            }
            else if (kind == 6)
                y = std::sin(2 * kPi * f * t) * std::exp(-14 * t) * 0.6 * lvl;
            else if (kind == 8)
            {
                ph = f * t;
                y = (std::sin(2 * kPi * ph) + 0.5 * std::sin(4 * kPi * ph) + 0.33 * std::sin(6 * kPi * ph)) * std::exp(-6 * t) * 0.32 * lvl;
            }
            else
                y = (std::sin(2 * kPi * f * t) + std::sin(2 * kPi * f * 1.189207 * t) + std::sin(2 * kPi * f * 1.498307 * t)) * std::exp(-8 * t) * 0.14 * lvl;
            b[size_t(int64_t(st + i) % nf)] += y * 0.7;
            i += 1;
        }
    }

    double gnoise()
    {
        pmStep(fGnS);
        return fGnS / 1073741824 - 1;
    }

    // bi_make()
    void biMake()
    {
        const double nf = fBiN;
        fGnS = 55555;
        for (int k = 0; k < 4; ++k)
            std::fill(fBi[k].begin(), fBi[k].end(), 0.0);
        auto at = [nf](double s) { return int(std::floor(s * (nf / 16))); };
        std::vector<double>& a = fBi[0];
        hit(a, 0, 1, 1, 0); hit(a, at(8), 1, 1, 0); hit(a, at(10), 1, 0.6, 0);
        hit(a, at(4), 2, 0.9, 0); hit(a, at(12), 2, 0.9, 0);
        for (double s = 0; s < 16; s += 2)
            hit(a, at(s), 3, std::fmod(s, 4) == 0 ? 0.7 : 0.45, 0);
        std::vector<double>& b = fBi[1];
        hit(b, 0, 1, 1, 0); hit(b, at(6), 1, 0.8, 0); hit(b, at(10), 1, 0.7, 0);
        hit(b, at(4), 2, 1, 0); hit(b, at(12), 2, 1, 0); hit(b, at(15), 2, 0.35, 0);
        for (double s = 0; s < 16; s += 1)
            hit(b, at(s), 3, std::fmod(s, 2) == 0 ? 0.55 : 0.35, 0);
        std::vector<double>& c = fBi[2];
        hit(c, at(3), 4, 0.8, 0); hit(c, at(7), 4, 0.8, 0);
        hit(c, at(11), 4, 0.8, 0); hit(c, at(14), 4, 0.6, 0);
        for (double s = 0; s < 16; s += 1)
            hit(c, at(s), 5, std::fmod(s, 2) == 0 ? 0.6 : 0.35, 0);
        hit(c, 0, 6, 1, 210); hit(c, at(6), 6, 0.8, 210); hit(c, at(10), 6, 0.8, 210);
        hit(c, at(2), 6, 0.7, 320); hit(c, at(8), 6, 0.8, 320); hit(c, at(13), 6, 0.6, 320);
        std::vector<double>& d = fBi[3];
        hit(d, 0, 8, 1, 55); hit(d, at(3), 8, 0.7, 55); hit(d, at(6), 8, 0.8, 55);
        hit(d, at(8), 8, 1, 65.41); hit(d, at(11), 8, 0.7, 65.41); hit(d, at(14), 8, 0.8, 49);
        hit(d, at(4), 9, 1, 220); hit(d, at(12), 9, 1, 220);
    }

    // lm_list()
    void list()
    {
        in.nl = 0;
        for (int k = 0; k < 4; ++k)
        {
            // each file once: a lane on the same file as one before it adds nothing
            bool u = fLK[k];
            for (int j = 0; j < k; ++j)
                if (u && fLK[j] && fPath[j] == fPath[k])
                    u = false;
            if (u)
                in.li[in.nl++] = k;
        }
        if (in.nl == 0)
        {
            for (int k = 0; k < 4; ++k)
                in.li[k] = k;
            in.nl = 4;
            builtin = true;
        }
        else
            builtin = false;
        fCurKey = -1;
    }

    // value of loop k at frame i (round its real length), channel c
    double val(int k, int64_t i, int c) const
    {
        if (builtin)
            return fBi[k][size_t(i % int64_t(fBiN))];
        const int ch = fFileCh[k];
        const int64_t f = i % int64_t(fLR[k]);
        return double(fFile[k][size_t(f * ch + (ch == 1 ? 0 : c))]);
    }

    void sample(double& l, double& r)
    {
        while (fMqI < fMqN && double(fMq[fMqI].offset) <= double(fSi))
        {
            if ((fMq[fMqI].st & 0xF0) == 0x90 && fMq[fMqI].d2 > 0)
                in.vr = double(fMq[fMqI].d1) - 60;
            ++fMqI;
        }

        double bb;
        if (fPlaying)
            bb = fB0 + fSi * fBInc;
        else
        {
            bb = fFb;
            fFb += fBInc;
        }
        fBb = bb;
        fSi += 1;
        double ol = 0, orr = 0;
        step = -1;
        if (bb >= 0 && in.nl > 0)
        {
            // the slice: decided with 1e-6 of a slice to spare (Bible II.2)
            const double t = bb / fLbt * in.ns;
            const double kk = std::floor(t + 0.000001);
            const double c = std::floor(kk / in.ns);
            const double s = kk - c * in.ns;
            step = int(s);
            const double key = c * 64 + s;
            const double dt = fBInc / fLbt * in.ns;
            if (key != fCurKey)
            {
                fCurKey = key;
                fF = std::max(0.0, std::floor((t - kk) / dt + 0.001)) * dt;
                const double blk = fRr > 0 ? std::floor(c / fRr) : 0;
                block = blk;
            const Pick p = s > 0 ? pick(in, s - 1, blk) : pick(in, in.ns - 1, fRr > 0 ? std::floor((c - 1) / fRr) : 0);
                const bool pNorm = p.on && !p.rev && !p.rep && p.pit == 0;
                const Pick n = s < in.ns - 1 ? pick(in, s + 1, blk) : pick(in, 0, fRr > 0 ? std::floor((c + 1) / fRr) : 0);
                const bool nNorm = n.on && !n.rev && !n.rep && n.pit == 0;
                fC = pick(in, s, blk);
                fCNorm = fC.on && !fC.rev && !fC.rep && fC.pit == 0;
                fContPrev = fCNorm && pNorm && p.src == fC.src && p.pos == std::fmod(fC.pos + (in.ns - 1), in.ns);
                fContNext = fCNorm && nNorm && n.src == fC.src && n.pos == std::fmod(fC.pos + 1, in.ns);
            }
            else
                fF += dt;
            const double f = fF;
            double g, sg, nsg;
            if (fC.pit == 1)
            {
                g = f * 2;
                g -= std::floor(g);
                sg = g;
                nsg = 2;
            }
            else if (fC.pit == -1)
            {
                g = f * 0.5;
                sg = f;
                nsg = 1;
            }
            else if (fC.rep)
            {
                g = f * 2;
                g -= std::floor(g);
                sg = g;
                g *= 0.5;
                nsg = 2;
            }
            else
            {
                g = f;
                sg = f;
                nsg = 1;
            }
            if (fC.rev)
                g = 1 - g;
            double e = fC.on ? 1 : 0;
            if (fCNorm)
            {
                if (!fContPrev)
                    e = std::min(e, f / fFf);
                if (fGt < 1 || !fContNext)
                    e = std::min(e, std::max(0.0, (fGt - f) / fFf));
            }
            else
            {
                e = std::min(e, std::min(sg, 1 - sg) / (fFf * nsg));
                if (fGt < 1)
                    e = std::min(e, std::max(0.0, (fGt - f) / fFf));
            }
            if (e > 0)
            {
                const int k = fC.src;
                const double q = (fC.pos + g) * (fLF[k] / in.ns);
                const double i = std::floor(q);
                const double fr = q - i;
                const int64_t i0 = int64_t(i), i1 = int64_t(i + 1);
                double a0 = val(k, i0, 0), a1 = val(k, i1, 0);
                ol = (a0 + (a1 - a0) * fr) * e;
                if (builtin || fFileCh[k] == 1)
                    orr = ol;
                else
                {
                    a0 = val(k, i0, 1);
                    a1 = val(k, i1, 1);
                    orr = (a0 + (a1 - a0) * fr) * e;
                }
            }
        }
        l = (fInOn ? l : 0) + ol * fVol;
        r = (fInOn ? r : 0) + orr * fVol;
    }

    double fSr = 44100;
    int fBiN = 64;
    std::vector<double> fBi[4];
    std::vector<float> fFile[4];
    std::string fPath[4];
    int fFileCh[4] = { 1, 1, 1, 1 };
    bool fLK[4] = {};
    double fLR[4] = {}, fLF[4] = {};
    double fS[kNumParams] = {};
    double fGnS = 55555;
    MidiEv fMq[kMaxEvents] = {};
    uint32_t fMqN = 0, fMqI = 0;
    double fSi = 0, fFb = 0, fBb = 0;
    bool fPlaying = false;
    double fBInc = 0, fB0 = 0, fFf = 0.01;
    double fCurKey = -1, fF = 0;
    Pick fC;
    bool fCNorm = false, fContPrev = false, fContNext = false;
    double fBars = 1, fLbt = 4, fRr = 0, fGt = 1, fVol = 1;
    bool fInOn = true;
};

} // namespace nullloopmix
