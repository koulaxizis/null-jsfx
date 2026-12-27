/*
 * NULL JSFX - Ambi HOA Binaural (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "NullUI.hpp"
#include "AmbiHoaBinauralPlugin.hpp"

START_NAMESPACE_DISTRHO

// the interface shows Order as a select (1ST 2ND 3RD), as ng_select_ctl does in the GFX; the
// parameter itself stays the JSFX's number 1 to 3
static const char* const kOrderOptions[] = { "1ST", "2ND", "3RD" };
static const SliderInfo kUiSliders[] = {
    { "Order", "order", 1.0f, 3.0f, 3.0f, "", 1.0f, kOrderOptions },
    nullhb::kSliders[1], nullhb::kSliders[2], nullhb::kSliders[3], nullhb::kSliders[4],
    nullhb::kSliders[5], nullhb::kSliders[6], nullhb::kSliders[7], nullhb::kSliders[8],
    nullhb::kSliders[9], nullhb::kSliders[10], nullhb::kSliders[11], nullhb::kSliders[12],
};

static const NullKnobsUI::Control kControls[] = {
    { 0, NullKnobsUI::kSelect, "ORDER", 0, -1, false },
    { 1, NullKnobsUI::kSelect, "DECODER", 0, -1, false },
    { 2, NullKnobsUI::kKnob, "HEAD SIZE", 0, -1, false },
    { 3, NullKnobsUI::kKnob, "ROOM", 0, -1, false },
    { 4, NullKnobsUI::kKnob, "OUTPUT", 0, -1, true },
    { 5, NullKnobsUI::kSelect, "TRACKING", 1, -1, false },
    { 6, NullKnobsUI::kSelect, "CHANNEL", 1, -1, false },
    { 7, NullKnobsUI::kKnob, "YAW CC", 1, -1, false },
    { 8, NullKnobsUI::kKnob, "PITCH CC", 1, -1, false },
    { 9, NullKnobsUI::kKnob, "ROLL CC", 1, -1, false },
    { 10, NullKnobsUI::kSelect, "RESOLUTION", 1, -1, false },
    { 11, NullKnobsUI::kSelect, "INVERT", 1, -1, false },
    { 12, NullKnobsUI::kSelect, "CENTRE", 1, -1, false },
};

class UIAmbiHoaBinaural : public NullKnobsUI
{
public:
    UIAmbiHoaBinaural()
        : NullKnobsUI({ "AMBI HOA BINAURAL", "ADVANCED", 640, 200, nullptr, 2, kUiSliders, nullhb::kNumSliders,
                        kControls, sizeof(kControls) / sizeof(kControls[0]), true }) {}

protected:
    AmbiHoaBinauralBase* plugin() const
    {
#if DISTRHO_PLUGIN_WANT_DIRECT_ACCESS
        return static_cast<AmbiHoaBinauralBase*>(static_cast<Plugin*>(getPluginInstancePointer()));
#else
        return nullptr;
#endif
    }

    // as in ambi_hoa_binaural_gfx.jsfx: from above (front up), the head turned as the tracker
    // says and the virtual speakers of the order (filled above the ears, rings below); the side
    // view; the tracker's pose
    void drawDisplay() override
    {
        AmbiHoaBinauralBase* p = plugin();
        const int order = std::max(1, std::min(3, int(std::lround(value(0)))));
        const bool maxre = value(1) >= 0.5f, track = value(5) >= 0.5f;
        const float headCm = value(2), room = value(3) / 100.0f;
        const int n = p ? p->speakers.load(std::memory_order_acquire) : 0;
        const float by = p ? p->yaw.load(std::memory_order_relaxed) : 0.0f;
        const float bp = p ? p->pitch.load(std::memory_order_relaxed) : 0.0f;
        const float br = p ? p->roll.load(std::memory_order_relaxed) : 0.0f;
        const float w = 190.0f;
        const float cx = fVX + w / 2.0f, cy = fVY + fVH / 2.0f + 4.0f, r = fVH / 2.0f - 16.0f;
        const float tx = fVX + 2.0f * w + 16.0f, tw = fVW - 2.0f * w - 16.0f;
        box(fVX, fVY, w, fVH, theme::kBackground);
        box(fVX + w + 8.0f, fVY, w, fVH, theme::kBackground);
        box(tx, fVY, tw, fVH, theme::kBackground);
        strokeWidth(1.0f);
        beginPath();
        circle(cx, cy, r);
        strokeColor(col(theme::kBorder));
        stroke();
        const float hd = by * float(M_PI) / 180.0f, dr = n > 8 ? 3.5f : 5.0f;
        for (int k = 0; k < n; ++k)
        {
            const float a = p->az[k].load(std::memory_order_relaxed) * float(M_PI) / 180.0f + hd;
            const float e = p->el[k].load(std::memory_order_relaxed);
            const float rr = r * 0.82f * std::cos(e * float(M_PI) / 180.0f);
            speaker(cx + rr * std::sin(a), cy - rr * std::cos(a), dr, e >= 0.0f, e >= 0.0f ? 1.0f : 0.6f);
        }
        const float hr = 4.0f + (headCm - 14.0f) / 6.0f * 6.0f;
        head(cx, cy, hr, std::sin(hd), -std::cos(hd));
        if (room > 0.0f)
        {
            beginPath();
            circle(cx, cy, r + 4.0f);
            strokeColor(col(theme::kAccent, 0.15f + 0.5f * room));
            stroke();
        }
        label(fVX + 6.0f, fVY + 4.0f, ALIGN_LEFT, 7.0f, 1.2f, theme::kMuted, "TOP", true);
        char buf[48];
        std::snprintf(buf, sizeof(buf), "%d VIRTUAL SPEAKERS", n);
        label(fVX + 6.0f, fVY + fVH - 14.0f, ALIGN_LEFT, 7.0f, 0.8f, theme::kMuted, buf, true);
        label(fVX + w - 6.0f, fVY + 4.0f, ALIGN_RIGHT, 7.0f, 1.2f, theme::kText,
              order == 1 ? "1ST ORDER" : order == 2 ? "2ND ORDER" : "3RD ORDER", true);

        // the side view (front right): the head pitched, the speakers by elevation
        const float sx = fVX + w + 8.0f + w / 2.0f, sy = cy, pt = bp * float(M_PI) / 180.0f;
        beginPath();
        circle(sx, sy, r);
        strokeColor(col(theme::kBorder));
        stroke();
        for (int k = 0; k < n; ++k)
        {
            const float e = p->el[k].load(std::memory_order_relaxed) * float(M_PI) / 180.0f + pt;
            const float fx = std::cos(p->az[k].load(std::memory_order_relaxed) * float(M_PI) / 180.0f);
            speaker(sx + r * 0.82f * std::cos(e) * fx, sy - r * 0.82f * std::sin(e), dr, fx >= 0.0f, fx >= 0.0f ? 1.0f : 0.45f);
        }
        head(sx, sy, hr, std::cos(pt), -std::sin(pt));
        label(fVX + w + 14.0f, fVY + 4.0f, ALIGN_LEFT, 7.0f, 1.2f, theme::kMuted, "SIDE", true);
        label(fVX + 2.0f * w + 8.0f - 6.0f, fVY + 4.0f, ALIGN_RIGHT, 7.0f, 1.2f, theme::kText, maxre ? "MAX-RE" : "BASIC", true);

        // the tracker: on or off, and the pose the field turns against
        label(tx + 6.0f, fVY + 4.0f, ALIGN_LEFT, 7.0f, 1.2f, theme::kMuted, "HEAD TRACKING", true);
        beginPath();
        circle(tx + tw - 12.0f, fVY + 8.0f, 3.5f);
        fillColor(col(track ? theme::kAccent : theme::kBorder));
        fill();
        for (int k = 0; k < 3; ++k)
        {
            const float v = k == 0 ? by : k == 1 ? bp : br, lim = k == 1 ? 90.0f : 180.0f;
            const float yy = fVY + 40.0f + float(k) * 42.0f;
            label(tx + 8.0f, yy - 12.0f, ALIGN_LEFT, 7.0f, 1.0f, theme::kMuted, k == 0 ? "YAW" : k == 1 ? "PITCH" : "ROLL", true);
            std::snprintf(buf, sizeof(buf), "%.1f deg", double(v));
            label(tx + tw - 8.0f, yy - 12.0f, ALIGN_RIGHT, 7.0f, 0.0f, track ? theme::kText : theme::kMuted, buf, true);
            box(tx + 8.0f, yy, tw - 16.0f, 4.0f, theme::kBorder);
            box(tx + tw / 2.0f - 0.5f, yy - 2.0f, 1.0f, 8.0f, theme::kMuted);
            beginPath();
            circle(tx + 8.0f + (tw - 16.0f) * (0.5f + 0.5f * v / lim), yy + 2.0f, 4.0f);
            fillColor(col(track ? theme::kAccent : theme::kMuted));
            fill();
        }
        label(tx + 8.0f, fVY + fVH - 14.0f, ALIGN_LEFT, 6.5f, 0.6f, theme::kMuted,
              track ? "THE FIELD TURNS AGAINST THE HEAD" : "OFF: NO MIDI NEEDED", true);
    }

    void formatValue(uint32_t param, float v, char* buf, size_t n) override
    {
        if (param == 2)
            std::snprintf(buf, n, "%.1f cm", double(v));
        else if (param == 3)
            std::snprintf(buf, n, "%d%%", int(std::lround(v)));
        else if (param == 4)
            std::snprintf(buf, n, "%.1f dB", double(v));
        else if (param >= 7 && param <= 9)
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

    void speaker(float x, float y, float rad, bool filled, float alpha)
    {
        beginPath();
        circle(x, y, rad);
        if (filled)
        {
            fillColor(col(theme::kAccent, alpha));
            fill();
        }
        else
        {
            strokeColor(col(theme::kAccent, alpha));
            strokeWidth(1.0f);
            stroke();
        }
    }

    // the head of radius hr with its nose 6 long in direction (nx, ny)
    void head(float x, float y, float hr, float nx, float ny)
    {
        beginPath();
        circle(x, y, hr);
        fillColor(col(theme::kMuted));
        fill();
        beginPath();
        moveTo(x + hr * nx, y + hr * ny);
        lineTo(x + (hr + 6.0f) * nx, y + (hr + 6.0f) * ny);
        strokeColor(col(theme::kMuted));
        strokeWidth(1.0f);
        stroke();
    }
};

UI* createUI()
{
    return new UIAmbiHoaBinaural();
}

END_NAMESPACE_DISTRHO
