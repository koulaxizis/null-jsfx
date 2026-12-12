/*
 * NULL JSFX - Assisted Width (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "NullUI.hpp"
#include "AssistedRefUI.hpp"
#include "AssistedWidthDSP.hpp"
#include "AssistedWidthSliders.hpp"

START_NAMESPACE_DISTRHO

// (4.3) the REF FILE cell (control 14) is drawn over its placeholder by NullAssistedUI
static constexpr uint32_t kRefFileCell = 14, kRefFromParam = 25;

static const NullKnobsUI::Control kControls[] = {
    { 0, NullKnobsUI::kSelect, "LEARN", 0, -1, false },
    { 1, NullKnobsUI::kSelect, "SOURCE", 0, -1, false },
    { 19, NullKnobsUI::kSelect, "DETAIL", 0, -1, false },
    { 13, NullKnobsUI::kSelect, "AUTO", 0, -1, false },
    { 2, NullKnobsUI::kSelect, "TARGET", 0, -1, false },
    { 18, NullKnobsUI::kSelect, "EXTRA", 0, -1, false },
    { 3, NullKnobsUI::kKnob, "AMOUNT", 1, -1, false },
    { 4, NullKnobsUI::kKnob, "WIDTH", 1, -1, true },
    { 5, NullKnobsUI::kKnob, "MONO", 1, -1, true },
    { 6, NullKnobsUI::kSelect, "LISTEN", 1, -1, false },
    { 7, NullKnobsUI::kKnob, "OUTPUT", 1, -1, true },
    { 20, NullKnobsUI::kSelect, "LEARN REF", 2, -1, false },
    { 21, NullKnobsUI::kSelect, "USE REF", 2, -1, false },
    { 25, NullKnobsUI::kSelect, "REF FROM", 2, -1, false }, // 4.3
    { 0, NullKnobsUI::kSelect, "REF FILE", 2, -1, false }, // 4.3: drawn over (AssistedRefUI.hpp)
};

class UIAssistedWidth : public NullAssistedUI
{
public:
    UIAssistedWidth()
        : NullAssistedUI({ "ASSISTED WIDTH", "ASSISTED", 480, 140, nullptr, 3, nullassistedwidth::kSliders,
                        nullassistedwidth::kNumSliders, kControls, sizeof(kControls) / sizeof(kControls[0]), true }, kRefFileCell, kRefFromParam) {}

protected:
    // When Learn finishes, the plugin moves Learn and the Learned sliders itself (as the JSFX
    // writes them in its code). The host does not know yet: tell it.
    void uiIdle() override
    {
#if DISTRHO_PLUGIN_WANT_DIRECT_ACCESS
        if (nulljsfx::Taps* t = taps())
        {
            const float gen = t->aux[1].load(std::memory_order_acquire);
            if (gen != fGen)
            {
                fGen = gen;
                auto* p = static_cast<NullMultiPlugin*>(getPluginInstancePointer());
                for (uint32_t i = 0; p && i < nullassistedwidth::kNumSliders; ++i)
                {
                    if (i > 1 && i < 8) // Learn, Source (Auto Source) and the Learned sliders
                        continue;
                    const float v = p->value(i);
                    if (v != value(i))
                    {
                        editParameter(i, true);
                        setParameterValue(i, v);
                        editParameter(i, false);
                        parameterChanged(i, v);
                    }
                }
            }
        }
#endif
        NullKnobsUI::uiIdle();
    }

    // as in assisted_width_gfx.jsfx: each band's side-to-mid ratio as Learn heard it and after
    // the width, Learn's progress or the settings it chose
    void drawDisplay() override
    {
        double sr = getSampleRate();
        if (!(sr > 0.0))
            sr = 48000.0;
        for (uint32_t i = 0; i < nullassistedwidth::kNumSliders; ++i)
            fDsp.s[i] = nullassistedwidth::sliderValue(i, value(i));
        fDsp.setSampleRate(sr);
        nulljsfx::Taps* t = taps();
        const bool learned = fDsp.s[8] >= 0.5;

        setPlot(64.0f, 66.0f, 112.0f, 112.0f);
        grid(1, 4, false);
        char buf[96];
        for (int i = 0; i < 3; ++i)
        {
            std::snprintf(buf, sizeof(buf), "%d", -20 * i);
            label(fPX - 6.0f, fPY + fPH * float(i) / 2.0f, ALIGN_RIGHT, 8.0f, 0.0f, theme::kMuted, buf);
        }
        if (learned)
        {
            for (int b = 0; b < 3; ++b)
            {
                const double v = fDsp.s[9 + b];
                const double g = b == 0 ? 20 * std::log10(std::max(fDsp.lowGain(), 0.001)) : b == 1 ? fDsp.midDb() : fDsp.highDb();
                const float x = fPX + float(6 + 36 * b);
                float y = linY(float(v), -40.0f, 0.0f);
                beginPath();
                rect(x, y, 12.0f, std::max(1.0f, fPY + fPH - y));
                fillColor(col(theme::kAccent, 0.3f));
                fill();
                y = linY(float(v + g), -40.0f, 0.0f);
                beginPath();
                rect(x + 14.0f, y, 12.0f, std::max(1.0f, fPY + fPH - y));
                fillColor(col(theme::kAccent, 0.9f));
                fill();
            }
        }
        label(83.0f, 182.0f, ALIGN_CENTER, 7.0f, 1.0f, theme::kMuted, "LOW", true);
        label(119.0f, 182.0f, ALIGN_CENTER, 7.0f, 1.0f, theme::kMuted, "MID", true);
        label(155.0f, 182.0f, ALIGN_CENTER, 7.0f, 1.0f, theme::kMuted, "HIGH", true);

        const float tx = 200.0f;
        const bool listening = t && t->aux[2].load(std::memory_order_relaxed) >= 0.5f;
        const bool refListening = t && t->aux[3].load(std::memory_order_relaxed) >= 0.5f;
        label(tx, 70.0f, ALIGN_LEFT, 7.5f, 1.5f, theme::kMuted,
              listening ? (refListening ? "LISTENING TO THE REFERENCE" : "LISTENING") : learned ? "LEARNED" : "NOT LEARNED", true);
        if (!listening && fDsp.s[15] >= 0)
        {
            static const char* const kHeard[] = { "VOCAL", "DRUMS", "BASS", "INSTR.", "MIX" };
            const int src = std::max(0, std::min(4, int(fDsp.s[14])));
            char hb[48];
            std::snprintf(hb, sizeof(hb), "HEARD %s", kHeard[src]);
            label(tx + 248.0f, 70.0f, ALIGN_RIGHT, 7.5f, 1.5f, theme::kMuted, hb, true);
        }
        if (listening)
        {
            const float prog = t->extra.load(std::memory_order_relaxed);
            beginPath();
            rect(tx, 82.0f, 248.0f, 4.0f);
            fillColor(col(theme::kBorder));
            fill();
            beginPath();
            rect(tx, 82.0f, 248.0f * prog, 4.0f);
            fillColor(col(theme::kAccent));
            fill();
            std::snprintf(buf, sizeof(buf), "%d of 15 s", int(std::floor(t->aux[0].load(std::memory_order_relaxed))));
            label(tx, 98.0f, ALIGN_LEFT, 8.0f, 0.0f, theme::kText, buf);
        }
        else
        {
            const double glo = fDsp.lowGain();
            const int mf = int(std::floor(fDsp.monoFreq() + 0.5));
            if (glo >= 0.999)
                std::snprintf(buf, sizeof(buf), "LOW SIDE AS IT IS");
            else if (glo <= 0)
                std::snprintf(buf, sizeof(buf), "MONO UNDER %d Hz", mf);
            else
                std::snprintf(buf, sizeof(buf), "LOW SIDE %.1f dB UNDER %d Hz", 20 * std::log10(glo), mf);
            label(tx, 90.0f, ALIGN_LEFT, 8.0f, 0.0f, theme::kText, buf);
            std::snprintf(buf, sizeof(buf), "SIDE MID %+.1f dB   HIGH %+.1f dB%s", fDsp.midDb(), fDsp.highDb(),
                          fDsp.usesReference() ? " (REF)" : "");
            label(tx, 106.0f, ALIGN_LEFT, 8.0f, 0.0f, theme::kText, buf);
            if (learned)
            {
                std::snprintf(buf, sizeof(buf), "CORRELATION %.2f", fDsp.s[12]);
                label(tx, 122.0f, ALIGN_LEFT, 8.0f, 0.0f, theme::kText, buf);
            }
            else
                label(tx, 122.0f, ALIGN_LEFT, 8.0f, 0.0f, theme::kMuted, "LEARN SETS MID AND HIGH");
        }
    }

    void formatValue(uint32_t param, float v, char* buf, size_t n) override
    {
        const double x = nullassistedwidth::sliderValue(param, v);
        if (param == 3)
            std::snprintf(buf, n, "%d%%", int(x));
        else if (param == 5)
            std::snprintf(buf, n, "%+.1f oct", x);
        else
            std::snprintf(buf, n, "%+.1f dB", x);
    }

private:
    nullassistedwidth::AssistedWidthProcessor fDsp;
    float fGen = 0.0f;
};

UI* createUI()
{
    return new UIAssistedWidth();
}

END_NAMESPACE_DISTRHO
