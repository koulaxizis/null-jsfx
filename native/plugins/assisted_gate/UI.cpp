/*
 * NULL JSFX - Assisted Gate (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "NullUI.hpp"
#include "AssistedGateDSP.hpp"
#include "AssistedGateSliders.hpp"

START_NAMESPACE_DISTRHO

static const NullKnobsUI::Control kControls[] = {
    { 0, NullKnobsUI::kSelect, "LEARN", 0, -1, false },
    { 1, NullKnobsUI::kSelect, "SOURCE", 0, -1, false },
    { 18, NullKnobsUI::kSelect, "DETAIL", 0, -1, false },
    { 12, NullKnobsUI::kSelect, "AUTO", 0, -1, false },
    { 2, NullKnobsUI::kSelect, "TARGET", 0, -1, false },
    { 17, NullKnobsUI::kSelect, "EXTRA", 0, -1, false },
    { 3, NullKnobsUI::kKnob, "AMOUNT", 1, -1, false },
    { 4, NullKnobsUI::kKnob, "THRESHOLD", 1, -1, true },
    { 5, NullKnobsUI::kKnob, "SPEED", 1, -1, true },
    { 6, NullKnobsUI::kSelect, "KEY LISTEN", 1, -1, false },
    { 7, NullKnobsUI::kKnob, "OUTPUT", 1, -1, true },
};

class UIAssistedGate : public NullKnobsUI
{
public:
    UIAssistedGate()
        : NullKnobsUI({ "ASSISTED GATE", "ASSISTED", 480, 140, nullptr, 2, nullassistedgate::kSliders,
                        nullassistedgate::kNumSliders, kControls, sizeof(kControls) / sizeof(kControls[0]), true }) {}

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
                for (uint32_t i = 0; p && i < nullassistedgate::kNumSliders; ++i)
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

    // as in assisted_gate_gfx.jsfx: the static curve with the threshold dashed and the key's
    // level as a dot, Learn's progress or the settings it chose, and the cut in dB
    void drawDisplay() override
    {
        double sr = getSampleRate();
        if (!(sr > 0.0))
            sr = 48000.0;
        for (uint32_t i = 0; i < nullassistedgate::kNumSliders; ++i)
            fDsp.s[i] = nullassistedgate::sliderValue(i, value(i));
        fDsp.setSampleRate(sr);
        nulljsfx::Taps* t = taps();
        const double gr = t ? std::fabs(t->gr.load(std::memory_order_relaxed)) : 0.0;

        setPlot(64.0f, 66.0f, 112.0f, 112.0f);
        grid(4, 4, false);
        char buf[64];
        for (int i = 0; i < 3; ++i)
        {
            std::snprintf(buf, sizeof(buf), "%d", -40 * i);
            label(fPX - 6.0f, fPY + fPH * float(i) / 2.0f, ALIGN_RIGHT, 8.0f, 0.0f, theme::kMuted, buf);
        }
        beginPath();
        moveTo(fPX, fPY + fPH);
        lineTo(fPX + fPW, fPY);
        strokeColor(col(theme::kAccent, 0.25f));
        strokeWidth(1.0f);
        stroke();
        if (fDsp.active() && fDsp.threshold() > -80 && fDsp.threshold() < 0)
            dashedV(linX(float(fDsp.threshold()), -80.0f, 0.0f));
        constexpr int n = 161;
        float xs[n], ys[n];
        for (int i = 0; i < n; ++i)
        {
            xs[i] = fPX + fPW * float(i) / float(n - 1);
            ys[i] = linY(float(std::max(-80.0, fDsp.curve(-80.0 + 80.0 * double(i) / double(n - 1)))), -80.0f, 0.0f);
        }
        curve(xs, ys, n);
        if (t)
        {
            const double lv = std::max(-80.0, std::min(0.0, double(t->aux[3].load(std::memory_order_relaxed))));
            if (lv > -80)
            {
                beginPath();
                circle(linX(float(lv), -80.0f, 0.0f), linY(float(std::max(-80.0, lv - gr)), -80.0f, 0.0f), 2.5f);
                fillColor(col(theme::kText));
                fill();
            }
        }

        const float tx = 200.0f;
        const bool listening = t && t->aux[2].load(std::memory_order_relaxed) >= 0.5f;
        const bool learned = nullassistedgate::sliderValue(8, value(8)) >= 0.5;
        label(tx, 70.0f, ALIGN_LEFT, 7.5f, 1.5f, theme::kMuted,
              listening ? "LISTENING" : learned ? "LEARNED" : "NOT LEARNED", true);
        const double heardVoiced = nullassistedgate::sliderValue(14, value(14));
        if (!listening && heardVoiced >= 0)
        {
            static const char* const kHeard[] = { "VOCAL", "DRUMS", "BASS", "INSTR.", "MIX" };
            const int src = std::max(0, std::min(4, int(nullassistedgate::sliderValue(13, value(13)))));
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
        else if (fDsp.active())
        {
            std::snprintf(buf, sizeof(buf), "THRESHOLD %.1f dB   RANGE %.1f dB", fDsp.threshold(), fDsp.depth());
            label(tx, 90.0f, ALIGN_LEFT, 8.0f, 0.0f, theme::kText, buf);
            std::snprintf(buf, sizeof(buf), "FLOOR %.1f dB   HITS %.1f dB", fDsp.s[9], fDsp.s[10]);
            label(tx, 106.0f, ALIGN_LEFT, 8.0f, 0.0f, theme::kText, buf);
            std::snprintf(buf, sizeof(buf), "ATTACK %.1f   HOLD %d   RELEASE %d ms", fDsp.attack(),
                          int(std::floor(fDsp.hold() + 0.5)), int(std::floor(fDsp.release() + 0.5)));
            label(tx, 122.0f, ALIGN_LEFT, 8.0f, 0.0f, theme::kText, buf);
        }
        else
            label(tx, 90.0f, ALIGN_LEFT, 8.0f, 0.0f, theme::kMuted, "NO GATING (AMOUNT 0)");
        grMeter(tx, 166.0f, 248.0f, 10.0f, "CUT", float(gr), 48.0f);
    }

    void formatValue(uint32_t param, float v, char* buf, size_t n) override
    {
        const double x = nullassistedgate::sliderValue(param, v);
        if (param == 3)
            std::snprintf(buf, n, "%d%%", int(x));
        else if (param == 5)
            std::snprintf(buf, n, "%+.1f", x);
        else
            std::snprintf(buf, n, "%+.1f dB", x);
    }

private:
    nullassistedgate::AssistedGateProcessor fDsp;
    float fGen = 0.0f;
};

UI* createUI()
{
    return new UIAssistedGate();
}

END_NAMESPACE_DISTRHO
