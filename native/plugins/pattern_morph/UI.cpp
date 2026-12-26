/*
 * NULL JSFX - Pattern Morph (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * As pattern_morph_gfx.jsfx: the two patterns, a column per step, the pattern each step plays
 * at this Morph lit (accent) and the step that plays outlined; while capturing, the row being
 * captured shows what came in so far. After a capture or Built-in, Capture goes back to Off, as
 * the JSFX sets its slider back.
 */

#include "NullUI.hpp"
#include "PatternMorphSliders.hpp"

START_NAMESPACE_DISTRHO

static const NullKnobsUI::Control kControls[] = {
    { 0, NullKnobsUI::kKnob, "MORPH", 0, -1, false },
    { 1, NullKnobsUI::kKnob, "SEED", 0, -1, false },
    { 2, NullKnobsUI::kSelect, "CAPTURE", 0, -1, false },
    { 3, NullKnobsUI::kKnob, "LENGTH", 0, -1, false },
    { 4, NullKnobsUI::kSelect, "RATE", 1, -1, false },
    { 5, NullKnobsUI::kKnob, "GATE", 1, -1, false },
    { 6, NullKnobsUI::kSelect, "THRU", 1, -1, false },
    { 7, NullKnobsUI::kSelect, "RUN", 1, -1, false },
};

class UIPatternMorph : public NullKnobsUI
{
public:
    UIPatternMorph()
        : NullKnobsUI({ "PATTERN MORPH", "MIDI", 480, 130, nullptr, 2, nullpm::kUiSliders, nullpm::kNumSliders,
                        kControls, sizeof(kControls) / sizeof(kControls[0]), true }) {}

protected:
    PatternMorphPluginBase* view() const { return static_cast<PatternMorphPluginBase*>(getPluginInstancePointer()); }

    // a finished capture or Built-in: Capture back to Off
    void uiIdle() override
    {
        if (PatternMorphPluginBase* p = view())
        {
            const uint32_t d = p->done.load(std::memory_order_acquire);
            if (d != fDone)
            {
                fDone = d;
                if (value(nullpm::kCaptureParam) >= 0.5f && p->capState.load(std::memory_order_relaxed) == 0)
                {
                    editParameter(nullpm::kCaptureParam, true);
                    setParameterValue(nullpm::kCaptureParam, 0.0f);
                    editParameter(nullpm::kCaptureParam, false);
                    parameterChanged(nullpm::kCaptureParam, 0.0f);
                }
            }
        }
        NullKnobsUI::uiIdle();
    }

    void formatValue(uint32_t param, float v, char* buf, size_t n) override
    {
        const double x = nullpm::sliderValue(param, v);
        switch (param)
        {
        case 0: case 5: std::snprintf(buf, n, "%d%%", int(x)); break;
        case 1: case 3: std::snprintf(buf, n, "%d", int(x)); break;
        default: NullKnobsUI::formatValue(param, v, buf, n); break;
        }
    }

    void drawDisplay() override
    {
        PatternMorphPluginBase* p = view();
        const int steps = int(nullpm::sliderValue(3, value(3)));
        const double morph = nullpm::sliderValue(0, value(0)) / 100;
        const double seed = nullpm::sliderValue(1, value(1));
        if (seed != fSeed)
        {
            fSeed = seed;
            nullpm::ranks(seed, fRk);
        }
        const int capSt = p ? p->capState.load(std::memory_order_relaxed) : 0;
        const int capTg = p ? p->capTarget.load(std::memory_order_relaxed) : 1;
        const bool run = p && p->running.load(std::memory_order_relaxed);
        const int cur = p ? p->curStep.load(std::memory_order_relaxed) : -1;

        char buf[96];
        int na = 0, nb = 0;
        if (p)
            for (int i = 0; i < steps; ++i)
            {
                na += int(p->counts[0][i]);
                nb += int(p->counts[1][i]);
            }
        std::snprintf(buf, sizeof(buf), "A %d NOTES, B %d NOTES, %d%% B", na, nb, int(nullpm::sliderValue(0, value(0))));
        label(28.0f, 71.0f, ALIGN_LEFT, 7.0f, 1.0f, theme::kMuted, buf, true);
        if (capSt == 1)
            std::snprintf(buf, sizeof(buf), "CAPTURE %s: WAITING FOR STEP 1", capTg == 2 ? "B" : "A");
        else if (capSt == 2)
            std::snprintf(buf, sizeof(buf), "CAPTURE %s: STEP %d OF %d", capTg == 2 ? "B" : "A",
                          std::min(steps, std::max(1, (p ? p->capStep.load(std::memory_order_relaxed) : 0) + 1)), steps);
        else if (run && cur >= 0)
            std::snprintf(buf, sizeof(buf), "STEP %d OF %d", cur + 1, steps);
        else
            std::snprintf(buf, sizeof(buf), "%s", nullpm::sliderValue(7, value(7)) >= 0.5 ? "WAITING FOR THE TEMPO" : "STOPPED");
        label(452.0f, 71.0f, ALIGN_RIGHT, 7.0f, 1.0f, theme::kMuted, buf, true);

        const float x0 = 44.0f, w = 408.0f, cw = w / float(steps);
        label(32.0f, 103.0f, ALIGN_CENTER, 8.0f, 0.0f, theme::kMuted, "A", true);
        label(32.0f, 147.0f, ALIGN_CENTER, 8.0f, 0.0f, theme::kMuted, "B", true);
        for (int r = 0; r < 2; ++r)
        {
            const float y = r ? 128.0f : 84.0f;
            const int src = capSt == 2 && capTg == r + 1 ? 2 : r;
            for (int i = 0; i < steps; ++i)
            {
                const int c = p ? int(p->counts[src][i]) : 0;
                const bool on = (fRk[i] < morph ? 1 : 0) == r;
                const float xx = x0 + float(i) * cw + 1.0f, ww = std::fmax(1.0f, cw - 2.0f);
                box(xx, y, ww, 38.0f, theme::kBackground, 1.0f);
                if (c > 0)
                {
                    const float hh = std::fmin(38.0f, 6.0f + 8.0f * float(c));
                    const bool lit = on && capSt == 0;
                    box(xx, y + 38.0f - hh, ww, hh, lit ? theme::kAccent : theme::kMuted, lit ? 0.85f : 0.3f);
                }
                if (on && capSt == 0)
                    box(xx, y + 36.0f, ww, 2.0f, theme::kAccent, 0.9f);
                if (i == cur && run && capSt == 0 && on)
                {
                    beginPath();
                    rect(xx + 0.5f, y + 0.5f, ww - 1.0f, 37.0f);
                    strokeColor(col(theme::kText));
                    strokeWidth(1.0f);
                    stroke();
                }
            }
        }
        for (int i = 4; i < steps; i += 4)
        {
            beginPath();
            moveTo(x0 + float(i) * cw + 0.5f, 84.0f);
            lineTo(x0 + float(i) * cw + 0.5f, 166.0f);
            strokeColor(col(theme::kBorder));
            strokeWidth(1.0f);
            stroke();
        }
    }

    void box(float x, float y, float w, float h, uint32_t rgb, float alpha)
    {
        beginPath();
        rect(x, y, w, h);
        fillColor(col(rgb, alpha));
        fill();
    }

private:
    uint32_t fDone = 0;
    double fSeed = -1;
    double fRk[nullpm::kSteps] = {};
};

UI* createUI()
{
    return new UIPatternMorph();
}

END_NAMESPACE_DISTRHO
