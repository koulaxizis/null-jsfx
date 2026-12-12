/*
 * NULL JSFX - Ambi Decoder (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "NullUI.hpp"
#include "AmbiDecoderPlugin.hpp"

START_NAMESPACE_DISTRHO

static const NullKnobsUI::Control kControls[] = {
    { 0, NullKnobsUI::kSelect, "LAYOUT", 0, -1, false },
    { 1, NullKnobsUI::kSelect, "DECODER", 0, -1, false },
    { 2, NullKnobsUI::kKnob, "CENTER", 0, -1, false },
    { 3, NullKnobsUI::kKnob, "LFE", 0, -1, false },
    { 4, NullKnobsUI::kKnob, "OUTPUT", 0, -1, true },
};

static const char* const kLayoutNames[5] = { "STEREO", "QUAD", "5.1", "7.1", "7.1.4" };

class UIAmbiDecoder : public NullKnobsUI
{
public:
    UIAmbiDecoder()
        : NullKnobsUI({ "AMBI DECODER", "ADVANCED", 480, 200, nullptr, 1, nullad::kSliders, nullad::kNumSliders,
                        kControls, sizeof(kControls) / sizeof(kControls[0]), true }) {}

protected:
    AmbiDecoderBase* plugin() const
    {
#if DISTRHO_PLUGIN_WANT_DIRECT_ACCESS
        return static_cast<AmbiDecoderBase*>(static_cast<Plugin*>(getPluginInstancePointer()));
#else
        return nullptr;
#endif
    }

    void box(float x, float y, float w, float h, uint32_t rgb, float a = 1.0f)
    {
        beginPath();
        rect(x, y, w, h);
        fillColor(col(rgb, a));
        fill();
    }

    // whether the layout has the speaker of pin k (the LFE aside)
    static bool has(int lay, int k)
    {
        return lay == 0 ? k < 2 : lay == 1 ? (k < 2 || k == 4 || k == 5) : lay == 2 ? k < 6 : lay == 3 ? k < 8 : true;
    }

    // as in ambi_decoder_gfx.jsfx: left, the room from above (front up, the tops at half the
    // radius) with each speaker of the Layout lit by its level; right, a meter for each output pin
    void drawDisplay() override
    {
        AmbiDecoderBase* p = plugin();
        const int lay = int(std::lround(value(0)));
        const bool maxre = value(1) >= 0.5f, lfe = value(3) > -60.0f;
        const float cx = 128.0f, cy = 152.0f, r = 78.0f;
        for (int k = 0; k < 12; ++k)
        {
            if (p)
                fMeter[k] = std::max(fMeter[k], p->peak[k].exchange(0.0f, std::memory_order_relaxed));
        }
        box(24.0f, 62.0f, 208.0f, 180.0f, theme::kBackground);
        beginPath();
        circle(cx, cy, r);
        if (lay == 4)
            circle(cx, cy, r * 0.5f);
        strokeColor(col(theme::kBorder));
        strokeWidth(1.0f);
        stroke();
        beginPath();
        circle(cx, cy, 6.0f);
        fillColor(col(theme::kMuted));
        fill();
        for (int k = 0; k < 12; ++k)
        {
            if (k == 3 || !has(lay, k))
                continue;
            const float az = k == 0 ? (lay == 1 ? -45.0f : -30.0f) : k == 1 ? (lay == 1 ? 45.0f : 30.0f) : k == 2 ? 0.0f
                           : k == 4 ? (lay == 1 ? -135.0f : lay == 2 ? -110.0f : -90.0f)
                           : k == 5 ? (lay == 1 ? 135.0f : lay == 2 ? 110.0f : 90.0f)
                           : k == 6 ? -150.0f : k == 7 ? 150.0f : k == 8 ? -45.0f : k == 9 ? 45.0f : k == 10 ? -135.0f : 135.0f;
            const float a = az * float(M_PI) / 180.0f, rr = k >= 8 ? r * 0.5f : r;
            const float x = cx + rr * std::sin(a), y = cy - rr * std::cos(a);
            const float g = dbNorm(fMeter[k] > 1e-7f ? 20.0f * std::log10(fMeter[k]) : -140.0f, -60.0f);
            box(x - 5.0f, y - 5.0f, 10.0f, 10.0f, theme::kCard);
            box(x - 5.0f, y - 5.0f, 10.0f, 10.0f, theme::kAccent, g);
            beginPath();
            rect(x - 5.0f, y - 5.0f, 10.0f, 10.0f);
            strokeColor(col(theme::kBorder));
            stroke();
        }
        label(30.0f, 66.0f, ALIGN_LEFT, 7.0f, 1.2f, theme::kMuted, "FRONT UP", true);
        label(30.0f, 230.0f, ALIGN_LEFT, 7.0f, 1.2f, theme::kMuted, kLayoutNames[std::max(0, std::min(4, lay))], true);
        label(226.0f, 230.0f, ALIGN_RIGHT, 7.0f, 1.2f, theme::kText, maxre ? "MAX-RE" : "BASIC", true);

        box(244.0f, 62.0f, 212.0f, 180.0f, theme::kBackground);
        const bool sides = lay == 3 || lay == 4;
        static const char* const kNames[12] = { "L", "R", "C", "LFE", "LS", "RS", "LRS", "RRS", "LTF", "RTF", "LTR", "RTR" };
        for (int k = 0; k < 12; ++k)
        {
            const bool on = k == 3 ? lfe : k == 2 ? lay >= 2 : has(lay, k);
            const float x = 250.0f + float(k) * 17.2f;
            const float f = dbNorm(fMeter[k] > 1e-7f ? 20.0f * std::log10(fMeter[k]) : -140.0f, -60.0f);
            box(x, 68.0f, 11.0f, 150.0f, theme::kCard);
            if (on)
                box(x, 68.0f + 150.0f * (1.0f - f), 11.0f, 150.0f * f, fMeter[k] > 1.0f ? theme::kText : theme::kAccent);
            const char* name = k == 4 && sides ? "LSS" : k == 5 && sides ? "RSS" : kNames[k];
            label(x + 5.5f, 226.0f, ALIGN_CENTER, 6.0f, 0.5f, on ? theme::kMuted : theme::kBorder, name, true);
            fMeter[k] *= 0.85f;
        }
    }

    void formatValue(uint32_t param, float v, char* buf, size_t n) override
    {
        if (param == 2)
            std::snprintf(buf, n, "%d%%", int(std::lround(v)));
        else if (param == 3 && v <= -60.0f)
            std::snprintf(buf, n, "OFF");
        else if (param == 3)
            std::snprintf(buf, n, "%.1f dB", double(v));
        else if (param == 4)
            std::snprintf(buf, n, "%+.1f dB", double(v));
        else
            NullKnobsUI::formatValue(param, v, buf, n);
    }

private:
    float fMeter[12] {};
};

UI* createUI()
{
    return new UIAmbiDecoder();
}

END_NAMESPACE_DISTRHO
