/*
 * NULL JSFX - Ambi Binaural (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "NullUI.hpp"
#include "AmbiBinauralSliders.hpp"

START_NAMESPACE_DISTRHO

static const NullKnobsUI::Control kControls[] = {
    { 0, NullKnobsUI::kSelect, "DECODER", 0, -1, false },
    { 1, NullKnobsUI::kKnob, "HEAD SIZE", 0, -1, false },
    { 2, NullKnobsUI::kKnob, "ROOM", 0, -1, false },
    { 3, NullKnobsUI::kKnob, "OUTPUT", 0, -1, true },
};

class UIAmbiBinaural : public NullKnobsUI
{
public:
    UIAmbiBinaural()
        : NullKnobsUI({ "AMBI BINAURAL", "ADVANCED", 480, 170, nullptr, 1, nullab::kSliders, nullab::kNumSliders,
                        kControls, sizeof(kControls) / sizeof(kControls[0]), false }) {}

protected:
    // as in ambi_binaural_gfx.jsfx: from above (front up), the head and the eight virtual speakers
    // of the cube; beside it the pickup pattern of one virtual speaker, which Decoder sets
    void drawDisplay() override
    {
        const bool maxre = value(0) >= 0.5f;
        const float head = value(1), room = value(2) / 100.0f;
        const float g1 = maxre ? 1.0f / std::sqrt(3.0f) : 1.0f;
        const float w = (fVW - 8.0f) / 2.0f;
        const float cx = fVX + w / 2.0f, cy = fVY + fVH / 2.0f + 4.0f, r = fVH / 2.0f - 14.0f;
        box(fVX, fVY, w, fVH, theme::kBackground);
        box(fVX + w + 8.0f, fVY, w, fVH, theme::kBackground);
        strokeWidth(1.0f);
        beginPath();
        circle(cx, cy, r);
        strokeColor(col(theme::kBorder));
        stroke();
        const float hr = 4.0f + (head - 14.0f) / 6.0f * 6.0f;
        beginPath();
        circle(cx, cy, hr);
        fillColor(col(theme::kMuted));
        fill();
        beginPath();
        moveTo(cx, cy - hr);
        lineTo(cx, cy - hr - 5.0f);
        strokeColor(col(theme::kMuted));
        stroke();
        static const float kAz[4] = { -45.0f, 45.0f, -135.0f, 135.0f };
        for (int k = 0; k < 4; ++k)
        {
            const float a = kAz[k] * float(M_PI) / 180.0f;
            const float x = cx + r * 0.82f * std::sin(a), y = cy - r * 0.82f * std::cos(a);
            beginPath();
            circle(x, y, 5.0f);
            fillColor(col(theme::kAccent));
            fill();
            beginPath();
            circle(x, y, 8.0f);
            strokeColor(col(theme::kAccent, 0.6f));
            stroke();
        }
        if (room > 0.0f)
        {
            beginPath();
            circle(cx, cy, r + 4.0f);
            strokeColor(col(theme::kAccent, 0.15f + 0.5f * room));
            stroke();
        }
        label(fVX + 6.0f, fVY + 4.0f, ALIGN_LEFT, 7.0f, 1.2f, theme::kMuted, "TOP", true);
        label(fVX + 6.0f, fVY + fVH - 14.0f, ALIGN_LEFT, 7.0f, 0.8f, theme::kMuted, "8 VIRTUAL SPEAKERS", true);

        // the pickup pattern of the front virtual speaker: 1 + 3 g1 cos(angle), the rear lobe dimmer
        const float px = fVX + w + 8.0f + w / 2.0f, py = cy, pk = r / (1.0f + 3.0f * g1);
        float x1 = 0.0f, y1 = 0.0f;
        for (int i = 0; i <= 72; ++i)
        {
            const float t = float(i) / 72.0f * 2.0f * float(M_PI);
            const float g = 1.0f + 3.0f * g1 * std::cos(t);
            const float x2 = px + std::fabs(g) * pk * std::sin(t), y2 = py - std::fabs(g) * pk * std::cos(t);
            if (i > 0)
            {
                beginPath();
                moveTo(x1, y1);
                lineTo(x2, y2);
                strokeColor(col(g >= 0.0f ? theme::kAccent : theme::kMuted));
                stroke();
            }
            x1 = x2;
            y1 = y2;
        }
        label(fVX + w + 14.0f, fVY + 4.0f, ALIGN_LEFT, 7.0f, 1.2f, theme::kMuted, "PATTERN", true);
        label(fVX + 2.0f * w + 8.0f - 6.0f, fVY + 4.0f, ALIGN_RIGHT, 7.0f, 1.2f, theme::kText, maxre ? "MAX-RE" : "BASIC", true);
    }

    void formatValue(uint32_t param, float v, char* buf, size_t n) override
    {
        if (param == 1)
            std::snprintf(buf, n, "%.1f cm", double(v));
        else if (param == 2)
            std::snprintf(buf, n, "%d%%", int(std::lround(v)));
        else if (param == 3)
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
};

UI* createUI()
{
    return new UIAmbiBinaural();
}

END_NAMESPACE_DISTRHO
