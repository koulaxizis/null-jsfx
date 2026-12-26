/*
 * NULL JSFX - Ambi HOA Decoder (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "NullUI.hpp"
#include "AmbiHoaDecoderPlugin.hpp"

START_NAMESPACE_DISTRHO

// the interface shows Order as a select (1ST 2ND 3RD), as ng_select_ctl does in the GFX; the
// parameter itself stays the JSFX's number 1 to 3
static const char* const kOrderOptions[] = { "1ST", "2ND", "3RD" };
static const SliderInfo kUiSliders[] = {
    { "Order", "order", 1.0f, 3.0f, 3.0f, "", 1.0f, kOrderOptions },
    nullhd::kSliders[1], nullhd::kSliders[2], nullhd::kSliders[3], nullhd::kSliders[4], nullhd::kSliders[5],
};

static const NullKnobsUI::Control kControls[] = {
    { 0, NullKnobsUI::kSelect, "ORDER", 0, -1, false },
    { 1, NullKnobsUI::kSelect, "LAYOUT", 0, -1, false },
    { 2, NullKnobsUI::kSelect, "DECODER", 0, -1, false },
    { 3, NullKnobsUI::kKnob, "CENTER", 0, -1, false },
    { 4, NullKnobsUI::kKnob, "LFE", 0, -1, false },
    { 5, NullKnobsUI::kKnob, "OUTPUT", 0, -1, true },
};

static const char* const kLayoutNames[6] = { "STEREO", "QUAD", "5.1", "7.1", "7.1.4", "9.1.6" };

class UIAmbiHoaDecoder : public NullKnobsUI
{
public:
    UIAmbiHoaDecoder()
        : NullKnobsUI({ "AMBI HOA DECODER", "ADVANCED", 640, 240, nullptr, 1, kUiSliders, nullhd::kNumSliders,
                        kControls, sizeof(kControls) / sizeof(kControls[0]), true }) {}

protected:
    AmbiHoaDecoderBase* plugin() const
    {
#if DISTRHO_PLUGIN_WANT_DIRECT_ACCESS
        return static_cast<AmbiHoaDecoderBase*>(static_cast<Plugin*>(getPluginInstancePointer()));
#else
        return nullptr;
#endif
    }

    // whether the layout has the speaker of pin k (the LFE aside)
    static bool has(int lay, int k)
    {
        return k == 0 || k == 1 || (lay >= 2 && k == 2) || (lay >= 1 && (k == 4 || k == 5))
            || (lay >= 3 && (k == 6 || k == 7)) || (lay >= 4 && k >= 8 && k <= 11) || (lay == 5 && k >= 12);
    }

    // as in ambi_hoa_decoder_gfx.jsfx: the field coming in from above and from the side, then
    // the speakers of the Layout from above (the tops on the inner ring), lit by their level
    void drawDisplay() override
    {
        AmbiHoaDecoderBase* p = plugin();
        const int order = std::max(1, std::min(3, int(std::lround(value(0)))));
        const int lay = std::max(0, std::min(5, int(std::lround(value(1)))));
        const bool maxre = value(2) >= 0.5f;
        double fe[96] {};
        const double mx = p ? nullfv::energy(p->field, (order + 1) * (order + 1), fe) : 0.0;
        for (uint32_t k = 0; k < nullhd::kPins; ++k)
            if (p)
                fMeter[k] = std::max(fMeter[k], p->peak[k].exchange(0.0f, std::memory_order_relaxed));
        const float w = 190.0f, r = fVH / 2.0f - 18.0f;
        const float sx = fVX + 2.0f * w + 16.0f, sw = fVW - 2.0f * w - 16.0f;
        box(fVX, fVY, w, fVH, theme::kBackground);
        box(fVX + w + 8.0f, fVY, w, fVH, theme::kBackground);
        box(sx, fVY, sw, fVH, theme::kBackground);
        ring(fe, 0, fVX + w / 2.0f, fVY + fVH / 2.0f + 4.0f, r, mx, false);
        ring(fe, 48, fVX + w + 8.0f + w / 2.0f, fVY + fVH / 2.0f + 4.0f, r, mx, true);
        label(fVX + 6.0f, fVY + 4.0f, ALIGN_LEFT, 7.0f, 1.2f, theme::kMuted, "FIELD TOP", true);
        label(fVX + w + 14.0f, fVY + 4.0f, ALIGN_LEFT, 7.0f, 1.2f, theme::kMuted, "FIELD SIDE", true);
        label(fVX + w - 6.0f, fVY + 4.0f, ALIGN_RIGHT, 7.0f, 1.2f, theme::kText,
              order == 1 ? "1ST ORDER" : order == 2 ? "2ND ORDER" : "3RD ORDER", true);
        label(fVX + 2.0f * w + 8.0f - 6.0f, fVY + 4.0f, ALIGN_RIGHT, 7.0f, 1.2f, theme::kText, maxre ? "MAX-RE" : "BASIC", true);

        const float cx = sx + sw / 2.0f, cy = fVY + fVH / 2.0f + 6.0f, sr = std::min(sw, fVH) / 2.0f - 24.0f;
        label(sx + 6.0f, fVY + 4.0f, ALIGN_LEFT, 7.0f, 1.2f, theme::kMuted, kLayoutNames[lay], true);
        strokeWidth(1.0f);
        beginPath();
        circle(cx, cy, sr);
        circle(cx, cy, sr * 0.55f);
        strokeColor(col(theme::kBorder));
        stroke();
        float lm = 0.0f;
        for (uint32_t k = 0; k < nullhd::kPins; ++k)
            if (k != 3)
                lm = std::max(lm, fMeter[k]);
        for (int k = 0; k < 16; ++k)
        {
            if (k == 3 || !has(lay, k))
                continue;
            const float az = k == 0 ? (lay == 1 ? -45.0f : -30.0f) : k == 1 ? (lay == 1 ? 45.0f : 30.0f) : k == 2 ? 0.0f
                           : k == 4 ? (lay == 1 ? -135.0f : lay == 2 ? -110.0f : -90.0f)
                           : k == 5 ? (lay == 1 ? 135.0f : lay == 2 ? 110.0f : 90.0f)
                           : k == 6 ? -150.0f : k == 7 ? 150.0f : k == 8 ? -45.0f : k == 9 ? 45.0f : k == 10 ? -135.0f
                           : k == 11 ? 135.0f : k == 12 ? -90.0f : k == 13 ? 90.0f : k == 14 ? -60.0f : 60.0f;
            const float rr = k >= 8 && k <= 13 ? sr * 0.55f : sr;
            const float a = az * float(M_PI) / 180.0f;
            const float x = cx + rr * std::sin(a), y = cy - rr * std::cos(a);
            const float lv = lm > 0.0f ? fMeter[k] / lm : 0.0f;
            dot(x, y, 6.0f, theme::kBorder, 1.0f);
            dot(x, y, 2.0f + 4.0f * lv, theme::kAccent, 0.2f + 0.8f * lv);
        }
        dot(cx, cy, 4.0f, theme::kMuted, 1.0f);
        for (float& m : fMeter)
            m *= 0.85f;
    }

    void formatValue(uint32_t param, float v, char* buf, size_t n) override
    {
        if (param == 3)
            std::snprintf(buf, n, "%d%%", int(std::lround(v)));
        else if (param == 4 && v <= -60.0f)
            std::snprintf(buf, n, "OFF");
        else if (param == 4 || param == 5)
            std::snprintf(buf, n, "%.1f dB", double(v));
        else
            NullKnobsUI::formatValue(param, v, buf, n);
    }

private:
    void box(float x, float y, float w, float h, uint32_t rgb)
    {
        beginPath();
        rect(x, y, w, h);
        fillColor(col(rgb));
        fill();
    }

    void dot(float x, float y, float rad, uint32_t rgb, float a)
    {
        beginPath();
        circle(x, y, rad);
        fillColor(col(rgb, a));
        fill();
    }

    // a ring of 48 energies at fe[o] around cx cy, radius r, the loudest at r (as fv_draw)
    void ring(const double* fe, int o, float cx, float cy, float r, double mx, bool side)
    {
        strokeWidth(1.0f);
        beginPath();
        circle(cx, cy, r);
        moveTo(cx - r, cy);
        lineTo(cx + r, cy);
        moveTo(cx, cy - r);
        lineTo(cx, cy + r);
        strokeColor(col(theme::kBorder));
        stroke();
        beginPath();
        for (int d = 0; d <= 48; ++d)
        {
            const float t = float(d % 48) * 2.0f * float(M_PI) / 48.0f;
            const float q = mx > 0 ? r * (0.12f + 0.88f * float(std::sqrt(fe[o + d % 48] / mx))) : r * 0.12f;
            const float x = side ? cx + q * std::cos(t) : cx + q * std::sin(t);
            const float y = side ? cy - q * std::sin(t) : cy - q * std::cos(t);
            if (d == 0)
                moveTo(x, y);
            else
                lineTo(x, y);
        }
        strokeColor(col(theme::kAccent));
        stroke();
    }

    float fMeter[nullhd::kPins] {};
};

UI* createUI()
{
    return new UIAmbiHoaDecoder();
}

END_NAMESPACE_DISTRHO
