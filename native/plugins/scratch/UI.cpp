/*
 * NULL JSFX - Scratch (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "NullUI.hpp"
#include "ScratchDSP.hpp"
#include "ScratchSliders.hpp"

START_NAMESPACE_DISTRHO

// two rows, as in scratch_gfx.jsfx
static const NullKnobsUI::Control kControls[] = {
    { 0, NullKnobsUI::kSelect, "HOLD", 0, -1, false },
    { 1, NullKnobsUI::kKnob, "POSITION", 0, -1, false },
    { 2, NullKnobsUI::kKnob, "LENGTH", 0, -1, false },
    { 3, NullKnobsUI::kKnob, "INERTIA", 0, -1, false, true },
    { 4, NullKnobsUI::kSelect, "ACTION", 0, -1, false },
    { 5, NullKnobsUI::kKnob, "SPIN SPEED", 0, -1, false },
    { 6, NullKnobsUI::kKnob, "SPIN TIME", 1, -1, false },
    { 7, NullKnobsUI::kKnob, "RETURN", 1, -1, false },
    { 8, NullKnobsUI::kSelect, "MIDI", 1, -1, false },
};

class UIScratch : public NullKnobsUI
{
public:
    UIScratch()
        : NullKnobsUI({ "SCRATCH", "ADVANCED", 480, 120, nullptr, 2, nullscratch::kUiSliders, nullscratch::kNumSliders,
                        kControls, sizeof(kControls) / sizeof(kControls[0]), true }) {}

protected:
    // The JSFX sets Action back to Idle at the end; the plugin cannot, so the interface does it
    // once it has seen the plugin's latch set and then cleared (as Tape Stop).
    void uiIdle() override
    {
        if (nulljsfx::Taps* t = taps())
        {
            const bool latched = t->gr.load(std::memory_order_relaxed) >= 0.5f;
            if (latched)
                fSeenLatch = true;
            else if (fSeenLatch)
            {
                fSeenLatch = false;
                if (value(4) >= 0.5f)
                {
                    editParameter(4, true);
                    setParameterValue(4, 0.0f);
                    editParameter(4, false);
                    parameterChanged(4, 0.0f);
                }
            }
        }
        NullKnobsUI::uiIdle();
    }

    void formatValue(uint32_t param, float v, char* buf, size_t n) override
    {
        const double x = nullscratch::sliderValue(param, v);
        switch (param)
        {
        case 1: std::snprintf(buf, n, "%.1f %%", x); break;
        case 2: std::snprintf(buf, n, "%.2f s", x); break;
        case 3: case 6: case 7: std::snprintf(buf, n, "%d ms", int(x)); break;
        case 5: std::snprintf(buf, n, "%.1fx", x); break;
        default: NullKnobsUI::formatValue(param, v, buf, n);
        }
    }

    // as in scratch_gfx.jsfx: the platter, its speed and the record under the hand
    void drawDisplay() override
    {
        nulljsfx::Taps* t = taps();
        const int st = t ? int(t->aux[0].load(std::memory_order_relaxed) + 0.5f) : 0;
        const int ph = t ? int(t->aux[1].load(std::memory_order_relaxed) + 0.5f) : 0;
        const float act = t ? t->aux[2].load(std::memory_order_relaxed) : 0.0f;
        const float turn = t ? t->aux[3].load(std::memory_order_relaxed) : 0.0f;
        const float speed = t ? t->extra.load(std::memory_order_relaxed) : 1.0f;

        const float r = fVH / 2.0f - 6.0f;
        const float cx = fVX + 14.0f + r, cy = fVY + fVH / 2.0f;
        auto ring = [&](float rr, uint32_t c, float a, bool filled) {
            beginPath();
            circle(cx, cy, rr);
            if (filled) { fillColor(col(c, a)); fill(); }
            else { strokeColor(col(c, a)); strokeWidth(1.0f); stroke(); }
        };
        ring(r, theme::kMuted, 0.5f, false);
        ring(r * 0.72f, theme::kMuted, 0.25f, false);
        ring(r * 0.86f, theme::kMuted, 0.25f, false);
        ring(r * 0.36f, theme::kAccent, 0.35f, true);
        const float an = turn * 2.0f * 3.14159265f;
        beginPath();
        moveTo(cx, cy);
        lineTo(cx + std::sin(an) * r * 0.95f, cy - std::cos(an) * r * 0.95f);
        strokeColor(col(theme::kText, 0.9f));
        strokeWidth(1.0f);
        stroke();
        ring(2.0f, theme::kText, 1.0f, true);

        const float x = cx + r + 26.0f;
        const char* what = st == 1 ? "HAND ON THE RECORD" : st == 2 ? (ph == 0 ? (act > 1.5f ? "BRAKE" : "BACKSPIN") : "MOTOR") : "LIVE";
        label(x, fVY + 10.0f, ALIGN_LEFT, 8.0f, 0.0f, theme::kMuted, what);
        char buf[48];
        std::snprintf(buf, sizeof(buf), "%+.2fx", std::fabs(speed) < 0.005f ? 0.0 : double(speed));
        label(x, fVY + 30.0f, ALIGN_LEFT, 20.0f, 0.0f, theme::kText, buf, true);
        label(x, fVY + 48.0f, ALIGN_LEFT, 8.0f, 0.0f, theme::kMuted, "SPEED");

        setPlot(x, fVY + 62.0f, fVX + fVW - 12.0f - x, 18.0f);
        beginPath();
        rect(fPX + 0.5f, fPY + 0.5f, fPW - 1.0f, fPH - 1.0f);
        strokeColor(col(theme::kMuted, 0.25f));
        strokeWidth(1.0f);
        stroke();
        if (st == 1 && t)
        {
            const float tx = fPX + fPW * t->aux[4].load(std::memory_order_relaxed);
            const float px = fPX + fPW * t->aux[5].load(std::memory_order_relaxed);
            beginPath();
            moveTo(std::floor(tx) + 0.5f, fPY);
            lineTo(std::floor(tx) + 0.5f, fPY + fPH);
            strokeColor(col(theme::kAccent, 0.9f));
            strokeWidth(1.0f);
            stroke();
            beginPath();
            circle(px, fPY + fPH / 2.0f, 3.0f);
            fillColor(col(theme::kText, 1.0f));
            fill();
            std::snprintf(buf, sizeof(buf), "%.2f s", double(t->aux[7].load(std::memory_order_relaxed)));
            label(fPX, fPY + fPH + 8.0f, ALIGN_LEFT, 8.0f, 0.0f, theme::kMuted, buf);
            label(fPX + fPW, fPY + fPH + 8.0f, ALIGN_RIGHT, 8.0f, 0.0f, theme::kMuted, "HOLD");
        }
        else
        {
            const float b = t ? t->aux[6].load(std::memory_order_relaxed) : 0.0f;
            const float k = std::fmin(1.0f, b / 16.0f);
            beginPath();
            rect(fPX + fPW * (1.0f - k), fPY + 1.0f, fPW * k, fPH - 2.0f);
            fillColor(col(theme::kAccent, 0.5f));
            fill();
            std::snprintf(buf, sizeof(buf), "%.2f s behind live", double(b));
            label(fPX, fPY + fPH + 8.0f, ALIGN_LEFT, 8.0f, 0.0f, theme::kMuted, buf);
            label(fPX + fPW, fPY + fPH + 8.0f, ALIGN_RIGHT, 8.0f, 0.0f, theme::kMuted, "16 s");
        }
    }

private:
    bool fSeenLatch = false;
};

UI* createUI()
{
    return new UIScratch();
}

END_NAMESPACE_DISTRHO
