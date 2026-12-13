/*
 * NULL JSFX - Assisted De-Esser (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "NullUI.hpp"
#include "AssistedDeesserDSP.hpp"
#include "AssistedDeesserSliders.hpp"

START_NAMESPACE_DISTRHO

static const NullKnobsUI::Control kControls[] = {
    { 0, NullKnobsUI::kSelect, "LEARN", 0, -1, false },
    { 1, NullKnobsUI::kSelect, "SOURCE", 0, -1, false },
    { 18, NullKnobsUI::kSelect, "DETAIL", 0, -1, false },
    { 12, NullKnobsUI::kSelect, "AUTO", 0, -1, false },
    { 2, NullKnobsUI::kSelect, "TARGET", 0, -1, false },
    { 17, NullKnobsUI::kSelect, "EXTRA", 0, -1, false },
    { 3, NullKnobsUI::kKnob, "AMOUNT", 1, -1, false },
    { 4, NullKnobsUI::kKnob, "FREQ", 1, -1, true },
    { 5, NullKnobsUI::kKnob, "SENS", 1, -1, true },
    { 6, NullKnobsUI::kSelect, "LISTEN", 1, -1, false },
    { 7, NullKnobsUI::kKnob, "OUTPUT", 1, -1, true },
};

class UIAssistedDeesser : public NullKnobsUI
{
public:
    UIAssistedDeesser()
        : NullKnobsUI({ "ASSISTED DE-ESSER", "ASSISTED", 480, 140, nullptr, 2, nullassisteddeesser::kSliders,
                        nullassisteddeesser::kNumSliders, kControls, sizeof(kControls) / sizeof(kControls[0]), true }) {}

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
                for (uint32_t i = 0; p && i < nullassisteddeesser::kNumSliders; ++i)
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

    // as in assisted_deesser_gfx.jsfx: the cut it makes now over the frequency (the most it may
    // make dashed), Learn's progress or the settings it chose, and the cut in dB
    void drawDisplay() override
    {
        double sr = getSampleRate();
        if (!(sr > 0.0))
            sr = 48000.0;
        for (uint32_t i = 0; i < nullassisteddeesser::kNumSliders; ++i)
            fDsp.s[i] = nullassisteddeesser::sliderValue(i, value(i));
        fDsp.setSampleRate(sr);
        nulljsfx::Taps* t = taps();
        const double gr = t ? std::fabs(t->gr.load(std::memory_order_relaxed)) : 0.0;

        setPlot(64.0f, 66.0f, 180.0f, 112.0f);
        gridFreq(24.0f);
        dashedV(freqX(float(fDsp.frequency())));
        constexpr int n = 121;
        float xs[n], ys[n];
        for (int pass = 0; pass < 2; ++pass)
        {
            for (int i = 0; i < n; ++i)
            {
                const double f = 20.0 * std::pow(1000.0, double(i) / double(n - 1));
                xs[i] = freqX(float(f));
                ys[i] = linY(float(fDsp.curve(std::min(f, 0.49 * sr), pass == 0 ? fDsp.range() : gr)), -16.0f, 16.0f);
            }
            if (pass == 0)
            {
                beginPath();
                moveTo(xs[0], ys[0]);
                for (int i = 1; i < n; ++i)
                    lineTo(xs[i], ys[i]);
                strokeColor(col(theme::kAccent, 0.3f));
                strokeWidth(1.0f);
                stroke();
            }
            else
                curve(xs, ys, n);
        }

        const float tx = 260.0f;
        const bool listening = t && t->aux[2].load(std::memory_order_relaxed) >= 0.5f;
        const bool learned = nullassisteddeesser::sliderValue(8, value(8)) >= 0.5;
        label(tx, 70.0f, ALIGN_LEFT, 7.5f, 1.5f, theme::kMuted,
              listening ? "LISTENING" : learned ? "LEARNED" : "NOT LEARNED", true);
        const double heardVoiced = nullassisteddeesser::sliderValue(14, value(14));
        if (!listening && heardVoiced >= 0)
        {
            static const char* const kHeard[] = { "VOCAL", "DRUMS", "BASS", "INSTR.", "MIX" };
            const int src = std::max(0, std::min(4, int(nullassisteddeesser::sliderValue(13, value(13)))));
            char hb[48];
            std::snprintf(hb, sizeof(hb), "HEARD %s", kHeard[src]);
            label(tx + 188.0f, 70.0f, ALIGN_RIGHT, 7.5f, 1.5f, theme::kMuted, hb, true);
        }
        char buf[64];
        if (listening)
        {
            const float prog = t->extra.load(std::memory_order_relaxed);
            beginPath();
            rect(tx, 82.0f, 188.0f, 4.0f);
            fillColor(col(theme::kBorder));
            fill();
            beginPath();
            rect(tx, 82.0f, 188.0f * prog, 4.0f);
            fillColor(col(theme::kAccent));
            fill();
            std::snprintf(buf, sizeof(buf), "%d of 15 s", int(std::floor(t->aux[0].load(std::memory_order_relaxed))));
            label(tx, 98.0f, ALIGN_LEFT, 8.0f, 0.0f, theme::kText, buf);
        }
        else if (fDsp.active())
        {
            std::snprintf(buf, sizeof(buf), "FREQ %d Hz", int(std::floor(fDsp.frequency() + 0.5)));
            label(tx, 90.0f, ALIGN_LEFT, 8.0f, 0.0f, theme::kText, buf);
            std::snprintf(buf, sizeof(buf), "THRESHOLD %.1f dB", fDsp.threshold());
            label(tx, 106.0f, ALIGN_LEFT, 8.0f, 0.0f, theme::kText, buf);
            std::snprintf(buf, sizeof(buf), "RANGE %.1f dB   RATIO %.1f:1", fDsp.range(), fDsp.ratio());
            label(tx, 122.0f, ALIGN_LEFT, 8.0f, 0.0f, theme::kText, buf);
        }
        else
            label(tx, 90.0f, ALIGN_LEFT, 8.0f, 0.0f, theme::kMuted, "NO DE-ESSING (AMOUNT 0)");
        grMeter(tx, 166.0f, 188.0f, 10.0f, "CUT", float(gr), 24.0f);
    }

    void formatValue(uint32_t param, float v, char* buf, size_t n) override
    {
        const double x = nullassisteddeesser::sliderValue(param, v);
        if (param == 3)
            std::snprintf(buf, n, "%d%%", int(x));
        else if (param == 4)
            std::snprintf(buf, n, "%+.1f st", x);
        else
            std::snprintf(buf, n, "%+.1f dB", x);
    }

private:
    nullassisteddeesser::AssistedDeesserProcessor fDsp;
    float fGen = 0.0f;
};

UI* createUI()
{
    return new UIAssistedDeesser();
}

END_NAMESPACE_DISTRHO
