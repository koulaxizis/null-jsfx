/*
 * NULL JSFX - Brushes (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "NullUI.hpp"
#include "BrushesDSP.hpp"
#include "BrushesSliders.hpp"

START_NAMESPACE_DISTRHO

// as brushes_gfx.jsfx: tab PLAY (two rows) and tab SOUND
static const NullKnobsUI::Control kControls[] = {
    { 0, NullKnobsUI::kSelect, "DRUM", 0, 0, false },
    { 1, NullKnobsUI::kSelect, "GROOVE", 0, 0, false },
    { 2, NullKnobsUI::kSelect, "GRID", 0, 0, false },
    { 3, NullKnobsUI::kKnob, "STEPS", 0, 0, false },
    { 4, NullKnobsUI::kKnob, "SWING", 0, 0, false },
    { 5, NullKnobsUI::kKnob, "HUMANIZE", 0, 0, false },
    { 6, NullKnobsUI::kKnob, "SEED", 1, 0, false },
    { 7, NullKnobsUI::kKnob, "TAP LEVEL", 1, 0, false },
    { 8, NullKnobsUI::kKnob, "SWIRL LEVEL", 1, 0, false },
    { 9, NullKnobsUI::kSelect, "CIRCLE", 1, 0, false },
    { 15, NullKnobsUI::kKnob, "VELOCITY", 1, 0, false },
    { 16, NullKnobsUI::kKnob, "VOLUME", 1, 0, true },
    { 10, NullKnobsUI::kKnob, "TONE", 0, 1, false },
    { 11, NullKnobsUI::kKnob, "TUNE", 0, 1, true },
    { 12, NullKnobsUI::kKnob, "DECAY", 0, 1, false },
    { 13, NullKnobsUI::kKnob, "WIDTH", 0, 1, false },
    { 14, NullKnobsUI::kKnob, "ROOM", 0, 1, false },
};

class UIBrushes : public NullKnobsUI
{
public:
    UIBrushes()
        : NullKnobsUI({ "BRUSHES", "INSTRUMENTS", 560, 170, "PLAY|SOUND", 2, nullbrushes::kUiSliders,
                        nullbrushes::kNumParams, kControls, sizeof(kControls) / sizeof(kControls[0]), true }) {}

protected:
    // the lanes (design units), as in brushes_gfx.jsfx
    float laneX() const { return fVX + 44.0f; }
    float laneW() const { return fVW - 44.0f - 132.0f; }
    static constexpr float kLaneH = 50.0f;
    float tapsY() const { return fVY + 20.0f; }
    float swirlY() const { return fVY + 82.0f; }

    // the pattern that plays, as the DSP's update() builds it from the values
    void pattern(double* pt, int& steps, int& grid) const
    {
        double v[nullbrushes::kNumParams];
        for (uint32_t i = 0; i < nullbrushes::kNumParams; ++i)
            v[i] = nullbrushes::sliderValue(i, value(i));
        const int groove = int(v[1]);
        if (groove >= 2)
        {
            const nullbrushes::Groove& g = nullbrushes::kGrooves[groove - 2];
            for (int i = 0; i < 16; ++i)
            {
                pt[i] = i < int(std::strlen(g.taps)) ? double(g.taps[i] - 48) : 0.0;
                pt[16 + i] = i < int(std::strlen(g.swirl)) ? double(g.swirl[i] - 48) : 0.0;
            }
            steps = g.steps;
            grid = g.grid;
        }
        else
        {
            for (int i = 0; i < 8; ++i)
            {
                const double d = std::pow(4.0, double(i));
                for (int k = 0; k < 4; ++k)
                    pt[8 * k + i] = double(int64_t(std::floor(v[17 + k] / d)) % 4);
            }
            steps = int(std::max(1.0, std::min(16.0, std::floor(v[3] + 0.5))));
            grid = int(v[2]);
        }
    }

    void drawDisplay() override
    {
        double pt[32];
        int steps = 16, grid = 0;
        pattern(pt, steps, grid);
        nulljsfx::Taps* t = taps();
        const int cur = t ? int(std::lround(t->extra.load(std::memory_order_relaxed))) : -1;
        const float lx = laneX(), cw = laneW() / 16.0f;
        label(fVX + 4.0f, tapsY() + kLaneH / 2.0f, ALIGN_LEFT, 7.5f, 1.0f, theme::kMuted, "TAPS", true);
        label(fVX + 4.0f, swirlY() + kLaneH / 2.0f, ALIGN_LEFT, 7.5f, 1.0f, theme::kMuted, "SWIRL", true);
        static const char* const kG[] = { "OFF: MIDI ONLY", "CUSTOM", "BALLAD", "JAZZ SWING", "BOSSA", "WALTZ", "SHUFFLE", "TRAIN", "BRUSH POP", "LAIKO SLOW" };
        const int groove = std::max(0, std::min(9, int(std::lround(value(1)))));
        char buf[96];
        std::snprintf(buf, sizeof(buf), "%s - %d STEPS - %s", kG[groove], steps, grid == 1 ? "1/8 TRIPLETS" : "1/16");
        label(lx, fVY + 8.0f, ALIGN_LEFT, 7.5f, 1.0f, theme::kMuted, buf, true);
        for (int j = 0; j < 16; ++j)
        {
            const float x = lx + float(j) * cw + 1.0f, w = cw - 2.0f;
            const bool on = j < steps;
            for (float y0 : { tapsY(), swirlY() })
            {
                beginPath();
                rect(x, y0, w, kLaneH);
                fillColor(col(j == cur ? theme::kBorder : theme::kBackground));
                fill();
            }
            float h = float(pt[j] / 3.0) * kLaneH;
            beginPath();
            rect(x, tapsY() + kLaneH - h, w, h);
            fillColor(col(theme::kAccent, !on ? 0.08f : j == cur ? 0.7f : 0.25f + 0.12f * float(pt[j])));
            fill();
            h = float(pt[16 + j] / 3.0) * kLaneH;
            beginPath();
            rect(x, swirlY() + kLaneH - h, w, h);
            fillColor(col(theme::kAccent, !on ? 0.06f : j == cur ? 0.45f : 0.18f));
            fill();
            if (j % 4 == 0)
            {
                std::snprintf(buf, sizeof(buf), "%d", j + 1);
                label(x + w / 2.0f, swirlY() + kLaneH + 8.0f, ALIGN_CENTER, 7.5f, 0.0f, theme::kMuted, buf, true);
            }
        }

        // the circle
        const float cx = fVX + fVW - 62.0f, cy = fVY + 58.0f, r = 34.0f;
        beginPath();
        circle(cx, cy, r);
        strokeColor(col(theme::kBorder));
        strokeWidth(1.0f);
        stroke();
        const float ph = t ? t->aux[0].load(std::memory_order_relaxed) : 0.0f;
        const float lv = t ? t->aux[1].load(std::memory_order_relaxed) : 0.0f;
        const float a = 2.0f * 3.14159265f * ph - 3.14159265f / 2.0f;
        beginPath();
        circle(cx + r * std::cos(a), cy + r * std::sin(a), 4.0f);
        fillColor(col(theme::kAccent, 0.25f + 0.75f * std::min(1.0f, lv)));
        fill();
        static const char* const kD[] = { "SNARE", "FLOOR TOM", "RIDE", "HI-HAT", "FRAME DRUM" };
        label(cx, cy + r + 14.0f, ALIGN_CENTER, 7.5f, 1.0f, theme::kAccent, kD[std::max(0, std::min(4, int(std::lround(value(0)))))], true);
        const int c = int(std::lround(value(9)));
        label(cx, cy + r + 28.0f, ALIGN_CENTER, 7.5f, 1.0f, theme::kMuted,
              c == 0 ? "1 TURN / BEAT" : c == 1 ? "1 TURN / 2 BEATS" : "1 TURN / BAR", true);
        const float out = t ? t->outLevel.load(std::memory_order_relaxed) : 0.0f;
        meter(cx - 56.0f, fVY + fVH - 10.0f, 112.0f, 8.0f, "OUT", nulljsfx::toDb(out), -140.0f, -60.0f);
    }

    // a click in a step: Taps steps its level, Swirl sets the level clicked; a ready groove (or
    // Off) is copied into Custom first, as bp_edit in brushes_gfx.jsfx
    bool onMouse(const MouseEvent& ev) override
    {
        if (presetMouse(ev))
            return true;
        if (ev.button == 1 && ev.press)
        {
            const float s = uiScale();
            const float x = float(ev.pos.getX()) / s, y = float(ev.pos.getY()) / s;
            double pt[32];
            int steps = 16, grid = 0;
            pattern(pt, steps, grid);
            const float lx = laneX(), cw = laneW() / 16.0f;
            for (int j = 0; j < steps; ++j)
            {
                const float x0 = lx + float(j) * cw + 1.0f;
                if (x < x0 || x >= x0 + cw - 2.0f)
                    continue;
                int lane = -1, lvl = 0;
                if (y >= tapsY() && y < tapsY() + kLaneH)
                {
                    lane = 0;
                    lvl = (int(pt[j]) + 1) % 4;
                }
                else if (y >= swirlY() && y < swirlY() + kLaneH)
                {
                    lane = 1;
                    lvl = std::max(0, std::min(3, int(std::floor((swirlY() + kLaneH - y) / kLaneH * 3.0f + 0.5f))));
                }
                if (lane < 0)
                    break;
                edit(pt, steps, grid, lane, j, lvl);
                return true;
            }
        }
        return NullKnobsUI::onMouse(ev);
    }

    void edit(const double* pt, int steps, int grid, int lane, int j, int lvl)
    {
        if (std::lround(value(1)) != 1)
        {
            for (int k = 0; k < 4; ++k)
            {
                double v = 0;
                for (int i = 0; i < 8; ++i)
                    v += pt[8 * k + i] * std::pow(4.0, double(i));
                setGesture(uint32_t(17 + k), float(v));
            }
            setGesture(2, float(grid));
            setGesture(3, float(steps));
            setGesture(1, 1.0f);
        }
        const uint32_t idx = uint32_t(17 + 2 * lane + (j >= 8 ? 1 : 0));
        const double d = std::pow(4.0, double(j % 8));
        const double old = std::round(double(value(idx)));
        const double cur = double(int64_t(std::floor(old / d)) % 4);
        setGesture(idx, float(old + (lvl - cur) * d));
    }

    void formatValue(uint32_t param, float v, char* buf, size_t n) override
    {
        const double x = nullbrushes::sliderValue(param, v);
        switch (param)
        {
        case 3: case 6: std::snprintf(buf, n, "%d", int(x)); break;
        case 11: std::snprintf(buf, n, "%+.1f st", x); break;
        case 16: std::snprintf(buf, n, "%+.1f dB", x); break;
        case 4: case 5: case 7: case 8: case 10: case 12: case 13: case 14: case 15:
            std::snprintf(buf, n, "%d%%", int(x)); break;
        default: NullKnobsUI::formatValue(param, v, buf, n);
        }
    }
};

UI* createUI()
{
    return new UIBrushes();
}

END_NAMESPACE_DISTRHO
