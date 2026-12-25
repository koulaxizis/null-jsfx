/*
 * NULL JSFX - Looper (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "NullUI.hpp"
#include "LooperPlugin.hpp"

START_NAMESPACE_DISTRHO

// two rows, as in looper_gfx.jsfx
static const NullKnobsUI::Control kControls[] = {
    { 0, NullKnobsUI::kSelect, "MODE", 0, -1, false },
    { 1, NullKnobsUI::kSelect, "LENGTH", 0, -1, false },
    { 2, NullKnobsUI::kKnob, "FEEDBACK", 0, -1, false },
    { 3, NullKnobsUI::kKnob, "LOOP LEVEL", 0, -1, false },
    { 4, NullKnobsUI::kKnob, "DRY LEVEL", 0, -1, false },
    { 5, NullKnobsUI::kSelect, "REVERSE", 1, -1, false },
    { 6, NullKnobsUI::kSelect, "SPEED", 1, -1, false },
    { 7, NullKnobsUI::kKnob, "FADE", 1, -1, false },
    { 8, NullKnobsUI::kSelect, "MIDI", 1, -1, false },
};

class UILooper : public NullKnobsUI
{
public:
    UILooper()
        : NullKnobsUI({ "LOOPER", "ADVANCED", 480, 120, nullptr, 2, nulllooper::kUiSliders, nulllooper::kNumSliders,
                        kControls, sizeof(kControls) / sizeof(kControls[0]), true }) {}

protected:
    const nulllooper::Looper* looper() const
    {
#if DISTRHO_PLUGIN_WANT_DIRECT_ACCESS
        auto* p = static_cast<Plugin*>(getPluginInstancePointer());
        return p ? &static_cast<LooperBase*>(p)->dsp : nullptr;
#else
        return nullptr;
#endif
    }

    void formatValue(uint32_t param, float v, char* buf, size_t n) override
    {
        if (param == 3 || param == 4)
        {
            if (param == 4 && v <= -60.0f)
                std::snprintf(buf, n, "OFF");
            else
                std::snprintf(buf, n, "%.1f dB", double(v));
        }
        else
            NullKnobsUI::formatValue(param, v, buf, n);
    }

    // as in looper_gfx.jsfx: the loop's waveform, the playhead, the state and the length
    void drawDisplay() override
    {
        setPlot(fVX + 8.0f, fVY + 16.0f, fVW - 16.0f, fVH - 30.0f);
        grid(4, 2, true);
        const nulllooper::Looper* lp = looper();
        if (!lp)
            return;
        const int st = lp->state();
        const bool fixed = lp->fixedLength();
        const int n = st == 1 && !fixed ? lp->recorded() : lp->length();
        const bool rev = lp->reversed();
        const double spd = lp->speed();
        const char* s = n <= 0 && st != 1 ? "EMPTY"
                      : st == 1 ? "RECORDING"
                      : st == 2 ? (rev || spd != 1 ? "PLAYING" : "OVERDUB")
                      : st == 3 ? "PLAYING" : "STOPPED";
        label(fPX, fPY - 11.0f, ALIGN_LEFT, 8.0f, 0.0f, theme::kText, s, true);
        char buf[48];
        const double sr = lp->sampleRate();
        const double bars = lp->bars();
        if (fixed && bars > 0)
            std::snprintf(buf, sizeof(buf), "%d BAR%s  %.2f s", int(bars), bars == 1 ? "" : "S", n / sr);
        else
            std::snprintf(buf, sizeof(buf), "%.2f s", n / sr);
        label(fPX + fPW, fPY - 11.0f, ALIGN_RIGHT, 8.0f, 0.0f, theme::kMuted, buf);
        if (n <= 0)
            return;

        // a peak per column from 8 samples across it
        const int w = std::max(1, int(std::floor(fPW)));
        beginPath();
        for (int c = 0; c < w; ++c)
        {
            const int a = int(std::floor(double(c) * n / w));
            const int b = std::max(a + 1, int(std::floor(double(c + 1) * n / w)));
            const float h = std::max(0.5f, float(std::min(1.0, lp->peak(a, b))) * fPH * 0.5f);
            moveTo(fPX + c + 0.5f, fPY + fPH * 0.5f - h);
            lineTo(fPX + c + 0.5f, fPY + fPH * 0.5f + h);
        }
        strokeColor(col(theme::kAccent, 0.75f));
        strokeWidth(1.0f);
        stroke();

        // the playhead (reversed playback runs from the end)
        if (st > 0)
        {
            const double pos = lp->position();
            double x = (st == 2 && (rev || spd != 1)) || st == 3 ? (rev ? lp->length() - 1 - pos : pos) : pos;
            if (x < 0)
                x += n;
            const float px = std::floor(fPX + fPW * float(std::min(1.0, x / n))) + 0.5f;
            beginPath();
            moveTo(px, fPY);
            lineTo(px, fPY + fPH);
            strokeColor(col(theme::kText, 0.9f));
            strokeWidth(1.0f);
            stroke();
        }
    }
};

UI* createUI()
{
    return new UILooper();
}

END_NAMESPACE_DISTRHO
