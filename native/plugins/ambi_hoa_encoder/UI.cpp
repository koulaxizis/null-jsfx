/*
 * NULL JSFX - Ambi HOA Encoder (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "NullUI.hpp"
#include "AmbiHoaEncoderPlugin.hpp"

START_NAMESPACE_DISTRHO

// the interface shows Order as a select (1ST 2ND 3RD), as ng_select_ctl does in the GFX; the
// parameter itself stays the JSFX's number 1 to 3
static const char* const kOrderOptions[] = { "1ST", "2ND", "3RD" };
static const SliderInfo kUiSliders[] = {
    { "Order", "order", 1.0f, 3.0f, 3.0f, "", 1.0f, kOrderOptions },
    nullhe::kSliders[1], nullhe::kSliders[2], nullhe::kSliders[3], nullhe::kSliders[4],
    nullhe::kSliders[5], nullhe::kSliders[6],
};

static const NullKnobsUI::Control kControls[] = {
    { 0, NullKnobsUI::kSelect, "ORDER", 0, -1, false },
    { 1, NullKnobsUI::kSelect, "INPUT", 0, -1, false },
    { 2, NullKnobsUI::kKnob, "AZIMUTH", 0, -1, true },
    { 3, NullKnobsUI::kKnob, "ELEVATION", 0, -1, true },
    { 4, NullKnobsUI::kKnob, "WIDTH", 0, -1, false },
    { 5, NullKnobsUI::kKnob, "SPREAD", 0, -1, false },
    { 6, NullKnobsUI::kKnob, "OUTPUT", 0, -1, true },
};

class UIAmbiHoaEncoder : public NullKnobsUI
{
public:
    UIAmbiHoaEncoder()
        : NullKnobsUI({ "AMBI HOA ENCODER", "ADVANCED", 560, 170, nullptr, 1, kUiSliders, nullhe::kNumSliders,
                        kControls, sizeof(kControls) / sizeof(kControls[0]), false }) {}

protected:
    AmbiHoaEncoderBase* plugin() const
    {
#if DISTRHO_PLUGIN_WANT_DIRECT_ACCESS
        return static_cast<AmbiHoaEncoderBase*>(static_cast<Plugin*>(getPluginInstancePointer()));
#else
        return nullptr;
#endif
    }

    // as in ambi_hoa_encoder_gfx.jsfx: from above (front up), the horizon, the head and the
    // source (two in Stereo) with a halo as wide as Spread; from the side, the elevation; the
    // gains of each input into the 16 channels as bars, by degree
    void drawDisplay() override
    {
        AmbiHoaEncoderBase* p = plugin();
        const int order = std::max(1, std::min(3, int(std::lround(value(0)))));
        const bool stereo = value(1) >= 0.5f;
        const float az = value(2), el = value(3), width = value(4), spread = value(5) / 100.0f;
        const float w = 150.0f;
        const float cx = fVX + w / 2.0f, cy = fVY + fVH / 2.0f + 4.0f, r = fVH / 2.0f - 12.0f;
        const float bx0 = fVX + w + 116.0f, bww = fVW - w - 116.0f;
        box(fVX, fVY, w, fVH, theme::kBackground);
        box(fVX + w + 8.0f, fVY, 100.0f, fVH, theme::kBackground);
        box(bx0, fVY, bww, fVH, theme::kBackground);
        strokeWidth(1.0f);
        beginPath();
        circle(cx, cy, r);
        moveTo(cx - r, cy);
        lineTo(cx + r, cy);
        moveTo(cx, cy - r);
        lineTo(cx, cy + r);
        strokeColor(col(theme::kBorder));
        stroke();
        head(cx, cy, 0.0f, -1.0f);
        const float rr = r * std::cos(el * float(M_PI) / 180.0f);
        for (int i = 0; i < (stereo ? 2 : 1); ++i)
        {
            const float a = (stereo ? az + width / 2.0f * float(2 * i - 1) : az) * float(M_PI) / 180.0f;
            const float x = cx + rr * std::sin(a), y = cy - rr * std::cos(a);
            if (spread > 0.0f)
            {
                beginPath();
                circle(x, y, 3.5f + 22.0f * spread);
                strokeColor(col(theme::kAccent, 0.35f));
                stroke();
            }
            dot(x, y);
            if (stereo)
                label(x + 6.0f, y - 10.0f, ALIGN_LEFT, 6.5f, 0.5f, theme::kAccent, i ? "R" : "L", true);
        }
        label(fVX + 6.0f, fVY + 4.0f, ALIGN_LEFT, 7.0f, 1.2f, theme::kMuted, "TOP", true);

        // the side view (front right): a half circle from straight below to straight above
        const float sx = fVX + w + 8.0f + 22.0f, sy = cy, sr = r - 4.0f;
        beginPath();
        arc(sx, sy, sr, -float(M_PI) / 2.0f, float(M_PI) / 2.0f, CW);
        strokeColor(col(theme::kBorder));
        strokeWidth(1.0f);
        stroke();
        head(sx, sy, 1.0f, 0.0f);
        const float pe = el * float(M_PI) / 180.0f;
        dot(sx + sr * std::cos(pe), sy - sr * std::sin(pe));
        label(fVX + w + 14.0f, fVY + 4.0f, ALIGN_LEFT, 7.0f, 1.2f, theme::kMuted, "SIDE", true);

        // the gains (signed, 0 in the middle; Mono shows the one source)
        const float bw = (bww - 16.0f) / 16.0f, bx = bx0 + 8.0f, bh = fVH - 40.0f, by = fVY + 20.0f, mid = by + bh / 2.0f;
        label(bx0 + 6.0f, fVY + 4.0f, ALIGN_LEFT, 7.0f, 1.2f, theme::kMuted, "CHANNELS", true);
        label(bx0 + bww - 6.0f, fVY + 4.0f, ALIGN_RIGHT, 7.0f, 1.2f, theme::kText,
              order == 1 ? "1ST ORDER" : order == 2 ? "2ND ORDER" : "3RD ORDER", true);
        beginPath();
        moveTo(bx - 2.0f, mid);
        lineTo(bx + 16.0f * bw, mid);
        strokeColor(col(theme::kBorder));
        stroke();
        for (int k = 0; k < 16; ++k)
        {
            const float bxk = bx + float(k) * bw;
            const int l = k < 1 ? 0 : k < 4 ? 1 : k < 9 ? 2 : 3;
            if (k == 1 || k == 4 || k == 9)
            {
                beginPath();
                moveTo(bxk - 1.0f, by);
                lineTo(bxk - 1.0f, by + bh);
                strokeColor(col(theme::kBorder));
                stroke();
            }
            const float gl = p ? p->gainL[k].load(std::memory_order_relaxed) : 0.0f;
            const float gr = p ? p->gainR[k].load(std::memory_order_relaxed) : 0.0f;
            float v = std::max(-1.0f, std::min(1.0f, (stereo ? gl : 2.0f * gl) / 2.0f));
            const float bwk = stereo ? (bw - 3.0f) / 2.0f : bw - 3.0f;
            box(bxk + 1.0f, mid - std::max(0.0f, v) * bh / 2.0f, bwk, std::fabs(v) * bh / 2.0f, theme::kAccent);
            if (stereo)
            {
                v = std::max(-1.0f, std::min(1.0f, gr / 2.0f));
                box(bxk + 1.0f + bwk, mid - std::max(0.0f, v) * bh / 2.0f, bwk, std::fabs(v) * bh / 2.0f, theme::kText);
            }
            if (k == 0 || k == 1 || k == 4 || k == 9)
                label(bxk + 2.0f, by + bh + 6.0f, ALIGN_LEFT, 6.5f, 0.0f, l <= order ? theme::kMuted : theme::kBorder,
                      k == 0 ? "0" : k == 1 ? "1" : k == 4 ? "2" : "3", true);
        }
    }

    void formatValue(uint32_t param, float v, char* buf, size_t n) override
    {
        if (param >= 2 && param <= 4)
            std::snprintf(buf, n, "%d deg", int(std::lround(v)));
        else if (param == 5)
            std::snprintf(buf, n, "%d%%", int(std::lround(v)));
        else if (param == 6)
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

    // the head (radius 7) with its nose 5 long in direction (nx, ny)
    void head(float x, float y, float nx, float ny)
    {
        beginPath();
        circle(x, y, 7.0f);
        fillColor(col(theme::kMuted));
        fill();
        beginPath();
        moveTo(x + 7.0f * nx, y + 7.0f * ny);
        lineTo(x + 12.0f * nx, y + 12.0f * ny);
        strokeColor(col(theme::kMuted));
        strokeWidth(1.0f);
        stroke();
    }

    void dot(float x, float y)
    {
        beginPath();
        circle(x, y, 3.5f);
        fillColor(col(theme::kAccent));
        fill();
    }
};

UI* createUI()
{
    return new UIAmbiHoaEncoder();
}

END_NAMESPACE_DISTRHO
