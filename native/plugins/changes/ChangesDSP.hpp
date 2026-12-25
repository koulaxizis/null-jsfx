/*
 * NULL JSFX - Changes (VST3/CLAP): the progression, the chords and the lead zones of
 * changes.jsfx (the cg_* functions), step for step, and its own note tracking (every note has
 * its output channel, which common/NullMidiNotes.hpp does not keep), so the MIDI that goes out
 * is the same message for message, at the same sample.
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

namespace nullchanges {

struct Params {
    int key = 0, mood = 0, prog = 0, seed = 1, len = 4, cplx = 2, modal = 0, ext = 2, voicing = 0, coct = 3;
    double strumMs = 0.0;
    int sdir = 0, bass = 1, rule[3] = { 2, 4, 8 }, dromos = 0, loct = 4, land = 1, follow = 1, bright = 0;
    int ckeys = 2, lkeys = 4, cch = 0, bch = 1, lch = 2;
};

// the Greek dromoi, tempered (as Chords and Scale)
static const int kDromoi[11][7] = {
    { 0, 1, 3, 5, 7, 8, 10 },  // Usak
    { 0, 1, 4, 5, 7, 8, 10 },  // Hijaz
    { 0, 1, 4, 5, 7, 8, 11 },  // Hijazkiar
    { 0, 2, 3, 4, 7, 8, 10 },  // Sabah
    { 0, 2, 4, 5, 7, 9, 10 },  // Rast
    { 0, 2, 3, 6, 7, 9, 10 },  // Nikriz
    { 0, 1, 4, 6, 7, 8, 11 },  // Pireotikos
    { 0, 1, 3, 5, 7, 9, 10 },  // Kiourdi
    { 0, 2, 3, 6, 7, 8, 11 },  // Niavent
    { 0, 3, 4, 5, 7, 9, 11 },  // Houzam
    { 0, 3, 4, 5, 7, 8, 11 },  // Segiah
};

static int pc12(int x) { return ((x % 12) + 12) % 12; }

static void sortInts(int* o, int n)
{
    for (int i = 1; i < n; ++i)
    {
        const int t = o[i];
        int j = i - 1;
        while (j >= 0 && o[j] > t)
        {
            o[j + 1] = o[j];
            --j;
        }
        o[j + 1] = t;
    }
}

// the progression and the current chord: what the lead zones play over it (cg_prog .. cg_lead_note).
// The interface keeps one too, to show the steps and the zones from the parameters.
class Harmony
{
public:
    Params p;
    int str[8] = {}, stq[8] = {}; // root per step (semitones from Key), quality (0 maj, 1 min, 2 dim, 3 dom)
    int nst = 4, cur = 0;
    bool cht[12] = {};

    // @slider: the progression, the current step kept when it still exists
    void set(const Params& np)
    {
        p = np;
        prog();
        if (cur >= nst)
            cur = 0;
        chordTones();
    }

    int root(int k) const { return (p.key + str[k]) % 12; }

    // the intervals of quality q at Extensions e into iv; returns how many (cg_ivs)
    static int intervals(int q, int e, int* iv)
    {
        iv[0] = 0;
        iv[1] = q == 0 || q == 3 ? 4 : 3;
        iv[2] = q == 2 ? 6 : 7;
        int c = 3;
        if (e == 1) { iv[3] = q == 0 ? 11 : 10; c = 4; }
        if (e == 2) { iv[3] = q == 0 ? 11 : 10; iv[4] = q == 2 ? 17 : 14; c = 5; }
        if (e == 3)
        {
            iv[3] = q == 0 ? 11 : 10;
            if (q == 2) { iv[4] = 17; c = 5; }
            else if (q == 1) { iv[4] = 14; iv[5] = 17; c = 6; }
            else { iv[4] = 14; iv[5] = 21; c = 6; }
        }
        return c;
    }

    // cg_cht: the current chord's tones from its root, with a seventh even at Extensions Triad
    void chordTones()
    {
        std::memset(cht, 0, sizeof(cht));
        int iv[8] = {};
        const int c = intervals(stq[cur], p.ext > 1 ? p.ext : 1, iv);
        for (int i = 0; i < c; ++i)
            cht[iv[i] % 12] = true;
    }

    // cg_set: rule u over the current chord into ls (ascending pitch classes from its root); how many
    int ruleSet(int u, int* ls) const
    {
        const int r = str[cur], q = stq[cur], t = q == 0 || q == 3 ? 4 : 3;
        bool fl[12] = {};
        auto f = [&](int o) { fl[pc12(o)] = true; };
        if (u == 0)
        {
            for (int i = 0; i < 12; ++i)
                fl[i] = cht[i];
        }
        else if (u == 1)
        {
            f(0); f(t); f(q == 0 ? 11 : 10);
        }
        else if (u == 2)
        {
            if (q == 2) { f(0); f(3); f(6); f(10); }
            else if (t == 3) { f(0); f(3); f(5); f(7); f(10); }
            else { f(0); f(2); f(4); f(7); f(9); }
        }
        else if (u == 3)
        {
            if (t == 3) { f(0); f(3); f(5); f(6); f(7); f(10); }
            else { f(0); f(2); f(3); f(4); f(7); f(9); }
        }
        else if (u == 4 || u == 5 || u == 6)
        {
            int ml[7];
            mode(ml);
            if (u == 5)
            {
                f(ml[4]); f(ml[6]); f(ml[1]);
            }
            else
            {
                for (int i = 0; i < 7; ++i)
                    f(ml[i]);
                if (u == 6)
                {
                    if (fl[10] && fl[4]) f(11);
                    else if (fl[11] && fl[4]) f(8);
                    else if (fl[3]) f(4);
                    else f(11);
                }
            }
        }
        else if (u == 7)
        {
            const int n = (cur + 1) % nst;
            int iv[8] = {};
            const int m = intervals(stq[n], p.ext > 1 ? p.ext : 1, iv);
            for (int i = 0; i < m; ++i)
                f(str[n] + iv[i] - r);
        }
        else if (u == 8)
        {
            f(1); f(t + 1); f((q == 2 ? 6 : 7) + 1); f((q == 0 ? 11 : 10) + 1);
        }
        else if (u == 9)
        {
            f(0); f(1); f(3); f(4); f(6); f(7); f(9); f(10);
        }
        else if (u == 10)
        {
            f(0); f(2); f(4); f(6); f(8); f(10);
        }
        else
        {
            for (int i = 0; i < 7; ++i)
                f(kDromoi[p.dromos][i] - r);
        }
        int m = 0;
        for (int i = 0; i < 12; ++i)
            if (fl[i])
                ls[m++] = i;
        return m;
    }

    // cg_lead_note: the note of key i (0..11) of lead zone z over the current chord
    int leadNote(int z, int i) const
    {
        int ls[12];
        const int m = ruleSet(p.rule[z], ls);
        int b = 12 * (p.loct + 1) + root(cur);
        if (root(cur) >= 6)
            b -= 12;
        int pn = b + ls[i % m] + 12 * (i / m);
        while (pn > 127)
            pn -= 12;
        return pn;
    }

    // cg_build: the voiced chord of step k into nt; how many notes
    int build(int k, int* nt) const
    {
        int iv[8] = {};
        int c = intervals(stq[k], p.ext, iv);
        if (p.voicing == 1 && c >= 3)
        {
            iv[c - 2] -= 12;
            sortInts(iv, c);
        }
        if (p.voicing == 2)
        {
            const int t = c > 3 ? iv[3] : iv[2];
            const int j = iv[c - 1];
            iv[2] = t;
            c = 3;
            if (p.ext >= 2) { iv[3] = j; c = 4; }
        }
        if (p.voicing == 3 && c >= 4)
        {
            for (int i = 0; i < c - 1; ++i)
                iv[i] = iv[i + 1];
            c -= 1;
        }
        if (p.voicing == 4)
        {
            for (int i = 1; i < c; i += 2)
                iv[i] += 12;
            sortInts(iv, c);
        }
        const int b = 12 * (p.coct + 1) + root(k);
        int j = 0;
        for (int i = 0; i < c; ++i)
        {
            const int m = b + iv[i];
            if (m >= 0 && m <= 127 && (j == 0 || m != nt[j - 1]))
                nt[j++] = m;
        }
        return j;
    }

private:
    double gst = 0.0;

    // one Park-Miller step in exact doubles, a value in [0, 1) (cg_gr)
    double gr()
    {
        gst *= 16807.0;
        gst -= std::floor(gst / 2147483647.0) * 2147483647.0;
        return gst / 2147483648.0;
    }

    // cg_next: the chord after degree d, weighted pulls of functional harmony
    int next(int m, int d)
    {
        const double r = gr();
        if (m == 0)
            return d == 0 ? (r < 3.0 / 12.0 ? 3 : r < 6.0 / 12.0 ? 4 : r < 9.0 / 12.0 ? 5 : r < 11.0 / 12.0 ? 1 : 2)
                 : d == 1 ? (r < 4.0 / 6.0 ? 4 : r < 5.0 / 6.0 ? 3 : 5)
                 : d == 2 ? (r < 3.0 / 5.0 ? 5 : 3)
                 : d == 3 ? (r < 3.0 / 8.0 ? 4 : r < 6.0 / 8.0 ? 0 : r < 7.0 / 8.0 ? 1 : 5)
                 : d == 4 ? (r < 4.0 / 8.0 ? 0 : r < 7.0 / 8.0 ? 5 : 3)
                 : (r < 3.0 / 8.0 ? 3 : r < 5.0 / 8.0 ? 1 : r < 7.0 / 8.0 ? 4 : 2);
        return d == 0 ? (r < 3.0 / 12.0 ? 3 : r < 6.0 / 12.0 ? 5 : r < 9.0 / 12.0 ? 6 : r < 11.0 / 12.0 ? 2 : 4)
             : d == 2 ? (r < 3.0 / 7.0 ? 5 : r < 5.0 / 7.0 ? 6 : 3)
             : d == 3 ? (r < 2.0 / 7.0 ? 4 : r < 4.0 / 7.0 ? 0 : r < 6.0 / 7.0 ? 6 : 5)
             : d == 4 ? (r < 4.0 / 6.0 ? 0 : 5)
             : d == 5 ? (r < 3.0 / 8.0 ? 6 : r < 5.0 / 8.0 ? 3 : r < 7.0 / 8.0 ? 2 : 0)
             : (r < 3.0 / 7.0 ? 0 : r < 6.0 / 7.0 ? 2 : 5);
    }

    void degree(int k, int m, int d)
    {
        static const int majR[7] = { 0, 2, 4, 5, 7, 9, 11 }, majQ[7] = { 0, 1, 1, 0, 3, 1, 2 };
        static const int minR[7] = { 0, 2, 3, 5, 7, 8, 10 }, minQ[7] = { 1, 2, 0, 1, 3, 0, 3 };
        str[k] = m == 0 ? majR[d] : minR[d];
        stq[k] = m == 0 ? majQ[d] : minQ[d];
    }

    void borrow(int k, int m)
    {
        const int r = str[k], q = stq[k];
        if (m == 0)
        {
            if (r == 5 && q == 0) stq[k] = 1;                       // IV -> iv
            else if (r == 9 && q == 1) { str[k] = 8; stq[k] = 0; }  // vi -> bVI
            else if (r == 4 && q == 1) { str[k] = 3; stq[k] = 0; }  // iii -> bIII
            else if (r == 7 && q == 3) str[k] = 10;                 // V7 -> bVII7
            else if (r == 2 && q == 1) stq[k] = 2;                  // ii -> ii half-diminished
        }
        else
        {
            if (r == 5 && q == 1) stq[k] = 0;                       // iv -> IV
            else if (r == 2 && q == 2) stq[k] = 1;                  // ii half-diminished -> ii
        }
    }

    void fix4(int r1, int q1, int r2, int q2, int r3, int q3, int r4, int q4)
    {
        str[0] = r1; stq[0] = q1; str[1] = r2; stq[1] = q2;
        str[2] = r3; stq[2] = q3; str[3] = r4; stq[3] = q4;
        nst = 4;
    }

    // cg_prog
    void prog()
    {
        if (p.prog == 0)
        {
            gst = double(p.seed) * 69621.0 + 17.0;
            for (int k = 0; k < 4; ++k)
                gr();
            nst = p.len;
            degree(0, p.mood, 0);
            int d = 0;
            for (int k = 1; k < nst; ++k)
            {
                int e;
                if (k == nst - 1 && p.modal != 1)
                {
                    const double r = gr();
                    if (p.mood == 0)
                    {
                        e = r < 0.5 ? 3 : 4;
                        if (e == d)
                            e = 7 - e;
                    }
                    else
                    {
                        e = r < 0.5 ? 4 : 6;
                        if (e == d)
                            e = 10 - e;
                    }
                }
                else
                    e = next(p.mood, d);
                d = e;
                degree(k, p.mood, d);
            }
            for (int k = nst - 1; k >= 1; --k)
            {
                const double r1 = gr();
                const double r2 = gr();
                const int sr = str[(k + 1) % nst], sq = stq[(k + 1) % nst];
                if (p.cplx >= 2 && sq == 3 && r1 < 0.45)
                {
                    str[k] = (sr + 7) % 12; stq[k] = 1;
                }
                else if (p.cplx >= 3 && sq != 2 && stq[k] != 3 && r1 < 0.35)
                {
                    str[k] = (sr + 7) % 12; stq[k] = 3;
                }
                else if (p.cplx >= 4 && r1 >= 0.7)
                    borrow(k, p.mood);
                if (p.cplx >= 5 && stq[k] == 3 && str[k] == (sr + 7) % 12 && r2 < 0.5)
                    str[k] = (sr + 1) % 12;
            }
            if (p.modal == 2)
                for (int k = 1; k < nst; ++k)
                    stq[k] = stq[0];
        }
        else if (p.prog == 1) fix4(0, 0, 7, 3, 9, 1, 5, 0);   // Pop: I V7 vi IV
        else if (p.prog == 2) fix4(5, 0, 4, 1, 2, 1, 0, 0);   // Neo-Soul: IV iii ii I
        else if (p.prog == 3) { fix4(2, 1, 7, 3, 0, 0, 0, 0); nst = 3; } // ii V7 I
        else if (p.prog == 4) fix4(0, 0, 9, 1, 2, 1, 7, 3);   // Turnaround: I vi ii V7
        else if (p.prog == 5) fix4(0, 1, 5, 1, 7, 3, 0, 1);   // Minor: i iv V7 i
        else if (p.prog == 6) fix4(0, 1, 10, 0, 8, 0, 7, 3);  // Andalusian: i bVII bVI V7
        else if (p.prog == 7) fix4(0, 1, 8, 0, 3, 0, 10, 0);  // Epic: i bVI bIII bVII
        else if (p.prog == 8) fix4(0, 0, 1, 0, 10, 1, 0, 0);  // Hijaz: I bII bvii I
        else fix4(0, 1, 1, 0, 10, 1, 0, 1);                   // Usak: i bII bvii i
    }

    // cg_mode: the mode of the current chord into ml: the key's scale from its root when every
    // chord tone is in it, else the chord's own scale
    void mode(int* ml) const
    {
        static const int majS[7] = { 0, 2, 4, 5, 7, 9, 11 }, minS[7] = { 0, 2, 3, 5, 7, 8, 10 };
        const int r = str[cur], q = stq[cur];
        bool ok = true;
        for (int i = 0; i < 12; ++i)
            if (cht[i])
            {
                const int sc = pc12(r + i);
                if (p.mood == 0 ? (sc == 1 || sc == 3 || sc == 6 || sc == 8 || sc == 10)
                                : (sc == 1 || sc == 4 || sc == 6 || sc == 9 || sc == 11))
                    ok = false;
            }
        if (ok)
        {
            bool fl[12] = {};
            for (int i = 0; i < 7; ++i)
                fl[pc12((p.mood == 0 ? majS[i] : minS[i]) - r)] = true;
            int n = 0;
            for (int i = 0; i < 12; ++i)
                if (fl[i])
                    ml[n++] = i;
        }
        else
        {
            ml[0] = 0;
            ml[1] = q == 2 ? 1 : 2;
            ml[2] = q == 0 || q == 3 ? 4 : 3;
            ml[3] = 5;
            ml[4] = q == 2 ? 6 : 7;
            ml[5] = q == 2 ? 8 : 9;
            ml[6] = q == 0 ? 11 : 10;
        }
    }
};

// the MIDI processing (cg_on .. cg_emit and @block)
class ChangesProcessor
{
public:
    static constexpr int kKeys = 2048, kPerKey = 8, kQueue = 1024;

    void setSampleRate(double sr) { fSr = sr; }

    // @init
    void reset()
    {
        std::memset(fAct, 0, sizeof(fAct));
        std::memset(fSn, 0, sizeof(fSn));
        std::memset(fSo, 0, sizeof(fSo));
        std::memset(fSc, 0, sizeof(fSc));
        std::memset(fKind, 0, sizeof(fKind));
        std::memset(fKz, 0, sizeof(fKz));
        std::memset(fKi, 0, sizeof(fKi));
        std::memset(fVel, 0, sizeof(fVel));
        std::memset(fCnt, 0, sizeof(fCnt));
        for (int i = 0; i < kKeys * kPerKey; ++i)
            fSon[i] = 0.0;
        fQn = 0;
        fPos = 0.0;
        fH.cur = 0;
        fH.nst = 4;
        fLandP = false;
    }

    // @slider
    void setParams(const Params& p) { fH.set(p); }

    // the start of @block
    void begin() { fStrum = std::floor(fH.p.strumMs * fSr / 1000.0 + 0.5); }

    // one incoming message (cg_in)
    void input(uint32_t ofs, int a, int b, int c)
    {
        const double t = fPos + ofs;
        const int st = a & 0xF0, ch = a & 0x0F, s = ch * 128 + b;
        if (st == 0x90 && c > 0)
            on(t, ch, b, c);
        else if (st == 0x80 || st == 0x90)
        {
            if (fAct[s])
                release(t, s, st == 0x80 ? c : 0);
        }
        else if (st == 0xA0)
        {
            for (int i = 0; i < fSn[s]; ++i)
                if (fSon[s * kPerKey + i] <= t)
                    put(t, 0xA0 | fSc[s * kPerKey + i], fSo[s * kPerKey + i], c, -1);
        }
        else if (st == 0xB0 && b == 1 && fH.p.bright == 2)
            put(t, 0xB0 | fH.p.lch, 74, c, -1);
        else if (st == 0xB0 && (b == 120 || b == 123))
        {
            for (int i = 0; i < 128; ++i)
                if (fAct[ch * 128 + i])
                    release(t, ch * 128 + i, 0);
            put(t, a, b, c, -1);
        }
        else
            put(t, a, b, c, -1);
    }

    // the messages due in this block, in order: send(offset, status, d1, d2) (cg_emit)
    template <class Send>
    void end(uint32_t frames, Send&& send)
    {
        const double e = fPos + frames;
        int i = 0;
        for (; i < fQn && fQ[i].t < e; ++i)
        {
            const Msg& m = fQ[i];
            const uint32_t ofs = uint32_t(m.t - fPos);
            const int st = m.a & 0xF0, k = (m.a & 0x0F) * 128 + m.b;
            if (st == 0x90)
            {
                if (fCnt[k] > 0)
                    send(ofs, 0x80 | (m.a & 0x0F), m.b, 0);
                send(ofs, m.a, m.b, m.c);
                fCnt[k] += 1;
            }
            else if (st == 0x80)
            {
                if (fCnt[k] > 0)
                {
                    fCnt[k] -= 1;
                    if (fCnt[k] == 0)
                        send(ofs, m.a, m.b, m.c);
                }
            }
            else
                send(ofs, m.a, m.b, m.c);
        }
        if (i > 0)
        {
            for (int j = 0; j + i < fQn; ++j)
                fQ[j] = fQ[j + i];
            fQn -= i;
        }
        fPos = e;
    }

    int current() const { return fH.cur; }
    // 1 while some key holds output note (channel * 128 + note)
    bool sounding(int k) const { return fCnt[k] > 0; }
    int leadChannel() const { return fH.p.lch; }

private:
    struct Msg { double t; int a, b, c, s; };

    // cg_put: queue a message at time t, after every one already queued for t or earlier
    void put(double t, int a, int b, int c, int s)
    {
        if (fQn >= kQueue)
            return;
        int i = fQn;
        while (i > 0 && fQ[i - 1].t > t)
        {
            fQ[i] = fQ[i - 1];
            --i;
        }
        fQ[i] = { t, a, b, c, s };
        ++fQn;
    }

    // cg_drop: take back the note-on of note p on channel ch that key s still has waiting
    void drop(int s, int p, int ch)
    {
        int f = -1;
        for (int i = 0; f < 0 && i < fQn; ++i)
            if (fQ[i].s == s && fQ[i].b == p && fQ[i].a == (0x90 | ch))
                f = i;
        if (f >= 0)
        {
            for (int i = f; i < fQn - 1; ++i)
                fQ[i] = fQ[i + 1];
            --fQn;
        }
    }

    // cg_release
    void release(double t, int s, int v)
    {
        const int n = fSn[s];
        for (int i = 0; i < n; ++i)
        {
            const int j = s * kPerKey + i;
            if (fSon[j] <= t)
                put(t, 0x80 | fSc[j], fSo[j], v, s);
            else
                drop(s, fSo[j], fSc[j]);
        }
        fAct[s] = 0;
        fSn[s] = 0;
        fKind[s] = 0;
    }

    // cg_start
    void start(double t, int s, int p, int ch, int v)
    {
        const int i = fSn[s];
        if (i < kPerKey)
        {
            fSo[s * kPerKey + i] = p;
            fSc[s * kPerKey + i] = ch;
            fSon[s * kPerKey + i] = t;
            put(t, 0x90 | ch, p, v, s);
            fSn[s] = i + 1;
        }
    }

    // cg_lead
    void lead(double t, int s, int z, int i, int v)
    {
        if (fAct[s])
            release(t, s, 0);
        int p = fH.leadNote(z, i);
        const int r = fH.root(fH.cur);
        if (fH.p.land && fLandP && !fH.cht[pc12(p - r)])
        {
            bool f = false;
            for (int d = 1; !f && d <= 6; ++d)
            {
                int q = p - d;
                if (q >= 0 && fH.cht[pc12(q - r)])
                {
                    p = q;
                    f = true;
                }
                else
                {
                    q = p + d;
                    if (q <= 127 && fH.cht[pc12(q - r)])
                    {
                        p = q;
                        f = true;
                    }
                }
            }
        }
        fLandP = false;
        if (fH.p.bright == 1)
            put(t, 0xB0 | fH.p.lch, 74, int(std::floor(i * 127.0 / 11.0 + 0.5)), -1);
        fAct[s] = 1;
        fKind[s] = 3;
        fKz[s] = z;
        fKi[s] = i;
        fVel[s] = v;
        start(t, s, p, fH.p.lch, v);
    }

    // cg_chord
    void chord(double t, int s, int k, int v)
    {
        if (fAct[s])
            release(t, s, 0);
        const int prev = fH.cur;
        fH.cur = k;
        fH.chordTones();
        fAct[s] = 1;
        fKind[s] = 1;
        fVel[s] = v;
        const int b = 12 * (fH.p.coct + 1) + fH.root(k);
        if (fH.p.bass > 0 && b - 12 * fH.p.bass >= 0)
            start(t, s, b - 12 * fH.p.bass, fH.p.bch, v);
        int nt[8] = {};
        const int c = fH.build(k, nt);
        for (int i = 0; i < c; ++i)
            start(t + i * fStrum, s, nt[fH.p.sdir ? c - 1 - i : i], fH.p.cch, v);
        if (k != prev)
        {
            fLandP = true;
            if (fH.p.follow)
            {
                for (int i = 0; i < kKeys; ++i)
                    if (i != s && fAct[i] && fKind[i] == 3)
                        lead(t, i, fKz[i], fKi[i], fVel[i]);
                fLandP = true;
            }
        }
    }

    // cg_on
    void on(double t, int ch, int n, int v)
    {
        const int s = ch * 128 + n;
        if (fAct[s])
            release(t, s, 0);
        int o = n / 12 - 1;
        const int pc = n % 12;
        int w = pc == 0 ? 0 : pc == 2 ? 1 : pc == 4 ? 2 : pc == 5 ? 3 : pc == 7 ? 4 : pc == 9 ? 5 : pc == 11 ? 6 : -1;
        const Params& p = fH.p;
        if (o == p.ckeys + 1 && pc == 0)
        {
            o = p.ckeys;
            w = 7;
        }
        if (o == p.ckeys && w >= 0)
            chord(t, s, w % fH.nst, v);
        else if (o == p.ckeys && (pc == 1 || pc == 3 || pc == 6))
        {
            const int b = 12 * (p.coct + 1) + fH.root(fH.cur) - 12 * (p.bass > 1 ? p.bass : 1) + (pc == 1 ? 0 : pc == 3 ? 7 : 12);
            fAct[s] = 1;
            fKind[s] = 2;
            fVel[s] = v;
            if (b >= 0 && b <= 127)
                start(t, s, b, p.bch, v);
        }
        else if (o >= p.lkeys && o <= p.lkeys + 2)
            lead(t, s, o - p.lkeys, pc, v);
        else
        {
            fAct[s] = 1;
            fKind[s] = 4;
            fVel[s] = v;
            start(t, s, n, ch, v);
        }
    }

    Harmony fH;
    double fSr = 44100.0, fStrum = 0.0, fPos = 0.0;
    bool fLandP = false;
    int fAct[kKeys] = {}, fSn[kKeys] = {}, fKind[kKeys] = {}, fKz[kKeys] = {}, fKi[kKeys] = {}, fVel[kKeys] = {};
    int fSo[kKeys * kPerKey] = {}, fSc[kKeys * kPerKey] = {};
    double fSon[kKeys * kPerKey] = {};
    int fCnt[16 * 128] = {};
    Msg fQ[kQueue] = {};
    int fQn = 0;
};

} // namespace nullchanges
