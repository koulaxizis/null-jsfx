/*
 * NULL JSFX - Assisted Monitor Correction (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "NullUI.hpp"
#include "AssistedMonitorCorrectionPlugin.hpp"

START_NAMESPACE_DISTRHO

static const NullKnobsUI::Control kControls[] = {
    { 0, NullKnobsUI::kSelect, "LEARN", 0, -1, false },
    { 1, NullKnobsUI::kSelect, "TARGET", 0, -1, false },
    { 2, NullKnobsUI::kSelect, "RANGE", 0, -1, false },
    { 6, NullKnobsUI::kSelect, "MODE", 0, -1, false },
    { 3, NullKnobsUI::kKnob, "MAX BOOST", 1, -1, false },
    { 4, NullKnobsUI::kKnob, "AMOUNT", 1, -1, false },
    { 5, NullKnobsUI::kKnob, "SWEEP", 1, -1, false },
    { 7, NullKnobsUI::kKnob, "OUTPUT", 1, -1, true },
};

class UIAssistedMonitorCorrection : public NullKnobsUI
{
public:
    UIAssistedMonitorCorrection()
        : NullKnobsUI({ "MONITOR CORRECTION", "ASSISTED", 480, 170, nullptr, 2, nullassistedmc::kSliders,
                        nullassistedmc::kNumSliders, kControls, sizeof(kControls) / sizeof(kControls[0]), true }) {}

protected:
    AssistedMonitorCorrectionBase* plugin() const
    {
#if DISTRHO_PLUGIN_WANT_DIRECT_ACCESS
        return static_cast<AssistedMonitorCorrectionBase*>(static_cast<Plugin*>(getPluginInstancePointer()));
#else
        return nullptr;
#endif
    }

    // When a pass ends (or Clear), the plugin moves Learn, Mode and the Learned sliders itself
    // (as the JSFX writes them in its code). The host does not know yet: tell it, so automation,
    // undo and the host's own view of the parameters follow.
    void uiIdle() override
    {
#if DISTRHO_PLUGIN_WANT_DIRECT_ACCESS
        if (nulljsfx::Taps* t = taps())
        {
            const float gen = t->aux[1].load(std::memory_order_acquire);
            if (gen != fGen)
            {
                fGen = gen;
                AssistedMonitorCorrectionBase* p = plugin();
                for (uint32_t i = 0; p && i < nullassistedmc::kNumSliders; ++i)
                {
                    if (i != 0 && i != 6 && i < 8) // Learn, Mode and the Learned sliders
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

    // as in assisted_monitor_correction_gfx.jsfx: the measured response of each speaker (while
    // the plugin holds one) and the whole curve it plays (the bells and the target), with what
    // Learn is doing or did
    void drawDisplay() override
    {
        double sr = getSampleRate();
        if (!(sr > 0.0))
            sr = 48000.0;
        for (uint32_t i = 0; i < nullassistedmc::kNumSliders; ++i)
            fDsp.s[i] = nullassistedmc::sliderValue(i, value(i));
        fDsp.setSampleRate(sr);

        setPlot(56.0f, 84.0f, 390.0f, 110.0f);
        gridFreq(24.0f);
        AssistedMonitorCorrectionBase* p = plugin();
        nulljsfx::Taps* t = taps();
        const int nv = fDsp.bands();
        float xs[nullassistedmc::kMaxBands], ys[nullassistedmc::kMaxBands];
        int pos[2] = { 0, 0 };
        for (int c = 0; c < 2; ++c)
        {
            pos[c] = p ? p->positions[c].load(std::memory_order_acquire) : 0;
            if (pos[c] <= 0)
                continue;
            beginPath();
            for (int k = 0; k < nv; ++k)
            {
                const float x = freqX(float(fDsp.bandHz(k)));
                const float y = linY(p->resp[c][k].load(std::memory_order_relaxed), -16.0f, 16.0f);
                if (k == 0)
                    moveTo(x, y);
                else
                    lineTo(x, y);
            }
            scissor(fPX, fPY, fPW, fPH);
            strokeColor(col(theme::kMuted, c == 0 ? 0.9f : 0.5f));
            strokeWidth(1.0f);
            stroke();
            resetScissor();
        }
        // the curve it plays; the right speaker's dimmer
        for (int c = 1; c >= 0; --c)
        {
            for (int k = 0; k < nv; ++k)
            {
                xs[k] = freqX(float(fDsp.bandHz(k)));
                ys[k] = linY(float(fDsp.curve(c, k)), -16.0f, 16.0f);
            }
            if (c == 1)
            {
                beginPath();
                moveTo(xs[0], ys[0]);
                for (int k = 1; k < nv; ++k)
                    lineTo(xs[k], ys[k]);
                scissor(fPX, fPY, fPW, fPH);
                strokeColor(col(theme::kAccent, 0.45f));
                strokeWidth(1.5f);
                stroke();
                resetScissor();
            }
            else
                curve(xs, ys, nv);
        }

        char buf[80];
        const bool listening = t && t->aux[2].load(std::memory_order_relaxed) >= 0.5f;
        const int stat = t ? int(t->aux[4].load(std::memory_order_relaxed)) : 0;
        const int l0 = int(std::lround(nullassistedmc::sliderValue(8, value(8))));
        const int l1 = int(std::lround(nullassistedmc::sliderValue(9, value(9))));
        if (listening)
        {
            const int ch = int(t->aux[3].load(std::memory_order_relaxed));
            std::snprintf(buf, sizeof(buf), "MEASURING %s %d%%", ch == 0 ? "LEFT" : "RIGHT",
                          int(100.0f * t->extra.load(std::memory_order_relaxed)));
        }
        else if (stat == 2)
            std::snprintf(buf, sizeof(buf), "NO MICROPHONE SIGNAL");
        else if (stat == 3)
            std::snprintf(buf, sizeof(buf), "MICROPHONE CLIPPING: LOWER THE SWEEP");
        else if (l0 > 0 || l1 > 0)
            std::snprintf(buf, sizeof(buf), "LEARNED  L %d  R %d POSITIONS", l0, l1);
        else
            std::snprintf(buf, sizeof(buf), "NOT LEARNED");
        label(fPX, 70.0f, ALIGN_LEFT, 7.5f, 1.5f, theme::kMuted, buf, true);
        const int mode = int(std::lround(nullassistedmc::sliderValue(6, value(6))));
        if (mode == 2)
            std::snprintf(buf, sizeof(buf), "MUTED");
        else
            std::snprintf(buf, sizeof(buf), "LEVEL %+.1f dB", std::fabs(fDsp.preamp()) < 0.05 ? 0.0 : fDsp.preamp());
        label(fPX + fPW, 70.0f, ALIGN_RIGHT, 7.5f, 1.5f, theme::kMuted, buf, true);
        if (listening)
        {
            beginPath();
            rect(fPX, 76.0f, fPW, 3.0f);
            fillColor(col(theme::kBorder));
            fill();
            beginPath();
            rect(fPX, 76.0f, fPW * t->extra.load(std::memory_order_relaxed), 3.0f);
            fillColor(col(theme::kAccent));
            fill();
        }
    }

    void formatValue(uint32_t param, float v, char* buf, size_t n) override
    {
        const double x = nullassistedmc::sliderValue(param, v);
        if (param == 4)
            std::snprintf(buf, n, "%d%%", int(x));
        else if (param == 5)
            std::snprintf(buf, n, "%.1f dBFS", x);
        else if (param == 3)
            std::snprintf(buf, n, "%.1f dB", x);
        else
            std::snprintf(buf, n, "%+.1f dB", x);
    }

private:
    nullassistedmc::AssistedMonitorCorrectionProcessor fDsp;
    float fGen = 0.0f;
};

UI* createUI()
{
    return new UIAssistedMonitorCorrection();
}

END_NAMESPACE_DISTRHO
