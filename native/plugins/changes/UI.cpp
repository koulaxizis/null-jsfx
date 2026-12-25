/*
 * NULL JSFX - Changes (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "NullUI.hpp"
#include "ChangesDSP.hpp"
#include "ChangesSliders.hpp"

#include <cstdio>

START_NAMESPACE_DISTRHO

// as changes_gfx.jsfx: PROGRESSION tab: key, mood, progression, seed, length, complexity / modal,
// extensions, voicing, octave, strum, direction; LEADS tab: inside, colour, outside, dromos,
// lead octave, landing / follow, bright; KEYS AND MIDI tab: bass, chord keys, lead keys, the channels
static const NullKnobsUI::Control kControls[] = {
    { 0, NullKnobsUI::kSelect, "KEY", 0, 0, false },
    { 1, NullKnobsUI::kSelect, "MOOD", 0, 0, false },
    { 2, NullKnobsUI::kSelect, "PROGRESSION", 0, 0, false },
    { 3, NullKnobsUI::kKnob, "SEED", 0, 0, false },
    { 4, NullKnobsUI::kKnob, "LENGTH", 0, 0, false },
    { 5, NullKnobsUI::kKnob, "COMPLEXITY", 0, 0, false },
    { 6, NullKnobsUI::kSelect, "MODAL", 1, 0, false },
    { 7, NullKnobsUI::kSelect, "EXTENSIONS", 1, 0, false },
    { 8, NullKnobsUI::kSelect, "VOICING", 1, 0, false },
    { 9, NullKnobsUI::kKnob, "OCTAVE", 1, 0, false },
    { 10, NullKnobsUI::kKnob, "STRUM", 1, 0, false },
    { 11, NullKnobsUI::kSelect, "DIRECTION", 1, 0, false },
    { 13, NullKnobsUI::kSelect, "INSIDE", 0, 1, false },
    { 14, NullKnobsUI::kSelect, "COLOUR", 0, 1, false },
    { 15, NullKnobsUI::kSelect, "OUTSIDE", 0, 1, false },
    { 16, NullKnobsUI::kSelect, "DROMOS", 0, 1, false },
    { 17, NullKnobsUI::kKnob, "LEAD OCTAVE", 0, 1, false },
    { 18, NullKnobsUI::kSelect, "LANDING", 0, 1, false },
    { 19, NullKnobsUI::kSelect, "FOLLOW", 1, 1, false },
    { 20, NullKnobsUI::kSelect, "BRIGHT", 1, 1, false },
    { 12, NullKnobsUI::kSelect, "BASS", 0, 2, false },
    { 21, NullKnobsUI::kKnob, "CHORD KEYS", 0, 2, false },
    { 22, NullKnobsUI::kKnob, "LEAD KEYS", 0, 2, false },
    { 23, NullKnobsUI::kKnob, "CHORD CH", 0, 2, false },
    { 24, NullKnobsUI::kKnob, "BASS CH", 0, 2, false },
    { 25, NullKnobsUI::kKnob, "LEAD CH", 0, 2, false },
};

static const char* const kNoteNames[12] = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
static const char* const kDegNames[12] = { "R", "b9", "9", "b3", "3", "11", "b5", "5", "b13", "13", "b7", "7" };
static const char* const kRuleNames[12] = { "CHORD TONES", "GUIDE TONES", "PENTA", "BLUES", "MODE", "UPPER TRIAD", "BEBOP",
                                            "NEXT CHORD", "TENSION", "DIMINISHED", "WHOLE TONE", "DROMOS" };

class UIChanges : public NullKnobsUI
{
public:
    UIChanges()
        : NullKnobsUI({ "CHANGES", "MIDI", 480, 180, "PROGRESSION|LEADS|KEYS AND MIDI", 2, nullchanges::kUiSliders,
                        nullchanges::kNumSliders, kControls, sizeof(kControls) / sizeof(kControls[0]), true }) {}

protected:
    int iv(uint32_t p) const { return int(std::lround(value(p))); }

    // cg_qname: the chord's suffix at the Extensions shown
    static const char* qname(int q, int ext)
    {
        if (q == 0) return ext == 0 ? "" : ext == 1 ? "maj7" : ext == 2 ? "maj9" : "maj13";
        if (q == 1) return ext == 0 ? "m" : ext == 1 ? "m7" : ext == 2 ? "m9" : "m11";
        if (q == 2) return ext == 0 ? "dim" : "m7b5";
        return ext == 0 ? "" : ext == 1 ? "7" : ext == 2 ? "9" : "13";
    }

    // cg_roman: the Roman numeral of a root (semitones from Key) and a quality
    static void roman(char* buf, size_t n, int r, int q, int ext)
    {
        const bool lo = q == 1 || q == 2;
        // a flat before the next degree up: 1 bII, 3 bIII, 6 bV, 8 bVI, 10 bVII
        const char* name = lo ? (r <= 0 ? "i" : r <= 2 ? "ii" : r <= 4 ? "iii" : r == 5 ? "iv" : r <= 7 ? "v" : r <= 9 ? "vi" : "vii")
                              : (r <= 0 ? "I" : r <= 2 ? "II" : r <= 4 ? "III" : r == 5 ? "IV" : r <= 7 ? "V" : r <= 9 ? "VI" : "VII");
        std::snprintf(buf, n, "%s%s%s", r == 1 || r == 3 || r == 6 || r == 8 || r == 10 ? "b" : "", name,
                      q == 2 ? "o" : q == 3 && ext > 0 ? "7" : "");
    }

    void pad(float x, float y, float w, float h, uint32_t fill, uint32_t edge)
    {
        beginPath();
        roundedRect(x + 0.5f, y + 0.5f, w - 1.0f, h - 1.0f, 4.0f);
        fillColor(col(fill));
        this->fill();
        strokeColor(col(edge));
        strokeWidth(1.0f);
        stroke();
    }

    // as changes_gfx.jsfx: the current chord's symbol and numeral, the steps as chips with the
    // current one lit, and the three lead zones, 12 keys each: the degree and the note each key
    // plays now, the guide tones outlined, the root tinted, the notes sounding silver
    void drawDisplay() override
    {
        nullchanges::Params p;
        p.key = iv(0); p.mood = iv(1); p.prog = iv(2); p.seed = iv(3); p.len = iv(4); p.cplx = iv(5); p.modal = iv(6);
        p.ext = iv(7); p.voicing = iv(8); p.coct = iv(9); p.strumMs = iv(10); p.sdir = iv(11); p.bass = iv(12);
        p.rule[0] = iv(13); p.rule[1] = iv(14); p.rule[2] = iv(15); p.dromos = iv(16); p.loct = iv(17);
        p.land = iv(18); p.follow = iv(19); p.bright = iv(20); p.ckeys = iv(21); p.lkeys = iv(22);
        p.cch = iv(23) - 1; p.bch = iv(24) - 1; p.lch = iv(25) - 1;
        fH.cur = 0;
        bool on[128] = {};
        if (nulljsfx::Taps* t = taps())
        {
            fH.cur = int(std::lround(t->extra.load(std::memory_order_relaxed)));
            for (int n = 0; n < 128; ++n)
                on[n] = (uint32_t(t->aux[n / 16].load(std::memory_order_relaxed)) >> (n % 16)) & 1u;
        }
        fH.set(p);
        const int cur = fH.cur, nst = fH.nst;

        char name[32], num[16], line[96];
        std::snprintf(name, sizeof(name), "%s%s", kNoteNames[fH.root(cur)], qname(fH.stq[cur], p.ext));
        label(30.0f, 78.0f, ALIGN_LEFT, 22.0f, 0.5f, theme::kText, name, true);
        roman(num, sizeof(num), fH.str[cur], fH.stq[cur], p.ext);
        std::snprintf(line, sizeof(line), "%s   %s %s   %d CHORDS", num, kNoteNames[p.key], p.mood ? "MINOR" : "MAJOR", nst);
        label(30.0f, 101.0f, ALIGN_LEFT, 8.0f, 1.2f, theme::kMuted, line, true);

        float x = 456.0f - float(nst) * 35.0f + 3.0f;
        for (int i = 0; i < nst; ++i, x += 35.0f)
        {
            roman(num, sizeof(num), fH.str[i], fH.stq[i], p.ext);
            pad(x, 70.0f, 32.0f, 18.0f, i == cur ? theme::kAccent : theme::kBackground, i == cur ? theme::kAccent : theme::kBorder);
            label(x + 16.0f, 79.0f, ALIGN_CENTER, 7.5f, 0.0f, i == cur ? theme::kBackground : theme::kText, num, true);
        }
        static const char* const exts[] = { "TRIADS", "7THS", "9THS", "RICH" };
        static const char* const voic[] = { "CLOSE", "DROP 2", "SHELL", "ROOTLESS", "SPREAD" };
        static const char* const bass[] = { "OFF", "ROOT", "LOW" };
        std::snprintf(line, sizeof(line), "%s  %s  BASS %s", exts[p.ext], voic[p.voicing], bass[p.bass]);
        label(456.0f, 101.0f, ALIGN_RIGHT, 7.5f, 1.2f, theme::kMuted, line, true);

        for (int z = 0; z < 3; ++z)
        {
            const float y = 116.0f + float(z) * 38.0f;
            label(24.0f, y + 7.0f, ALIGN_LEFT, 7.0f, 1.2f, theme::kMuted, z == 0 ? "INSIDE" : z == 1 ? "COLOUR" : "OUTSIDE", true);
            label(24.0f, y + 21.0f, ALIGN_LEFT, 7.0f, 0.6f, theme::kText, kRuleNames[p.rule[z]], true);
            for (int i = 0; i < 12; ++i)
            {
                const int n = fH.leadNote(z, i);
                const int d = nullchanges::pc12(n - fH.root(cur));
                const float px = 96.0f + float(i) * 30.0f;
                const bool lit = on[n], guide = d == 3 || d == 4 || d == 10 || d == 11;
                pad(px, y, 28.0f, 32.0f, lit ? theme::kAccent : d == 0 ? 0x3a3936 : theme::kBackground,
                    lit ? theme::kAccent : guide ? theme::kText : theme::kBorder);
                label(px + 14.0f, y + 11.0f, ALIGN_CENTER, 8.0f, 0.0f, lit ? theme::kBackground : theme::kText, kDegNames[d], true);
                label(px + 14.0f, y + 24.0f, ALIGN_CENTER, 6.5f, 0.0f, lit ? theme::kBackground : theme::kMuted, kNoteNames[n % 12], false);
            }
        }
    }

    void formatValue(uint32_t param, float v, char* buf, size_t n) override
    {
        if (param == 9 || param == 17 || param == 21 || param == 22)
            std::snprintf(buf, n, "C%d", int(std::lround(v)));
        else
            NullKnobsUI::formatValue(param, v, buf, n);
    }

private:
    nullchanges::Harmony fH;
};

UI* createUI()
{
    return new UIChanges();
}

END_NAMESPACE_DISTRHO
