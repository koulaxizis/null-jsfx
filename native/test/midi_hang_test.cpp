/*
 * NULL JSFX - checks that Euclid and Beat Gen leave no note hanging when they are reset while a
 * note sounds.
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * usage: midi_hang_test (needs no plugin binary: it runs the DSP cores)
 *
 * With Run Always the two play while the host is stopped, and REAPER resets the VST3/CLAP at Play,
 * Record and render (Bible II.1). Before 2026-12-22 the reset dropped the note sounding then without
 * its note-off (portable REAPER 7.86: 5 of 5 starts with a note sounding left one open in the CLAP
 * and VST3, B43), while the JSFX sends the note-off at the transport start. For every tempo and
 * block length below: run stopped until a note sounds, reset(), then play: the note-off of every
 * note that sounded comes at offset 0 of the first block after the reset, every note-on gets its
 * note-off, and a reset with no note sounding sends nothing a fresh instance would not.
 */

#include "../plugins/beat_gen/BeatGenDSP.hpp"
#include "../plugins/euclid/EuclidDSP.hpp"

#include <cstdio>
#include <vector>

struct Ev { uint32_t block, ofs; int a, b, c; };

template <class Proc>
static std::vector<Ev> run(Proc& p, int blocks, uint32_t frames, bool playing, double tempo, double& beat, uint32_t& bi)
{
    std::vector<Ev> out;
    for (int k = 0; k < blocks; ++k, ++bi)
    {
        p.begin(frames, playing, tempo, beat);
        for (uint32_t i = 0; i < frames; ++i)
            p.processSample([&](uint32_t ofs, int a, int b, int c) { out.push_back({ bi, ofs, a, b, c }); });
        if (playing)
            beat += double(frames) * tempo / (60.0 * 48000.0);
    }
    return out;
}

// the notes left open at the end of evs (channel * 128 + key), counting note-ons and note-offs
static int openNotes(const std::vector<Ev>& evs)
{
    std::vector<int> on(16 * 128, 0);
    int open = 0;
    for (const Ev& e : evs)
    {
        const int st = e.a & 0xF0, k = (e.a & 15) * 128 + e.b;
        if (st == 0x90 && e.c > 0)
            on[k] += 1;
        else if (st == 0x80 || st == 0x90)
            on[k] = 0;
    }
    for (int v : on)
        open += v > 0;
    return open;
}

template <class Proc, class Params>
static int check(const char* name, const Params& prm, uint32_t frames, double tempo)
{
    int fails = 0;
    Proc p;
    p.setSampleRate(48000.0);
    p.setParams(prm);
    p.reset();
    double beat = 0.0;
    uint32_t bi = 0;
    std::vector<Ev> all;
    // stopped, Run Always: until a note sounds at the end of a block
    int n = 0;
    while (n < 2000)
    {
        std::vector<Ev> e = run(p, 1, frames, false, tempo, beat, bi);
        all.insert(all.end(), e.begin(), e.end());
        ++n;
        if (openNotes(all) > 0)
            break;
    }
    const int sounding = openNotes(all);
    if (sounding == 0)
    {
        printf("FAIL %s (%u frames, %.0f bpm): no note sounded while stopped\n", name, frames, tempo);
        return 1;
    }
    // REAPER's reset at Play, then 2 s of playing from 0
    p.reset();
    p.setParams(prm);
    const uint32_t first = bi;
    std::vector<Ev> after = run(p, int(2.0 * 48000.0 / frames), frames, true, tempo, beat = 0.0, bi);
    std::vector<Ev> joined = all;
    joined.insert(joined.end(), after.begin(), after.end());
    int offs0 = 0;
    for (const Ev& e : after)
        if (e.block == first && e.ofs == 0 && (e.a & 0xF0) == 0x80)
            ++offs0;
    if (offs0 < sounding)
    {
        printf("FAIL %s (%u frames, %.0f bpm): %d note(s) sounded at the reset, %d note-off(s) at offset 0 after it\n",
               name, frames, tempo, sounding, offs0);
        ++fails;
    }
    // the last notes may still sound at the end: stop, and every note must be off
    std::vector<Ev> stop = run(p, 4, frames, false, tempo, beat, bi);
    (void)stop;
    Params off = prm;
    off.run = 0;
    p.setParams(off);
    std::vector<Ev> tail = run(p, 8, frames, false, tempo, beat, bi);
    joined.insert(joined.end(), stop.begin(), stop.end());
    joined.insert(joined.end(), tail.begin(), tail.end());
    const int open = openNotes(joined);
    if (open > 0)
    {
        printf("FAIL %s (%u frames, %.0f bpm): %d note(s) left open\n", name, frames, tempo, open);
        ++fails;
    }
    // a reset with nothing sounding is a fresh start: the same events as a fresh instance
    Proc a, b;
    a.setSampleRate(48000.0), b.setSampleRate(48000.0);
    a.setParams(off), b.setParams(off);
    a.reset(), b.reset();
    double ba = 0.0, bb = 0.0;
    uint32_t ia = 0, ib = 0;
    run(a, 50, frames, true, tempo, ba, ia);
    run(a, 20, frames, false, tempo, ba, ia);
    a.reset();
    a.setParams(off);
    ba = 0.0;
    ia = 0;
    std::vector<Ev> ea = run(a, 100, frames, true, tempo, ba, ia);
    std::vector<Ev> eb = run(b, 100, frames, true, tempo, bb, ib);
    bool same = ea.size() == eb.size();
    for (size_t i = 0; same && i < ea.size(); ++i)
        same = ea[i].block == eb[i].block && ea[i].ofs == eb[i].ofs && ea[i].a == eb[i].a && ea[i].b == eb[i].b && ea[i].c == eb[i].c;
    if (!same)
    {
        printf("FAIL %s (%u frames, %.0f bpm): after a Stop and reset() the events differ from a fresh instance\n", name, frames, tempo);
        ++fails;
    }
    if (!fails)
        printf("ok   %s (%u frames, %.0f bpm): %d note(s) ended at the reset\n", name, frames, tempo, sounding);
    return fails;
}

int main()
{
    int fails = 0;
    const uint32_t frames[] = { 64, 512, 1000 };
    const double tempi[] = { 90.0, 120.0, 173.0 };
    for (uint32_t f : frames)
        for (double t : tempi)
        {
            nulleuclid::Params e;
            e.run = 1;
            e.gate = 90.0;
            fails += check<nulleuclid::EuclidProcessor>("euclid", e, f, t);
            nullbeatgen::Params g;
            g.run = 1;
            g.gate = 90.0;
            fails += check<nullbeatgen::BeatGenProcessor>("beat_gen", g, f, t);
        }
    printf("\n%d failed\n", fails);
    return fails ? 1 : 0;
}
