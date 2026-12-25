/*
 * NULL JSFX - Foley (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "NullUI.hpp"
#include "FoleyDSP.hpp"
#include "FoleySliders.hpp"

START_NAMESPACE_DISTRHO

// as foley_gfx.jsfx: two rows, no tabs
static const NullKnobsUI::Control kControls[] = {
    { 0, NullKnobsUI::kSelect, "SOUND", 0, -1, false },
    { 1, NullKnobsUI::kSelect, "PLAY", 0, -1, false },
    { 2, NullKnobsUI::kKnob, "INTENSITY", 0, -1, false },
    { 3, NullKnobsUI::kKnob, "VARIATION", 0, -1, false },
    { 4, NullKnobsUI::kKnob, "WHOOSH LENGTH", 0, -1, false, true },
    { 5, NullKnobsUI::kKnob, "DISTANCE", 0, -1, false },
    { 6, NullKnobsUI::kKnob, "WIDTH", 1, -1, false },
    { 7, NullKnobsUI::kKnob, "TONE", 1, -1, true },
    { 8, NullKnobsUI::kSelect, "MOD WHEEL", 1, -1, false },
    { 9, NullKnobsUI::kKnob, "SEED", 1, -1, false },
    { 10, NullKnobsUI::kKnob, "VELOCITY", 1, -1, false },
    { 11, NullKnobsUI::kKnob, "VOLUME", 1, -1, true },
};

class UIFoley : public NullKnobsUI
{
public:
    UIFoley()
        : NullKnobsUI({ "FOLEY", "INSTRUMENTS", 560, 150, nullptr, 2, nullfoley::kUiSliders,
                        nullfoley::kNumParams, kControls, sizeof(kControls) / sizeof(kControls[0]), true }) {}

protected:
    // the sound, how it plays and its intensity on the left; the output level of the last
    // seconds on the right, left up and right down (dB, -60..0), as in foley_gfx.jsfx
    void drawDisplay() override
    {
        nulljsfx::Taps* t = taps();
        static const char* const kS[] = { "WIND", "RAIN", "FIRE", "STREAM", "WHOOSH", "TYPEWRITER" };
        const int snd = std::max(0, std::min(5, int(std::lround(value(0)))));
        const bool notes = std::lround(value(1)) == 1;
        const bool mw = t && t->aux[0].load(std::memory_order_relaxed) > 0.5f;
        const float ie = t ? t->extra.load(std::memory_order_relaxed) : 0.0f;
        const float x0 = fVX + 4.0f;
        label(x0, fVY + 8.0f, ALIGN_LEFT, 7.5f, 1.0f, theme::kMuted, "SOUND", true);
        label(x0, fVY + 22.0f, ALIGN_LEFT, 7.5f, 1.0f, theme::kAccent, kS[snd], true);
        label(x0, fVY + 40.0f, ALIGN_LEFT, 7.5f, 1.0f, theme::kMuted, notes ? "PLAYS FROM MIDI NOTES" : "PLAYS BY ITSELF", true);
        label(x0, fVY + 64.0f, ALIGN_LEFT, 7.5f, 1.0f, theme::kMuted, mw ? "INTENSITY (MOD WHEEL)" : "INTENSITY", true);
        beginPath();
        rect(x0, fVY + 74.0f, 120.0f, 6.0f);
        fillColor(col(theme::kBorder));
        fill();
        beginPath();
        rect(x0, fVY + 74.0f, 120.0f * std::min(1.0f, std::max(0.0f, ie)), 6.0f);
        fillColor(col(theme::kAccent));
        fill();
        const float out = t ? t->outLevel.load(std::memory_order_relaxed) : 0.0f;
        meter(x0, fVY + fVH - 10.0f, 120.0f, 8.0f, "OUT", nulljsfx::toDb(out), -140.0f, -60.0f);

        const float hx = fVX + 150.0f, hw = fVW - 150.0f, hy = fVY, hh = fVH, mid = hy + hh / 2.0f;
        beginPath();
        rect(hx, mid, hw, 1.0f / uiScale());
        fillColor(col(theme::kBorder));
        fill();
        if (!t)
            return;
        // one column per pixel, the newest on the right
        const float s = uiScale();
        const uint32_t len = nulljsfx::Taps::kScopeLen, pos = t->scopePos.load(std::memory_order_acquire);
        const int n = int(std::floor(hw * s));
        beginPath();
        for (int i = 0; i < n; ++i)
        {
            const uint32_t k = uint32_t((int64_t(pos) - n + i + int64_t(len) * 4) % int64_t(len));
            const float a = std::max(0.0f, std::min(1.0f, (nulljsfx::toDb(t->scopeL[k]) + 60.0f) / 60.0f));
            const float b = std::max(0.0f, std::min(1.0f, (nulljsfx::toDb(t->scopeR[k]) + 60.0f) / 60.0f));
            const float x = hx + (float(i) + 0.5f) / s;
            moveTo(x, mid - a * hh / 2.0f);
            lineTo(x, mid + b * hh / 2.0f);
        }
        strokeColor(col(theme::kAccent, 0.8f));
        strokeWidth(1.0f / s);
        stroke();
    }

    void formatValue(uint32_t param, float v, char* buf, size_t n) override
    {
        const double x = nullfoley::sliderValue(param, v);
        switch (param)
        {
        case 9: std::snprintf(buf, n, "%d", int(x)); break;
        case 4: std::snprintf(buf, n, "%d ms", int(x)); break;
        case 7: std::snprintf(buf, n, "%+d%%", int(x)); break;
        case 11: std::snprintf(buf, n, "%+.1f dB", x); break;
        case 2: case 3: case 5: case 6: case 10: std::snprintf(buf, n, "%d%%", int(x)); break;
        default: NullKnobsUI::formatValue(param, v, buf, n);
        }
    }
};

UI* createUI()
{
    return new UIFoley();
}

END_NAMESPACE_DISTRHO
