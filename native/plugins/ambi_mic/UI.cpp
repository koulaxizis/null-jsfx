/*
 * NULL JSFX - Ambi Mic (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "NullUI.hpp"
#include "AmbiMicPlugin.hpp"

START_NAMESPACE_DISTRHO

static const NullKnobsUI::Control kControls[] = {
    { 0, NullKnobsUI::kSelect, "MOUNT", 0, -1, false },
    { 1, NullKnobsUI::kKnob, "PATTERN", 0, -1, false },
    { 2, NullKnobsUI::kKnob, "OUTPUT", 0, -1, true },
};

class UIAmbiMic : public NullKnobsUI
{
public:
    UIAmbiMic()
        : NullKnobsUI({ "AMBI MIC", "ADVANCED", 480, 170, nullptr, 1, nullam::kSliders, nullam::kNumSliders,
                        kControls, sizeof(kControls) / sizeof(kControls[0]), true }) {}

protected:
    AmbiMicBase* plugin() const
    {
#if DISTRHO_PLUGIN_WANT_DIRECT_ACCESS
        return static_cast<AmbiMicBase*>(static_cast<Plugin*>(getPluginInstancePointer()));
#else
        return nullptr;
#endif
    }

    void box(float x, float y, float w, float h, uint32_t rgb)
    {
        beginPath();
        rect(x, y, w, h);
        fillColor(col(rgb));
        fill();
    }

    // as in ambi_mic_gfx.jsfx: left, the microphone from the side (front to the right) as the
    // Mount places it; right, a meter for each output channel W Y Z X
    void drawDisplay() override
    {
        AmbiMicBase* p = plugin();
        const int mount = int(std::lround(value(0)));
        const float w = (fVW - 8.0f) / 2.0f;
        const float cx = fVX + w / 2.0f, cy = fVY + fVH / 2.0f + 4.0f;
        box(fVX, fVY, w, fVH, theme::kBackground);
        box(fVX + w + 8.0f, fVY, w, fVH, theme::kBackground);
        // the body runs from the head (the capsules) away from the microphone's top
        if (mount == 2)
            box(cx - 56.0f, cy - 5.0f, 56.0f, 10.0f, theme::kMuted);
        else
            box(cx - 5.0f, mount == 0 ? cy : cy - 56.0f, 10.0f, 56.0f, theme::kMuted);
        const float fx = mount == 2 ? 0.0f : 1.0f, fy = mount == 2 ? 1.0f : 0.0f;
        beginPath();
        circle(cx, cy, 9.0f);
        fillColor(col(theme::kAccent));
        fill();
        strokeWidth(1.0f);
        beginPath();
        moveTo(cx, cy);
        lineTo(cx + fx * 26.0f, cy + fy * 26.0f);
        strokeColor(col(theme::kAccent));
        stroke();
        beginPath();
        circle(cx + fx * 26.0f, cy + fy * 26.0f, 3.0f);
        fillColor(col(theme::kAccent));
        fill();
        beginPath();
        moveTo(fVX + 10.0f, cy + 64.0f);
        lineTo(fVX + w - 10.0f, cy + 64.0f);
        strokeColor(col(theme::kBorder));
        stroke();
        label(fVX + 6.0f, fVY + 4.0f, ALIGN_LEFT, 7.0f, 1.2f, theme::kMuted, "SIDE", true);
        label(fVX + w - 6.0f, fVY + fVH - 14.0f, ALIGN_RIGHT, 7.0f, 1.2f, theme::kMuted, "FRONT >", true);
        label(fVX + w - 6.0f, fVY + 4.0f, ALIGN_RIGHT, 7.0f, 1.2f, theme::kText,
              mount == 0 ? "UPRIGHT" : mount == 1 ? "UPSIDE DOWN" : "ENDFIRE", true);

        static const char* const kNames[4] = { "W", "Y", "Z", "X" };
        for (int k = 0; k < 4; ++k)
        {
            if (p)
                fMeter[k] = std::max(fMeter[k], p->peak[k].exchange(0.0f, std::memory_order_relaxed));
            const float x = fVX + w + 8.0f + 28.0f + float(k) * ((w - 56.0f) / 3.0f) - 6.0f;
            const float h = fVH - 44.0f;
            const float f = dbNorm(fMeter[k] > 1e-7f ? 20.0f * std::log10(fMeter[k]) : -140.0f, -60.0f);
            box(x, fVY + 22.0f, 12.0f, h, theme::kCard);
            box(x, fVY + 22.0f + h * (1.0f - f), 12.0f, h * f, fMeter[k] > 1.0f ? theme::kText : theme::kAccent);
            label(x + 6.0f, fVY + fVH - 16.0f, ALIGN_CENTER, 7.0f, 1.0f, theme::kMuted, kNames[k], true);
            fMeter[k] *= 0.85f;
        }
        label(fVX + w + 14.0f, fVY + 4.0f, ALIGN_LEFT, 7.0f, 1.2f, theme::kMuted, "AMBIX OUT", true);
    }

    void formatValue(uint32_t param, float v, char* buf, size_t n) override
    {
        if (param == 1)
            std::snprintf(buf, n, "%d%%", int(std::lround(v)));
        else if (param == 2)
            std::snprintf(buf, n, "%.1f dB", double(v));
        else
            NullKnobsUI::formatValue(param, v, buf, n);
    }

private:
    float fMeter[4] {};
};

UI* createUI()
{
    return new UIAmbiMic();
}

END_NAMESPACE_DISTRHO
