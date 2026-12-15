/*
 * NULL JSFX - Feedback Finder (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "NullUI.hpp"
#include "FeedbackFinderSliders.hpp"

START_NAMESPACE_DISTRHO

static const NullKnobsUI::Control kControls[] = {
    { 0, NullKnobsUI::kKnob, "LOW LIMIT", 0, -1, false },
    { 1, NullKnobsUI::kKnob, "HIGH LIMIT", 0, -1, false },
    { 2, NullKnobsUI::kKnob, "THRESHOLD", 0, -1, false },
    { 3, NullKnobsUI::kKnob, "RANGE", 0, -1, false },
    { 4, NullKnobsUI::kSelect, "MEMORY", 1, -1, false },
    { 5, NullKnobsUI::kSelect, "CLEAR", 1, -1, false },
    { 6, NullKnobsUI::kSelect, "INPUT", 1, -1, false },
    { 7, NullKnobsUI::kSelect, "OUTPUT", 1, -1, false },
};

class UIFeedbackFinder : public NullKnobsUI
{
public:
    UIFeedbackFinder()
        : NullKnobsUI({ "FEEDBACK FINDER", "ADVANCED", 640, 300, nullptr, 2, nullff::kSliders, nullff::kNumSliders,
                        kControls, sizeof(kControls) / sizeof(kControls[0]), true })
    {
    }

protected:
    static constexpr int kCols = 558;
    int fClears = -1;

    nullff::View* view() const
    {
#if DISTRHO_PLUGIN_WANT_DIRECT_ACCESS
        auto* p = static_cast<Plugin*>(getPluginInstancePointer());
        return p ? &static_cast<FeedbackFinderBase*>(p)->view : nullptr;
#else
        return nullptr;
#endif
    }

    // the plugin did a Clear: set Clear back to Off at once and tell the host
    void syncClear(const nullff::View* v)
    {
        const int c = v->clears.load(std::memory_order_acquire);
        if (fClears >= 0 && c != fClears && value(5) != 0.0f)
        {
            editParameter(5, true);
            setParameterValue(5, 0.0f);
            editParameter(5, false);
            parameterChanged(5, 0.0f);
        }
        fClears = c;
    }

    // as the @gfx of feedback_finder_gfx.jsfx: the spectrum (20 Hz to 20 kHz, 0 to -100 dB) with
    // the hit line and the rings marked, then the list
    void drawDisplay() override
    {
        nullff::View* v = view();
        if (v)
            syncClear(v);
        setPlot(52.0f, 66.0f, 558.0f, 118.0f);
        char buf[48];
        strokeWidth(1.0f);
        for (float d = 10.0f; d <= 10000.0f; d *= 10.0f)
            for (int m = 1; m <= 9; ++m)
            {
                const float f = float(m) * d;
                if (f < 20.0f || f > 20000.0f)
                    continue;
                const float x = std::floor(freqX(f)) + 0.5f;
                beginPath();
                moveTo(x, fPY);
                lineTo(x, fPY + fPH);
                strokeColor(col(theme::kBorder, m == 1 ? 1.0f : 0.5f));
                stroke();
                if (m == 1 || m == 2 || m == 5)
                {
                    if (f >= 1000.0f)
                        std::snprintf(buf, sizeof(buf), "%dk", int(f / 1000.0f));
                    else
                        std::snprintf(buf, sizeof(buf), "%d", int(f));
                    label(x, fPY + fPH + 9.0f, f == 20.0f ? ALIGN_LEFT : f == 20000.0f ? ALIGN_RIGHT : ALIGN_CENTER, 8.0f,
                          0.0f, theme::kMuted, buf);
                }
            }
        for (float db = 0.0f; db >= -100.0f; db -= 20.0f)
        {
            const float y = std::floor(linY(db, -100.0f, 0.0f)) + 0.5f;
            beginPath();
            moveTo(fPX, y);
            lineTo(fPX + fPW, y);
            strokeColor(db == 0.0f ? col(theme::kTrackHover) : col(theme::kBorder, 0.6f));
            stroke();
            std::snprintf(buf, sizeof(buf), "%d", int(db));
            label(fPX - 5.0f, y, ALIGN_RIGHT, 8.0f, 0.0f, theme::kMuted, buf);
        }
        // outside the limits, shaded
        const float lo = value(0), hi = std::fmax(value(0), value(1));
        float x = freqX(lo);
        if (x > fPX)
            box(fPX, fPY, x - fPX, fPH, theme::kBackground, 0.55f);
        x = freqX(std::fmin(20000.0f, hi));
        if (x < fPX + fPW)
            box(x, fPY, fPX + fPW - x, fPH, theme::kBackground, 0.55f);

        if (v)
        {
            const int nb = v->n.load(std::memory_order_relaxed) / 2 + 1;
            const double df = v->df.load(std::memory_order_relaxed);
            static float xs[kCols], ys[kCols], hy[kCols];
            for (int c = 0; c < kCols; ++c)
            {
                // the loudest bin under the column, or the two nearest bins interpolated
                const double f0 = 20.0 * std::pow(1000.0, double(c) / kCols);
                const double f1 = 20.0 * std::pow(1000.0, double(c + 1) / kCols);
                const double k0 = f0 / df, k1 = std::min(double(nb - 1), f1 / df);
                int a = int(std::ceil(k0));
                const int b = int(std::floor(k1));
                double p = 0.0;
                if (a <= b)
                    for (; a <= b; ++a)
                        p = std::max(p, double(v->spec[a]));
                else
                {
                    const double kc = std::min(double(nb - 2), (k0 + k1) * 0.5);
                    const int i = int(std::floor(kc));
                    p = v->spec[i] + (v->spec[i + 1] - v->spec[i]) * (kc - i);
                }
                const int k = std::min(nb - 2, std::max(1, int(std::floor((k0 + k1) * 0.5 + 0.5))));
                xs[c] = fPX + fPW * (float(c) + 0.5f) / float(kCols);
                ys[c] = linY(float(10.0 * std::log10(p + 1e-20)), -100.0f, 0.0f);
                hy[c] = linY(v->mean[k] + value(2), -100.0f, 0.0f);
            }
            // the hit line: where a peak becomes a hit (its neighbourhood's mean + Threshold)
            scissor(fPX, fPY, fPW, fPH);
            beginPath();
            moveTo(xs[0], hy[0]);
            for (int c = 1; c < kCols; ++c)
                lineTo(xs[c], hy[c]);
            strokeColor(col(theme::kMuted, 0.45f));
            strokeWidth(1.0f);
            stroke();
            resetScissor();
            curve(xs, ys, kCols, fPY + fPH);
        }

        // the rings on the spectrum: a numbered mark, filled while it rings, outlined while held;
        // a growing ring is drawn brightest (and bold in the list)
        nullff::Ring list[nullff::kList];
        const int n = v ? std::min(nullff::kList, v->count.load(std::memory_order_acquire)) : 0;
        for (int i = 0; i < n; ++i)
            list[i] = v->list[i];
        for (int i = 0; i < n; ++i)
        {
            const nullff::Ring& r = list[i];
            const uint32_t c = r.live && r.growth > 1.0f ? theme::kText : r.live ? theme::kAccent : theme::kMuted;
            const float mx = std::floor(freqX(r.freq)) + 0.5f, my = fPY + 6.0f;
            beginPath();
            moveTo(mx, fPY + 12.0f);
            lineTo(mx, fPY + fPH);
            strokeColor(col(c));
            strokeWidth(1.0f);
            stroke();
            beginPath();
            circle(mx, my, 6.0f);
            if (r.live)
            {
                fillColor(col(c));
                fill();
            }
            else
            {
                strokeColor(col(c));
                stroke();
            }
            std::snprintf(buf, sizeof(buf), "%d", i + 1);
            label(mx, my, ALIGN_CENTER, 7.5f, 0.0f, r.live ? theme::kBackground : theme::kText, buf, true);
        }

        // the list
        const float ty = 208.0f;
        label(34.0f, ty, ALIGN_CENTER, 7.5f, 1.5f, theme::kMuted, "#", true);
        label(54.0f, ty, ALIGN_LEFT, 7.5f, 1.5f, theme::kMuted, "FREQUENCY", true);
        label(142.0f, ty, ALIGN_LEFT, 7.5f, 1.5f, theme::kMuted, "NOTE", true);
        label(214.0f, ty, ALIGN_LEFT, 7.5f, 1.5f, theme::kMuted, "GEQ BAND", true);
        label(292.0f, ty, ALIGN_LEFT, 7.5f, 1.5f, theme::kMuted, "PEQ CUT", true);
        label(430.0f, ty, ALIGN_RIGHT, 7.5f, 1.5f, theme::kMuted, "SEEN", true);
        label(490.0f, ty, ALIGN_RIGHT, 7.5f, 1.5f, theme::kMuted, "ABOVE", true);
        label(560.0f, ty, ALIGN_RIGHT, 7.5f, 1.5f, theme::kMuted, "TREND", true);
        label(606.0f, ty, ALIGN_RIGHT, 7.5f, 1.5f, theme::kMuted, "STATE", true);
        beginPath();
        moveTo(24.0f, ty + 8.0f);
        lineTo(616.0f, ty + 8.0f);
        strokeColor(col(theme::kBorder));
        stroke();
        if (n == 0)
            label(320.0f, ty + 60.0f, ALIGN_CENTER, 8.5f, 0.5f, theme::kMuted,
                  "NOTHING RINGS. RAISE THE GAIN SLOWLY; RINGS APPEAR HERE.");
        static const char* const kNotes[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        for (int i = 0; i < n; ++i)
        {
            const nullff::Ring& r = list[i];
            const float ry = ty + 22.0f + i * 16.0f;
            const bool up = r.growth > 1.0f && r.live;
            const uint32_t c = up ? theme::kText : r.live ? theme::kAccent : theme::kMuted;
            std::snprintf(buf, sizeof(buf), "%d", i + 1);
            label(34.0f, ry, ALIGN_CENTER, 8.5f, 0.0f, c, buf, up);
            std::snprintf(buf, sizeof(buf), "%.1f Hz", double(r.freq));
            label(54.0f, ry, ALIGN_LEFT, 8.5f, 0.0f, c, buf, up);
            // the nearest note (A4 = 440 Hz) and how far from it, in cents
            const double nn = 12.0 * std::log2(std::fmax(1.0, double(r.freq)) / 440.0) + 69.0;
            const double nr = std::floor(nn + 0.5);
            const int pc = int(nr - 12.0 * std::floor(nr / 12.0));
            std::snprintf(buf, sizeof(buf), "%s%d %+d", kNotes[pc], int(std::floor(nr / 12.0)) - 1,
                          int(std::floor((nn - nr) * 100.0 + 0.5)));
            label(142.0f, ry, ALIGN_LEFT, 8.5f, 0.0f, c, buf, up);
            if (r.band >= 1000.0f)
                std::snprintf(buf, sizeof(buf), "%.3g kHz", double(r.band) / 1000.0);
            else
                std::snprintf(buf, sizeof(buf), "%g Hz", double(r.band));
            label(214.0f, ry, ALIGN_LEFT, 8.5f, 0.0f, c, buf, up);
            std::snprintf(buf, sizeof(buf), "%d Hz  Q 9  %d dB", int(std::floor(r.freq + 0.5f)), int(r.cut));
            label(292.0f, ry, ALIGN_LEFT, 8.5f, 0.0f, c, buf, up);
            std::snprintf(buf, sizeof(buf), "%d%%", int(std::floor(r.persistence * 100.0f + 0.5f)));
            label(430.0f, ry, ALIGN_RIGHT, 8.5f, 0.0f, c, buf, up);
            std::snprintf(buf, sizeof(buf), "%.1f dB", double(r.prominence));
            label(490.0f, ry, ALIGN_RIGHT, 8.5f, 0.0f, c, buf, up);
            std::snprintf(buf, sizeof(buf), "%+.1f dB/s", double(r.growth));
            label(560.0f, ry, ALIGN_RIGHT, 8.5f, 0.0f, c, buf, up);
            label(606.0f, ry, ALIGN_RIGHT, 8.5f, 0.0f, c, r.live ? (up ? "GROWS" : "RINGS") : "HELD", up);
        }
    }

    void box(float x, float y, float w, float h, uint32_t rgb, float alpha)
    {
        beginPath();
        rect(x, y, w, h);
        fillColor(col(rgb, alpha));
        fill();
    }

    void formatValue(uint32_t param, float v, char* buf, size_t n) override
    {
        if (param == 0)
            std::snprintf(buf, n, "%d Hz", int(v));
        else if (param == 1)
        {
            if (v >= 10000.0f)
                std::snprintf(buf, n, "%.1f kHz", double(v) / 1000.0);
            else
                std::snprintf(buf, n, "%d Hz", int(v));
        }
        else if (param == 2)
            std::snprintf(buf, n, "%.1f dB", double(v));
        else if (param == 3)
            std::snprintf(buf, n, "%d dB", int(v));
        else
            NullKnobsUI::formatValue(param, v, buf, n);
    }
};

UI* createUI()
{
    return new UIFeedbackFinder();
}

END_NAMESPACE_DISTRHO
