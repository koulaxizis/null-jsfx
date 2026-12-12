/*
 * NULL JSFX - Ambi Encoder (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "NullUI.hpp"
#include "AmbiEncoderPlugin.hpp"

START_NAMESPACE_DISTRHO

static const NullKnobsUI::Control kControls[] = {
    { 0, NullKnobsUI::kSelect, "INPUT", 0, -1, false },
    { 1, NullKnobsUI::kKnob, "AZIMUTH", 0, -1, true },
    { 2, NullKnobsUI::kKnob, "ELEVATION", 0, -1, true },
    { 3, NullKnobsUI::kKnob, "WIDTH", 0, -1, false },
    { 4, NullKnobsUI::kKnob, "SPREAD", 0, -1, false },
    { 5, NullKnobsUI::kKnob, "OUTPUT", 0, -1, true },
};

class UIAmbiEncoder : public NullKnobsUI
{
public:
    UIAmbiEncoder()
        : NullKnobsUI({ "AMBI ENCODER", "ADVANCED", 480, 170, nullptr, 1, nullae::kSliders, nullae::kNumSliders,
                        kControls, sizeof(kControls) / sizeof(kControls[0]), false }) {}

protected:
    AmbiEncoderBase* plugin() const
    {
#if DISTRHO_PLUGIN_WANT_DIRECT_ACCESS
        return static_cast<AmbiEncoderBase*>(static_cast<Plugin*>(getPluginInstancePointer()));
#else
        return nullptr;
#endif
    }

    // as in ambi_encoder_gfx.jsfx: from above (front up), the horizon, the head and the source
    // (two in Stereo) with a halo as wide as Spread; from the side, the elevation; the gains of
    // each input into W Y Z X as bars
    void drawDisplay() override
    {
        AmbiEncoderBase* p = plugin();
        const bool stereo = value(0) >= 0.5f;
        const float az = value(1), el = value(2), width = value(3), spread = value(4) / 100.0f;
        const float w = (fVW - 8.0f) / 2.0f;
        const float cx = fVX + w / 2.0f, cy = fVY + fVH / 2.0f + 4.0f, r = fVH / 2.0f - 12.0f;
        box(fVX, fVY, w, fVH, theme::kBackground);
        box(fVX + w + 8.0f, fVY, w, fVH, theme::kBackground);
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
        const float sx = fVX + w + 8.0f + 30.0f, sy = cy, sr = r - 4.0f;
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
        const float bx = fVX + w + 8.0f + w - 92.0f, bh = fVH - 40.0f, by = fVY + 20.0f, mid = by + bh / 2.0f;
        beginPath();
        moveTo(bx - 4.0f, mid);
        lineTo(bx + 84.0f, mid);
        strokeColor(col(theme::kBorder));
        stroke();
        static const char* const kNames[4] = { "W", "Y", "Z", "X" };
        for (int k = 0; k < 4; ++k)
        {
            const float bxk = bx + float(k) * 22.0f;
            const float gl = p ? p->gainL[k].load(std::memory_order_relaxed) : 0.0f;
            const float gr = p ? p->gainR[k].load(std::memory_order_relaxed) : 0.0f;
            float v = std::max(-1.0f, std::min(1.0f, (stereo ? gl : 2.0f * gl) / 2.0f));
            box(bxk, mid - std::max(0.0f, v) * bh / 2.0f, stereo ? 7.0f : 14.0f, std::fabs(v) * bh / 2.0f, theme::kAccent);
            if (stereo)
            {
                v = std::max(-1.0f, std::min(1.0f, gr / 2.0f));
                box(bxk + 7.0f, mid - std::max(0.0f, v) * bh / 2.0f, 7.0f, std::fabs(v) * bh / 2.0f, theme::kText);
            }
            label(bxk + 4.0f, by + bh + 6.0f, ALIGN_LEFT, 7.0f, 0.0f, theme::kMuted, kNames[k], true);
        }
    }

    void formatValue(uint32_t param, float v, char* buf, size_t n) override
    {
        if (param >= 1 && param <= 3)
            std::snprintf(buf, n, "%d deg", int(std::lround(v)));
        else if (param == 4)
            std::snprintf(buf, n, "%d%%", int(std::lround(v)));
        else if (param == 5)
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
    return new UIAmbiEncoder();
}

END_NAMESPACE_DISTRHO
