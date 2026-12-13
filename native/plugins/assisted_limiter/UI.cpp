/*
 * NULL JSFX - Assisted Limiter (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "NullUI.hpp"
#include "AssistedRefUI.hpp"
#include "AssistedLimiterDSP.hpp"
#include "AssistedLimiterSliders.hpp"

START_NAMESPACE_DISTRHO

// (4.3) the REF FILE cell (control 13) is drawn over its placeholder by NullAssistedUI
static constexpr uint32_t kRefFileCell = 13, kRefFromParam = 21;

static const NullKnobsUI::Control kControls[] = {
    { 0, NullKnobsUI::kSelect, "LEARN", 0, -1, false },
    { 1, NullKnobsUI::kSelect, "SOURCE", 0, -1, false },
    { 16, NullKnobsUI::kSelect, "DETAIL", 0, -1, false },
    { 11, NullKnobsUI::kSelect, "AUTO", 0, -1, false },
    { 2, NullKnobsUI::kSelect, "TARGET", 0, -1, false },
    { 3, NullKnobsUI::kKnob, "AMOUNT", 1, -1, false },
    { 4, NullKnobsUI::kKnob, "LOUDNESS", 1, -1, true },
    { 5, NullKnobsUI::kKnob, "CEILING", 1, -1, false },
    { 6, NullKnobsUI::kKnob, "RELEASE", 1, -1, true },
    { 7, NullKnobsUI::kSelect, "LISTEN", 1, -1, false },
    { 17, NullKnobsUI::kSelect, "LEARN REF", 2, -1, false },
    { 18, NullKnobsUI::kSelect, "USE REF", 2, -1, false },
    { 21, NullKnobsUI::kSelect, "REF FROM", 2, -1, false }, // 4.3
    { 0, NullKnobsUI::kSelect, "REF FILE", 2, -1, false }, // 4.3: drawn over (AssistedRefUI.hpp)
};

class UIAssistedLimiter : public NullAssistedUI
{
public:
    UIAssistedLimiter()
        : NullAssistedUI({ "ASSISTED LIMITER", "ASSISTED", 480, 140, nullptr, 3, nullassistedlimiter::kSliders,
                        nullassistedlimiter::kNumSliders, kControls, sizeof(kControls) / sizeof(kControls[0]), true }, kRefFileCell, kRefFromParam) {}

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
                for (uint32_t i = 0; p && i < nullassistedlimiter::kNumSliders; ++i)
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

    // as in assisted_limiter_gfx.jsfx: the loudness Learn heard (IN) and where the gain takes it
    // (OUT) with the target dashed, Learn's progress or the settings it chose, and the limiting
    void drawDisplay() override
    {
        double sr = getSampleRate();
        if (!(sr > 0.0))
            sr = 48000.0;
        for (uint32_t i = 0; i < nullassistedlimiter::kNumSliders; ++i)
            fDsp.s[i] = nullassistedlimiter::sliderValue(i, value(i));
        fDsp.setSampleRate(sr);
        nulljsfx::Taps* t = taps();
        const double gr = t ? std::fabs(t->gr.load(std::memory_order_relaxed)) : 0.0;
        const bool learned = fDsp.s[8] >= 0.5;

        setPlot(64.0f, 66.0f, 112.0f, 112.0f);
        grid(1, 4, false);
        char buf[96];
        for (int i = 0; i < 3; ++i)
        {
            std::snprintf(buf, sizeof(buf), "%d", -6 - 15 * i);
            label(fPX - 6.0f, fPY + fPH * float(i) / 2.0f, ALIGN_RIGHT, 8.0f, 0.0f, theme::kMuted, buf);
        }
        if (learned)
        {
            const float y0 = fPY + fPH;
            float y = linY(float(fDsp.s[9]), -36.0f, -6.0f);
            beginPath();
            rect(fPX + 18.0f, y, 28.0f, std::max(1.0f, y0 - y));
            fillColor(col(theme::kAccent, 0.3f));
            fill();
            y = linY(float(fDsp.s[9] + fDsp.gain()), -36.0f, -6.0f);
            beginPath();
            rect(fPX + 66.0f, y, 28.0f, std::max(1.0f, y0 - y));
            fillColor(col(theme::kAccent, 0.8f));
            fill();
        }
        const float ty = std::round(linY(float(fDsp.target()), -36.0f, -6.0f)) + 0.5f;
        beginPath();
        for (float x = fPX; x < fPX + fPW; x += 6.0f)
        {
            moveTo(x, ty);
            lineTo(std::fmin(x + 3.0f, fPX + fPW), ty);
        }
        strokeColor(col(theme::kText, 0.8f));
        strokeWidth(1.0f);
        stroke();
        label(82.0f, 182.0f, ALIGN_CENTER, 7.0f, 1.0f, theme::kMuted, "IN", true);
        label(144.0f, 182.0f, ALIGN_CENTER, 7.0f, 1.0f, theme::kMuted, "OUT", true);

        const float tx = 200.0f;
        const bool listening = t && t->aux[2].load(std::memory_order_relaxed) >= 0.5f;
        const bool refListening = t && t->aux[3].load(std::memory_order_relaxed) >= 0.5f;
        label(tx, 70.0f, ALIGN_LEFT, 7.5f, 1.5f, theme::kMuted,
              listening ? (refListening ? "LISTENING TO THE REFERENCE" : "LISTENING") : learned ? "LEARNED" : "NOT LEARNED", true);
        if (!listening && fDsp.s[13] >= 0)
        {
            static const char* const kHeard[] = { "VOCAL", "DRUMS", "BASS", "INSTR.", "MIX" };
            const int src = std::max(0, std::min(4, int(fDsp.s[12])));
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
            std::snprintf(buf, sizeof(buf), "TARGET %.1f LUFS%s   CEILING %.1f dBTP", fDsp.target(),
                          fDsp.usesReference() ? " (REF)" : "", fDsp.ceiling());
            label(tx, 90.0f, ALIGN_LEFT, 8.0f, 0.0f, theme::kText, buf);
            if (learned)
            {
                std::snprintf(buf, sizeof(buf), "HEARD %.1f LUFS   PEAK %.1f dBTP", fDsp.s[9], fDsp.s[10]);
                label(tx, 106.0f, ALIGN_LEFT, 8.0f, 0.0f, theme::kText, buf);
                std::snprintf(buf, sizeof(buf), "GAIN %+.1f dB   RELEASE %d ms", fDsp.gain(), int(std::floor(fDsp.release() + 0.5)));
            }
            else
            {
                label(tx, 106.0f, ALIGN_LEFT, 8.0f, 0.0f, theme::kMuted, "LEARN SETS THE GAIN");
                std::snprintf(buf, sizeof(buf), "RELEASE %d ms", int(std::floor(fDsp.release() + 0.5)));
            }
            label(tx, 122.0f, ALIGN_LEFT, 8.0f, 0.0f, theme::kText, buf);
        }
        grMeter(tx, 166.0f, 248.0f, 10.0f, "LIMIT", float(gr), 12.0f);
    }

    void formatValue(uint32_t param, float v, char* buf, size_t n) override
    {
        const double x = nullassistedlimiter::sliderValue(param, v);
        if (param == 3)
            std::snprintf(buf, n, "%d%%", int(x));
        else if (param == 6)
            std::snprintf(buf, n, "%+.1f", x);
        else
            std::snprintf(buf, n, "%+.1f dB", x);
    }

private:
    nullassistedlimiter::AssistedLimiterProcessor fDsp;
    float fGen = 0.0f;
};

UI* createUI()
{
    return new UIAssistedLimiter();
}

END_NAMESPACE_DISTRHO
