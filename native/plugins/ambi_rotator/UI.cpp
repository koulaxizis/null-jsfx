/*
 * NULL JSFX - Ambi Rotator (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "NullUI.hpp"
#include "AmbiRotatorPlugin.hpp"

START_NAMESPACE_DISTRHO

static const NullKnobsUI::Control kControls[] = {
    { 0, NullKnobsUI::kKnob, "YAW", 0, -1, true },
    { 1, NullKnobsUI::kKnob, "PITCH", 0, -1, true },
    { 2, NullKnobsUI::kKnob, "ROLL", 0, -1, true },
    { 3, NullKnobsUI::kSelect, "MIRROR", 0, -1, false },
    { 6, NullKnobsUI::kKnob, "OUTPUT", 0, -1, true },
    { 4, NullKnobsUI::kSelect, "INPUT", 1, -1, false },
    { 5, NullKnobsUI::kSelect, "OUTPUT FMT", 1, -1, false },
    { 7, NullKnobsUI::kSelect, "TRACKING", 1, -1, false },
    { 8, NullKnobsUI::kSelect, "CHANNEL", 1, -1, false },
    { 12, NullKnobsUI::kSelect, "RESOLUTION", 1, -1, false },
    { 9, NullKnobsUI::kKnob, "YAW CC", 2, -1, false },
    { 10, NullKnobsUI::kKnob, "PITCH CC", 2, -1, false },
    { 11, NullKnobsUI::kKnob, "ROLL CC", 2, -1, false },
    { 13, NullKnobsUI::kSelect, "INVERT", 2, -1, false },
    { 14, NullKnobsUI::kSelect, "CENTRE", 2, -1, false },
};

class UIAmbiRotator : public NullKnobsUI
{
public:
    UIAmbiRotator()
        : NullKnobsUI({ "AMBI ROTATOR", "ADVANCED", 480, 150, nullptr, 3, nullar::kSliders, nullar::kNumSliders,
                        kControls, sizeof(kControls) / sizeof(kControls[0]), true }) {}

protected:
    AmbiRotatorBase* plugin() const
    {
#if DISTRHO_PLUGIN_WANT_DIRECT_ACCESS
        return static_cast<AmbiRotatorBase*>(static_cast<Plugin*>(getPluginInstancePointer()));
#else
        return nullptr;
#endif
    }

    // as in ambi_rotator_gfx.jsfx: the turned scene from above, from the side and from behind:
    // where its front (the dot) and its top (the thin line) now point
    void drawDisplay() override
    {
        // the rotation of a direction (x front, y left, z up), as the DSP builds it
        const float ay = -value(0) * float(M_PI) / 180.0f, ap = value(1) * float(M_PI) / 180.0f,
                    ar = value(2) * float(M_PI) / 180.0f;
        const float cy = std::cos(ay), sy = std::sin(ay), cp = std::cos(ap), sp = std::sin(ap);
        const float cr = std::cos(ar), sr = std::sin(ar);
        const float r00 = cy * cp, r02 = -cy * sp * cr - sy * sr;
        const float r10 = sy * cp, r12 = -sy * sp * cr + cy * sr;
        const float r20 = sp, r22 = cp * cr;
        const int mirror = int(std::lround(value(3)));
        const bool fin = value(4) >= 0.5f, fout = value(5) >= 0.5f;

        const float w = (fVW - 16.0f) / 3.0f;
        const float r = std::min(w, fVH) / 2.0f - 16.0f;
        static const char* const kView[3] = { "TOP", "SIDE", "BACK" };
        strokeWidth(1.0f);
        for (int i = 0; i < 3; ++i)
        {
            const float x0 = fVX + float(i) * (w + 8.0f);
            const float cx = x0 + w / 2.0f, cyy = fVY + fVH / 2.0f + 6.0f;
            box(x0, fVY, w, fVH, theme::kBackground);
            beginPath();
            circle(cx, cyy, r);
            strokeColor(col(theme::kBorder));
            stroke();
            beginPath();
            circle(cx, cyy, 6.0f);
            fillColor(col(theme::kMuted));
            fill();
            // screen axes per view: top (x up, y left), side (x right, z up), back (y left, z up)
            const float fx = i == 1 ? r00 : -r10, fy = i == 0 ? -r00 : -r20;
            const float ux = i == 1 ? r02 : -r12, uy = i == 0 ? -r02 : -r22;
            beginPath();
            moveTo(cx, cyy);
            lineTo(cx + ux * r * 0.7f, cyy + uy * r * 0.7f);
            strokeColor(col(theme::kMuted));
            stroke();
            beginPath();
            moveTo(cx, cyy);
            lineTo(cx + fx * r, cyy + fy * r);
            strokeColor(col(theme::kAccent));
            stroke();
            beginPath();
            circle(cx + fx * r, cyy + fy * r, 4.0f);
            fillColor(col(theme::kAccent));
            fill();
            label(x0 + 6.0f, fVY + 4.0f, ALIGN_LEFT, 7.0f, 1.2f, theme::kMuted, kView[i], true);
        }
        label(fVX + fVW - 6.0f, fVY + 4.0f, ALIGN_RIGHT, 7.0f, 1.0f, theme::kText,
              fin ? (fout ? "FUMA > FUMA" : "FUMA > AMBIX") : (fout ? "AMBIX > FUMA" : "AMBIX > AMBIX"), true);
        if (value(7) >= 0.5f)
        {
            AmbiRotatorBase* p = plugin();
            char buf[48];
            std::snprintf(buf, sizeof(buf), "HEAD %.0f / %.0f / %.0f", p ? double(p->yaw.load(std::memory_order_relaxed)) : 0.0,
                          p ? double(p->pitch.load(std::memory_order_relaxed)) : 0.0, p ? double(p->roll.load(std::memory_order_relaxed)) : 0.0);
            label(fVX + 6.0f, fVY + fVH - 14.0f, ALIGN_LEFT, 7.0f, 1.0f, theme::kAccent, buf, true);
        }
        if (mirror >= 1)
            label(fVX + fVW - 6.0f, fVY + fVH - 14.0f, ALIGN_RIGHT, 7.0f, 1.0f, theme::kMuted,
                  mirror == 1 ? "MIRROR L-R" : mirror == 2 ? "MIRROR F-B" : "MIRROR U-D", true);
    }

    void formatValue(uint32_t param, float v, char* buf, size_t n) override
    {
        if (param <= 2)
            std::snprintf(buf, n, "%d deg", int(std::lround(v)));
        else if (param == 6)
            std::snprintf(buf, n, "%.1f dB", double(v));
        else if (param >= 9 && param <= 11)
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
};

UI* createUI()
{
    return new UIAmbiRotator();
}

END_NAMESPACE_DISTRHO
