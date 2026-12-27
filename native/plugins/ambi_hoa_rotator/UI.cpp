/*
 * NULL JSFX - Ambi HOA Rotator (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "NullUI.hpp"
#include "AmbiHoaRotatorPlugin.hpp"

START_NAMESPACE_DISTRHO

// the interface shows Order as a select (1ST 2ND 3RD), as ng_select_ctl does in the GFX; the
// parameter itself stays the JSFX's number 1 to 3
static const char* const kOrderOptions[] = { "1ST", "2ND", "3RD" };
static const SliderInfo kUiSliders[] = {
    { "Order", "order", 1.0f, 3.0f, 3.0f, "", 1.0f, kOrderOptions },
    nullhr::kSliders[1], nullhr::kSliders[2], nullhr::kSliders[3], nullhr::kSliders[4],
    nullhr::kSliders[5], nullhr::kSliders[6], nullhr::kSliders[7], nullhr::kSliders[8],
    nullhr::kSliders[9], nullhr::kSliders[10], nullhr::kSliders[11], nullhr::kSliders[12],
    nullhr::kSliders[13], nullhr::kSliders[14], nullhr::kSliders[15],
};

static const NullKnobsUI::Control kControls[] = {
    { 0, NullKnobsUI::kSelect, "ORDER", 0, -1, false },
    { 1, NullKnobsUI::kKnob, "YAW", 0, -1, true },
    { 2, NullKnobsUI::kKnob, "PITCH", 0, -1, true },
    { 3, NullKnobsUI::kKnob, "ROLL", 0, -1, true },
    { 4, NullKnobsUI::kSelect, "MIRROR", 0, -1, false },
    { 7, NullKnobsUI::kKnob, "OUTPUT", 0, -1, true },
    { 5, NullKnobsUI::kSelect, "INPUT", 1, -1, false },
    { 6, NullKnobsUI::kSelect, "OUTPUT FMT", 1, -1, false },
    { 8, NullKnobsUI::kSelect, "TRACKING", 1, -1, false },
    { 9, NullKnobsUI::kSelect, "CHANNEL", 1, -1, false },
    { 13, NullKnobsUI::kSelect, "RESOLUTION", 1, -1, false },
    { 10, NullKnobsUI::kKnob, "YAW CC", 2, -1, false },
    { 11, NullKnobsUI::kKnob, "PITCH CC", 2, -1, false },
    { 12, NullKnobsUI::kKnob, "ROLL CC", 2, -1, false },
    { 14, NullKnobsUI::kSelect, "INVERT", 2, -1, false },
    { 15, NullKnobsUI::kSelect, "CENTRE", 2, -1, false },
};

class UIAmbiHoaRotator : public NullKnobsUI
{
public:
    UIAmbiHoaRotator()
        : NullKnobsUI({ "AMBI HOA ROTATOR", "ADVANCED", 640, 200, nullptr, 3, kUiSliders, nullhr::kNumSliders,
                        kControls, sizeof(kControls) / sizeof(kControls[0]), true }) {}

protected:
    AmbiHoaRotatorBase* plugin() const
    {
#if DISTRHO_PLUGIN_WANT_DIRECT_ACCESS
        return static_cast<AmbiHoaRotatorBase*>(static_cast<Plugin*>(getPluginInstancePointer()));
#else
        return nullptr;
#endif
    }

    // as in ambi_hoa_rotator_gfx.jsfx: the field after the rotation from above and from the
    // side, then the turn (the sliders, and the head's pose while tracking)
    void drawDisplay() override
    {
        AmbiHoaRotatorBase* p = plugin();
        const int order = std::max(1, std::min(3, int(std::lround(value(0)))));
        const bool fin = value(5) >= 0.5f, fout = value(6) >= 0.5f, track = value(8) >= 0.5f;
        const int mirror = int(std::lround(value(4)));
        double fe[96] {};
        const double mx = p ? nullfv::energy(p->field, (order + 1) * (order + 1), fe) : 0.0;
        const float w = 200.0f, r = fVH / 2.0f - 18.0f;
        const float tx = fVX + 2.0f * w + 16.0f, tw = fVW - 2.0f * w - 16.0f;
        box(fVX, fVY, w, fVH, theme::kBackground);
        box(fVX + w + 8.0f, fVY, w, fVH, theme::kBackground);
        box(tx, fVY, tw, fVH, theme::kBackground);
        ring(fe, 0, fVX + w / 2.0f, fVY + fVH / 2.0f + 4.0f, r, mx, false);
        ring(fe, 48, fVX + w + 8.0f + w / 2.0f, fVY + fVH / 2.0f + 4.0f, r, mx, true);
        label(fVX + 6.0f, fVY + 4.0f, ALIGN_LEFT, 7.0f, 1.2f, theme::kMuted, "TOP", true);
        label(fVX + w + 14.0f, fVY + 4.0f, ALIGN_LEFT, 7.0f, 1.2f, theme::kMuted, "SIDE", true);
        label(fVX + w - 6.0f, fVY + 4.0f, ALIGN_RIGHT, 7.0f, 1.2f, theme::kText,
              order == 1 ? "1ST ORDER" : order == 2 ? "2ND ORDER" : "3RD ORDER", true);
        label(fVX + 2.0f * w + 8.0f - 6.0f, fVY + 4.0f, ALIGN_RIGHT, 7.0f, 1.0f, theme::kText,
              fin ? (fout ? "N3D > N3D" : "N3D > AMBIX") : (fout ? "AMBIX > N3D" : "AMBIX > AMBIX"), true);
        label(tx + 6.0f, fVY + 4.0f, ALIGN_LEFT, 7.0f, 1.2f, theme::kMuted, "TURN", true);
        beginPath();
        circle(tx + tw - 12.0f, fVY + 8.0f, 3.5f);
        fillColor(col(track ? theme::kAccent : theme::kBorder));
        fill();
        const float hy = p ? p->yaw.load(std::memory_order_relaxed) : 0.0f;
        const float hp = p ? p->pitch.load(std::memory_order_relaxed) : 0.0f;
        const float hr = p ? p->roll.load(std::memory_order_relaxed) : 0.0f;
        char buf[48];
        for (int k = 0; k < 3; ++k)
        {
            const float v = value(uint32_t(1 + k)), h = k == 0 ? hy : k == 1 ? hp : hr, lim = k == 1 ? 90.0f : 180.0f;
            const float yy = fVY + 40.0f + float(k) * 42.0f;
            label(tx + 8.0f, yy - 12.0f, ALIGN_LEFT, 7.0f, 1.0f, theme::kMuted, k == 0 ? "YAW" : k == 1 ? "PITCH" : "ROLL", true);
            if (track)
                std::snprintf(buf, sizeof(buf), "%d / HEAD %.0f", int(std::lround(v)), double(h));
            else
                std::snprintf(buf, sizeof(buf), "%d deg", int(std::lround(v)));
            label(tx + tw - 8.0f, yy - 12.0f, ALIGN_RIGHT, 7.0f, 0.0f, theme::kText, buf, true);
            box(tx + 8.0f, yy, tw - 16.0f, 4.0f, theme::kBorder);
            beginPath();
            circle(tx + 8.0f + (tw - 16.0f) * (0.5f + 0.5f * v / lim), yy + 2.0f, 4.0f);
            fillColor(col(theme::kAccent));
            fill();
            if (track)
            {
                beginPath();
                circle(tx + 8.0f + (tw - 16.0f) * (0.5f + 0.5f * std::max(-1.0f, std::min(1.0f, h / lim))), yy + 2.0f, 3.0f);
                strokeColor(col(theme::kMuted));
                strokeWidth(1.0f);
                stroke();
            }
        }
        if (mirror >= 1)
            label(tx + 8.0f, fVY + fVH - 14.0f, ALIGN_LEFT, 6.5f, 0.6f, theme::kMuted,
                  mirror == 1 ? "MIRROR L-R" : mirror == 2 ? "MIRROR F-B" : "MIRROR U-D", true);
    }

    void formatValue(uint32_t param, float v, char* buf, size_t n) override
    {
        if (param >= 1 && param <= 3)
            std::snprintf(buf, n, "%d deg", int(std::lround(v)));
        else if (param == 7)
            std::snprintf(buf, n, "%.1f dB", double(v));
        else if (param >= 10 && param <= 12)
            std::snprintf(buf, n, "CC %d", int(std::lround(v)));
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
};

UI* createUI()
{
    return new UIAmbiHoaRotator();
}

END_NAMESPACE_DISTRHO
