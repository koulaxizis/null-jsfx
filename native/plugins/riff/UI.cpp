/*
 * NULL JSFX - Riff (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "NullUI.hpp"
#include "RiffDSP.hpp"
#include "RiffSliders.hpp"

#include <cstring>
#include <utility>

START_NAMESPACE_DISTRHO

// as riff_gfx.jsfx: PATTERN tab: key, scale, dromos, rate, steps, octaves, seed / density, length,
// variation, accent, velocity range, rhythm lock; EVOLVE tab: mutate, every, legato, pitch, edit, rotate
static const NullKnobsUI::Control kControls[] = {
    { 0, NullKnobsUI::kSelect, "KEY", 0, 0, false },
    { 1, NullKnobsUI::kSelect, "SCALE", 0, 0, false },
    { 16, NullKnobsUI::kSelect, "DROMOS", 0, 0, false },
    { 5, NullKnobsUI::kSelect, "RATE", 0, 0, false },
    { 4, NullKnobsUI::kKnob, "STEPS", 0, 0, false },
    { 6, NullKnobsUI::kKnob, "OCTAVES", 0, 0, false },
    { 2, NullKnobsUI::kKnob, "SEED", 0, 0, false },
    { 3, NullKnobsUI::kKnob, "DENSITY", 1, 0, false },
    { 7, NullKnobsUI::kKnob, "LENGTH", 1, 0, false },
    { 11, NullKnobsUI::kKnob, "VARIATION", 1, 0, false },
    { 10, NullKnobsUI::kKnob, "ACCENT", 1, 0, false },
    { 9, NullKnobsUI::kKnob, "VEL RANGE", 1, 0, false },
    { 8, NullKnobsUI::kKnob, "RHYTHM LOCK", 1, 0, false },
    { 12, NullKnobsUI::kKnob, "MUTATE", 0, 1, false },
    { 13, NullKnobsUI::kSelect, "EVERY", 0, 1, false },
    { 14, NullKnobsUI::kSelect, "LEGATO", 0, 1, false },
    { 15, NullKnobsUI::kSelect, "PITCH", 0, 1, false },
    { 17, NullKnobsUI::kSelect, "EDIT", 0, 1, false },
    { 18, NullKnobsUI::kKnob, "ROTATE", 0, 1, true },
    { 19, NullKnobsUI::kSelect, "FOLLOW", 1, 1, false },
    { 20, NullKnobsUI::kKnob, "SPLIT KEY", 1, 1, false },
    { 21, NullKnobsUI::kKnob, "FOLLOW CH", 1, 1, false },
};

static const char* const kNoteNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
static const char* const kScaleNames[] = { "MAJOR", "MINOR", "HARMONIC MINOR", "MELODIC MINOR", "DORIAN", "PHRYGIAN",
                                           "LYDIAN", "MIXOLYDIAN", "LOCRIAN", "MAJOR PENTATONIC", "MINOR PENTATONIC",
                                           "BLUES", "USAK", "HIJAZ", "HIJAZKIAR", "SABAH", "RAST", "NIKRIZ", "PIREOTIKOS", "KIOURDI", "NIAVENT", "HOUZAM", "SEGIAH" };

// the Rhythm Lock switch, the Freeze switch and the piano roll in the display (design units)
static constexpr float kLockX = 372.0f, kLockY = 65.0f, kLockW = 84.0f, kLockH = 18.0f;
static constexpr float kFrzX = 300.0f, kFrzW = 66.0f;
static constexpr float kRollX = 24.0f, kRollY = 90.0f, kRollW = 432.0f, kRollH = 110.0f;
// Rotate's arrows beside the roll (left and right), 18 wide, from y 120 to 170
static constexpr float kArrLX = 4.0f, kArrRX = 458.0f, kArrY = 120.0f, kArrW = 18.0f, kArrH = 50.0f;

class UIRiff : public NullKnobsUI
{
public:
    UIRiff()
        : NullKnobsUI({ "RIFF", "MIDI", 480, 160, "PATTERN|EVOLVE", 2, nullriff::kUiSliders, nullriff::kNumSliders,
                        kControls, sizeof(kControls) / sizeof(kControls[0]), true }) {}

protected:
    int iv(uint32_t p) const { return int(std::lround(value(p))); }

    nullriff::Params params() const
    {
        nullriff::Params p;
        p.key = iv(0); p.scale = iv(16) >= 1 ? 11 + iv(16) : iv(1); p.seed = iv(2); p.dens = iv(3) / 100.0; p.steps = iv(4); p.rate = iv(5);
        p.octs = iv(6); p.nlen = iv(7) / 100.0; p.lock = iv(8); p.vrng = iv(9) / 100.0; p.acc = iv(10) / 100.0;
        p.vari = iv(11) / 100.0;
        p.mut = iv(12) / 100.0; p.mevery = nullriff::everyCycles(iv(13)); p.leg = iv(14) != 0; p.chord = iv(15) != 0;
        p.edit = iv(17) != 0;
        p.rot = int(std::floor(double(value(18)) + 0.5));
        p.fol = int(std::floor(double(value(19)) + 0.5));
        p.fsplit = iv(20);
        p.fch = iv(21) - 1;
        return p;
    }

    // the pattern as it plays: the seed's (or the edits), then the mutations made since (the same stream)
    void shown(const nullriff::Params& p, nullriff::Pattern& o)
    {
        int mutations = 0;
        if (nulljsfx::Taps* t = taps())
            mutations = int(std::lround(t->aux[2].load(std::memory_order_relaxed)));
        nullriff::generate(p, o);
        nullriff::applyEdits(p, fEd, o);
        if (p.mut > 0.0)
            for (int k = 0; k < mutations; ++k)
                nullriff::mutate(p, o);
    }

    void box(float x, float y, float w, float h, uint32_t rgb, float alpha = 1.0f)
    {
        beginPath();
        rect(x, y, w, h);
        fillColor(col(rgb, alpha));
        fill();
    }

    static uint32_t mix(uint32_t a, uint32_t b, float k)
    {
        uint32_t o = 0;
        for (int sh = 0; sh <= 16; sh += 8)
        {
            const float ca = float((a >> sh) & 255u), cb = float((b >> sh) & 255u);
            o |= uint32_t(std::lround(ca * (1.0f - k) + cb * k)) << sh;
        }
        return o;
    }

    // as in riff_gfx.jsfx: the key and scale, the leading key and the step (or PLAY A KEY), the
    // Rhythm Lock switch, and the pattern as a piano roll: a column per step (beats shaded), a
    // row per degree (the roots tinted), each note a bar as long as Note Length, brighter the
    // louder, the step playing lit
    void drawDisplay() override
    {
        using namespace nullriff;
        const Params p = params();
        int step = -1, root = -1, sounding = -1;
        if (nulljsfx::Taps* t = taps())
        {
            step = int(std::lround(t->extra.load(std::memory_order_relaxed))) - 1;
            root = int(std::lround(t->aux[0].load(std::memory_order_relaxed))) - 1;
            sounding = int(std::lround(t->aux[1].load(std::memory_order_relaxed))) - 1;
        }
        shown(p, fPat);

        char line[96];
        std::snprintf(line, sizeof(line), "%s %s", kNoteNames[p.key], kScaleNames[p.scale]);
        label(30.0f, 74.0f, ALIGN_LEFT, 9.0f, 1.2f, theme::kText, line, true);
        if (step >= 0 && root >= 0)
            std::snprintf(line, sizeof(line), "ROOT %s%d  STEP %d/%d", kNoteNames[root % 12], root / 12 - 1, step + 1, p.steps);
        else
            std::snprintf(line, sizeof(line), "%d STEPS  PLAY A KEY", p.steps);
        label(294.0f, 74.0f, ALIGN_RIGHT, 7.5f, 1.2f, theme::kMuted, line, true);

        // the Freeze switch (Edit): FREEZE, or RESET EDITS while edits play
        beginPath();
        roundedRect(kFrzX + 0.5f, kLockY + 0.5f, kFrzW - 1.0f, kLockH - 1.0f, 4.0f);
        fillColor(col(theme::kBackground));
        fill();
        strokeColor(col(fFrzHover ? 0x45433f : theme::kBorder));
        strokeWidth(1.0f);
        stroke();
        label(kFrzX + kFrzW * 0.5f, kLockY + kLockH * 0.5f, ALIGN_CENTER, 7.0f, 0.8f, theme::kText,
              p.edit && fEd.has ? "RESET EDITS" : "FREEZE", true);

        // the Rhythm Lock switch
        const bool locked = p.lock > 0;
        beginPath();
        roundedRect(kLockX + 0.5f, kLockY + 0.5f, kLockW - 1.0f, kLockH - 1.0f, 4.0f);
        fillColor(col(locked ? theme::kAccent : theme::kBackground));
        fill();
        strokeColor(col(locked ? theme::kAccent : fLockHover ? 0x45433f : theme::kBorder));
        strokeWidth(1.0f);
        stroke();
        if (locked)
            std::snprintf(line, sizeof(line), "LOCKED %d", p.lock);
        else
            std::snprintf(line, sizeof(line), "LOCK RHYTHM");
        label(kLockX + kLockW * 0.5f, kLockY + kLockH * 0.5f, ALIGN_CENTER, 7.0f, 0.8f,
              locked ? theme::kBackground : theme::kText, line, true);

        // the piano roll
        const float x = kRollX, y = kRollY, w = kRollW, h = kRollH;
        const int sz = kScales[p.scale][0], top = sz * p.octs, nr = top + 1;
        const float cw = w / float(p.steps), rh = h / float(nr);
        const int m = p.rate >= 3 ? 3 : 4;
        for (int i = 0; i < p.steps; ++i)
            box(x + float(i) * cw, y, cw, h, i == step ? 0x34322f : (i / m) % 2 ? 0x201f1d : theme::kBackground);
        for (int d = 0; d < nr; d += sz)
            box(x, y + float(top - d) * rh, w, rh, 0x2d2b28, 0.7f);
        for (int i = 1; i < p.steps; ++i)
        {
            const float xx = x + float(i) * cw;
            beginPath();
            moveTo(xx, y);
            lineTo(xx, y + h);
            strokeColor(col(i % m == 0 ? 0x3a3835 : theme::kBorder, i % m == 0 ? 1.0f : 0.35f));
            strokeWidth(1.0f / uiScale());
            stroke();
        }
        // each note at the step of the cycle where it plays (Rotate); a bar that runs past the
        // cycle's end goes on at its start
        for (int i = 0; i < p.steps; ++i)
        {
            if (!fPat.on[i] || fPat.tie[i])
                continue;
            const int d = fPat.deg[i];
            const int c = cycleStep(i, p.rot, p.steps);
            const bool lit = c == step && sounding >= 0;
            const float k = fPat.acc[i] ? 1.0f : float(0.75 - 0.6 * nullriff::velShare(p, fEd) * fPat.vr[i]);
            const float bw = std::max(2.0f, cw * float(nullriff::tiedAfter(fPat, i, p.steps)) + (cw - 2.0f) * float(p.nlen));
            const float b1 = std::min(bw, float(p.steps - c) * cw - 1.0f);
            const uint32_t rgb = lit ? theme::kText : mix(0x4a4845, theme::kAccent, k);
            box(x + float(c) * cw + 1.0f, y + float(top - d) * rh + 0.5f, b1, std::max(1.5f, rh - 1.0f), rgb);
            if (bw > b1 + 1.0f)
                box(x + 1.0f, y + float(top - d) * rh + 0.5f, bw - b1 - 1.0f, std::max(1.5f, rh - 1.0f), rgb);
        }

        // Rotate's arrows
        arrow(kArrLX, false, fArrHover == 1);
        arrow(kArrRX, true, fArrHover == 2);
    }

    void arrow(float ax, bool right, bool hover)
    {
        const float cx = ax + kArrW * 0.5f, cy = kArrY + kArrH * 0.5f, d = right ? 1.0f : -1.0f;
        beginPath();
        moveTo(cx - 3.0f * d, cy - 6.0f);
        lineTo(cx + 4.0f * d, cy);
        lineTo(cx - 3.0f * d, cy + 6.0f);
        closePath();
        fillColor(col(hover ? theme::kText : theme::kMuted));
        fill();
    }

    // which arrow is at design point (x, y): 1 left, 2 right, 0 none
    static int inArrow(float x, float y)
    {
        if (y < kArrY || y >= kArrY + kArrH)
            return 0;
        if (x >= kArrLX && x < kArrLX + kArrW)
            return 1;
        if (x >= kArrRX && x < kArrRX + kArrW)
            return 2;
        return 0;
    }

    // Rotate one step more (d = 1) or less (-1), back to 0 after a whole cycle (rf_rot_by)
    int rotBy(int d) const
    {
        const nullriff::Params p = params();
        int v = p.rot + d;
        if (std::abs(v) >= p.steps)
            v = 0;
        return std::max(-31, std::min(31, v));
    }

    void formatValue(uint32_t param, float v, char* buf, size_t n) override
    {
        const int i = int(std::lround(v));
        if (param == 6)
            std::snprintf(buf, n, "%d OCT", i);
        else if ((param == 8 || param == 12) && i <= 0)
            std::snprintf(buf, n, "OFF");
        else if (param == 18)
            std::snprintf(buf, n, i == 0 ? "OFF" : "%+d", i);
        else if (param == 20)
            std::snprintf(buf, n, "%s%d", kNoteNames[((i % 12) + 12) % 12], i / 12 - 2); // as riff_gfx.jsfx
        else if (param == 21)
            std::snprintf(buf, n, "CH %d", i);
        else
            NullKnobsUI::formatValue(param, v, buf, n);
    }

    bool inLock(float x, float y) const
    {
        return x >= kLockX && x < kLockX + kLockW && y >= kLockY && y < kLockY + kLockH;
    }

    bool inFreeze(float x, float y) const
    {
        return x >= kFrzX && x < kFrzX + kFrzW && y >= kLockY && y < kLockY + kLockH;
    }

    // ---- editing (Edit, as riff_gfx.jsfx) -------------------------------------------------------

    // the edits go to the plugin (the state "pattern", saved with the project)
    void sendEdits()
    {
        setState("pattern", nullriff::encodeEdits(fEd).c_str());
        repaint();
    }

    void stateChanged(const char* key, const char* value) override
    {
        if (std::strcmp(key, "pattern") != 0)
            return;
        nullriff::Edits e;
        if (value[0] != '\0' && !nullriff::decodeEdits(value, e))
            return;
        fEd = e;
        repaint();
    }

    // the pattern shown becomes the edited one, as it sounds, and Edit goes On
    void freeze()
    {
        const nullriff::Params p = params();
        nullriff::Pattern o;
        shown(p, o);
        for (int i = 0; i < nullriff::kMaxSteps; ++i)
        {
            fEd.on[i] = o.on[i];
            fEd.deg[i] = o.deg[i];
            fEd.vel[i] = std::max(0, std::min(1000, int(std::floor(p.vrng * o.vr[i] * 1000.0 + 0.5))));
            fEd.acc[i] = o.acc[i];
            fEd.tie[i] = o.tie[i];
        }
        fEd.has = true;
        if (iv(17) == 0)
            setGesture(17, 1.0f);
    }

    // before a change: keep the edits for undo, and start from the pattern shown
    void beginEdit()
    {
        fUndo = fEd;
        fUndoEdit = iv(17);
        fUndoOk = true;
        if (!(iv(17) != 0 && fEd.has))
            freeze();
    }

    // Ctrl+Z: back to the edits before the last change (again: forward)
    void undo()
    {
        if (!fUndoOk)
            return;
        std::swap(fEd, fUndo);
        const int e = iv(17);
        if (fUndoEdit != e)
            setGesture(17, float(fUndoEdit));
        fUndoEdit = e;
        sendEdits();
    }

    int headOf(int i) const
    {
        while (i > 0 && fEd.tie[i])
            --i;
        return i;
    }

    // the steps tied to step h end at step j (j = h: none)
    void tieTo(int h, int j)
    {
        for (int k = h + 1; k < nullriff::kMaxSteps && fEd.tie[k]; ++k)
            fEd.tie[k] = fEd.on[k] = 0;
        for (int k = h + 1; k <= j && k < nullriff::kMaxSteps; ++k)
        {
            fEd.tie[k] = 1;
            fEd.on[k] = 0;
        }
    }

    // the roll's column (cp, a step of the cycle), the step of the pattern shown there (col,
    // Rotate) and the degree at design point (x, y)
    void cell(float x, float y, int& cp, int& col, int& deg) const
    {
        const nullriff::Params p = params();
        const int top = nullriff::kScales[p.scale][0] * p.octs;
        const float cw = kRollW / float(p.steps), rh = kRollH / float(top + 1);
        cp = std::max(0, std::min(p.steps - 1, int(std::floor((x - kRollX) / cw))));
        col = nullriff::patternStep(cp, p.rot, p.steps);
        deg = std::max(0, std::min(top, top - int(std::floor((y - kRollY) / rh))));
    }

    bool inRoll(float x, float y) const
    {
        return x >= kRollX && x < kRollX + kRollW && y >= kRollY && y < kRollY + kRollH;
    }

    // the Rhythm Lock switch: lock the current seed's rhythm, or unlock; the Freeze switch; the
    // piano roll: a click on a note grabs it (Shift: accent; Alt: velocity), a click elsewhere puts
    // a note there, a drag moves it up or down the scale or ties it over the steps to the right,
    // a right click deletes the note and its ties
    bool onMouse(const MouseEvent& ev) override
    {
        const float s = uiScale();
        const float x = float(ev.pos.getX()) / s, y = float(ev.pos.getY()) / s;
        if (!ev.press && ev.button == kMouseButtonLeft)
            fDrag = false;
        if (!presetOpen() && ev.press && ev.button == kMouseButtonLeft && inLock(x, y))
        {
            setGesture(8, iv(8) > 0 ? 0.0f : float(iv(2)));
            return true;
        }
        if (!presetOpen() && ev.press && ev.button == kMouseButtonLeft && inArrow(x, y) != 0)
        {
            setGesture(18, float(rotBy(inArrow(x, y) == 1 ? -1 : 1)));
            return true;
        }
        if (!presetOpen() && ev.press && ev.button == kMouseButtonLeft && inFreeze(x, y))
        {
            fUndo = fEd;
            fUndoEdit = iv(17);
            fUndoOk = true;
            if (iv(17) != 0 && fEd.has)
                fEd.has = false;
            else
                freeze();
            sendEdits();
            return true;
        }
        if (!presetOpen() && ev.press && inRoll(x, y) && (ev.button == kMouseButtonLeft || ev.button == kMouseButtonRight))
        {
            int cp, col, deg;
            cell(x, y, cp, col, deg);
            const nullriff::Params p = params();
            const int top = nullriff::kScales[p.scale][0] * p.octs;
            beginEdit();
            const int hh = headOf(col);
            if (ev.button == kMouseButtonRight)
            {
                fEd.on[hh] = fEd.tie[hh] = 0;
                tieTo(hh, hh);
            }
            else
            {
                if (fEd.on[hh] && std::min(top, fEd.deg[hh]) == deg)
                    fI = hh;
                else
                {
                    fEd.tie[col] = 0;
                    fEd.on[col] = 1;
                    fEd.deg[col] = deg;
                    fI = col;
                }
                if (ev.mod & kModifierShift)
                    fEd.acc[fI] = !fEd.acc[fI];
                else
                {
                    fDrag = true;
                    fMode = (ev.mod & kModifierAlt) ? 3 : 0;
                    fX0 = x;
                    fY0 = y;
                    fV0 = fEd.vel[fI];
                }
            }
            sendEdits();
            return true;
        }
        return NullKnobsUI::onMouse(ev);
    }

    bool onMotion(const MotionEvent& ev) override
    {
        const float s = uiScale();
        const float x = float(ev.pos.getX()) / s, y = float(ev.pos.getY()) / s;
        const bool h = inLock(x, y), hf = inFreeze(x, y);
        const int ha = inArrow(x, y);
        if (h != fLockHover || hf != fFrzHover || ha != fArrHover)
        {
            fLockHover = h;
            fFrzHover = hf;
            fArrHover = ha;
            repaint();
        }
        if (fDrag)
        {
            int cp, col, deg;
            cell(x, y, cp, col, deg);
            const float dx = x - fX0, dy = y - fY0;
            if (fMode == 0 && std::max(std::fabs(dx), std::fabs(dy)) > 4.0f)
                fMode = std::fabs(dx) > std::fabs(dy) ? 2 : 1;
            if (fMode == 1 && fEd.deg[fI] != deg)
            {
                fEd.deg[fI] = deg;
                sendEdits();
            }
            else if (fMode == 2)
            {
                int v = fI;
                while (v + 1 < nullriff::kMaxSteps && fEd.tie[v + 1])
                    ++v;
                // the tie runs right from the note, in the steps shown (Rotate), up to the pattern's end
                const nullriff::Params p = params();
                const int k = std::min(p.steps - 1, fI + std::max(0, cp - nullriff::cycleStep(fI, p.rot, p.steps)));
                if (v != k)
                {
                    tieTo(fI, k);
                    sendEdits();
                }
            }
            else if (fMode == 3)
            {
                const int v = std::max(0, std::min(1000, int(std::floor(double(fV0) + double(dy) * 10.0 + 0.5))));
                if (v != fEd.vel[fI])
                {
                    fEd.vel[fI] = v;
                    sendEdits();
                }
            }
            return true;
        }
        return NullKnobsUI::onMotion(ev);
    }

    bool onKeyboard(const KeyboardEvent& ev) override
    {
        if (ev.press && (ev.mod & kModifierControl) && (ev.key == 'z' || ev.key == 'Z' || ev.key == 26))
        {
            undo();
            return true;
        }
        return NullKnobsUI::onKeyboard(ev);
    }

private:
    nullriff::Pattern fPat;
    nullriff::Edits fEd, fUndo;
    int fUndoEdit = 0;
    bool fUndoOk = false;
    bool fLockHover = false, fFrzHover = false;
    int fArrHover = 0;
    bool fDrag = false;
    int fMode = 0, fI = 0, fV0 = 0;
    float fX0 = 0.0f, fY0 = 0.0f;
};

UI* createUI()
{
    return new UIRiff();
}

END_NAMESPACE_DISTRHO
