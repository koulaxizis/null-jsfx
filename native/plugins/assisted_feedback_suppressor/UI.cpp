/*
 * NULL JSFX - Assisted Feedback Suppressor (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "NullUI.hpp"
#include "AssistedFeedbackSuppressorSliders.hpp"

START_NAMESPACE_DISTRHO

static const NullKnobsUI::Control kControls[] = {
    { 0, NullKnobsUI::kSelect, "LEARN", 0, -1, false },
    { 1, NullKnobsUI::kSelect, "LIVE", 0, -1, false },
    { 2, NullKnobsUI::kSelect, "MODE", 0, -1, false },
    { 3, NullKnobsUI::kKnob, "SENSITIVITY", 0, -1, false },
    { 4, NullKnobsUI::kKnob, "MAX DEPTH", 0, -1, false },
    { 5, NullKnobsUI::kSelect, "WIDTH", 0, -1, false },
    { 6, NullKnobsUI::kSelect, "LIFT", 1, -1, false },
    { 7, NullKnobsUI::kKnob, "LOW LIMIT", 1, -1, false },
    { 8, NullKnobsUI::kKnob, "HIGH LIMIT", 1, -1, false },
    { 9, NullKnobsUI::kSelect, "CLEAR", 1, -1, false },
    { 10, NullKnobsUI::kSelect, "LINK", 1, -1, false },
    { 11, NullKnobsUI::kKnob, "OUTPUT", 1, -1, true },
};

class UIAssistedFeedbackSuppressor : public NullKnobsUI
{
public:
    UIAssistedFeedbackSuppressor()
        : NullKnobsUI({ "FEEDBACK SUPPRESSOR", "ASSISTED", 640, 300, nullptr, 2, nullafs::kSliders, nullafs::kNumSliders,
                        kControls, sizeof(kControls) / sizeof(kControls[0]), true })
    {
    }

protected:
    static constexpr int kCols = 558;
    int fWrites = -1;

    AssistedFeedbackSuppressorBase* plugin() const
    {
#if DISTRHO_PLUGIN_WANT_DIRECT_ACCESS
        auto* p = static_cast<Plugin*>(getPluginInstancePointer());
        return p ? static_cast<AssistedFeedbackSuppressorBase*>(p) : nullptr;
#else
        return nullptr;
#endif
    }

    // When Learn stops (or Clear), the plugin moves Clear and the Learned sliders itself, as the
    // JSFX writes them in its code. The host does not know yet: tell it, so automation, undo and
    // the host's own view of the parameters follow. Clear goes back to Off at once.
    void syncWrites(AssistedFeedbackSuppressorBase* p)
    {
        const int w = p->view.writes.load(std::memory_order_acquire);
        if (fWrites >= 0 && w != fWrites && value(9) != 0.0f)
            tell(9, 0.0f);
        fWrites = w;
        for (uint32_t i = 12; i < nullafs::kNumSliders; ++i)
        {
            const float v = p->rawValue(i);
            if (v != value(i))
                tell(i, v);
        }
    }

    void tell(uint32_t i, float v)
    {
        editParameter(i, true);
        setParameterValue(i, v);
        editParameter(i, false);
        parameterChanged(i, v);
    }

    void line(float x0, float y0, float x1, float y1, uint32_t rgb, float alpha)
    {
        beginPath();
        moveTo(x0, y0);
        lineTo(x1, y1);
        strokeColor(col(rgb, alpha));
        strokeWidth(1.0f);
        stroke();
    }

    void box(float x, float y, float w, float h, uint32_t rgb, float alpha)
    {
        beginPath();
        rect(x, y, w, h);
        fillColor(col(rgb, alpha));
        fill();
    }

    // as the @gfx of assisted_feedback_suppressor_gfx.jsfx: the state line, the spectrum with the
    // notches marked, the notch curve and the list
    void drawDisplay() override
    {
        AssistedFeedbackSuppressorBase* p = plugin();
        nullafs::View* v = p ? &p->view : nullptr;
        if (p)
            syncWrites(p);
        char buf[64];
        const bool dual = value(10) >= 0.5f;
        const int live = int(std::lround(value(1)));
        float freq[nullafs::kSlots] = {}, depth[nullafs::kSlots] = {}, target[nullafs::kSlots] = {};
        if (v)
            for (int k = 0; k < nullafs::kSlots; ++k)
            {
                freq[k] = v->freq[k];
                depth[k] = v->depth[k];
                target[k] = v->target[k];
            }

        // the state line: Learn shows RAISE (raise the gain slowly) or HOLD (a notch was just
        // set: hold the gain for two seconds); otherwise how many notches play
        int nf = 0, nl = 0;
        for (int k = 0; k < nullafs::kSlots; ++k)
            if (target[k] < 0.0f)
                ++(k < 12 ? nf : nl);
        if (v && v->learning.load(std::memory_order_relaxed))
        {
            const bool hold = v->hold.load(std::memory_order_relaxed) != 0;
            const uint32_t c = hold ? theme::kText : theme::kAccent;
            beginPath();
            circle(40.0f, 72.0f, 5.0f);
            if (hold)
            {
                fillColor(col(c));
                fill();
            }
            else
            {
                strokeColor(col(c));
                strokeWidth(1.0f);
                stroke();
            }
            label(52.0f, 72.0f, ALIGN_LEFT, 7.5f, 1.5f, c, hold ? "HOLD THE GAIN" : "RAISE THE GAIN SLOWLY", true);
        }
        else
            label(34.0f, 72.0f, ALIGN_LEFT, 7.5f, 1.5f, theme::kMuted, value(12) >= 0.5f ? "LEARNED" : "NOT LEARNED", true);
        std::snprintf(buf, sizeof(buf), "FIXED %d/12   LIVE %d/%d   %s", nf, nl, dual ? 24 : 12,
                      live == 0 ? "LIVE OFF" : live == 2 ? "FROZEN" : value(2) >= 0.5f ? "MUSIC" : "SPEECH");
        label(606.0f, 72.0f, ALIGN_RIGHT, 7.5f, 1.5f, theme::kMuted, buf, true);

        // the spectrum: 20 Hz to 20 kHz (log), 0 to -100 dB, with a mark at each notch
        setPlot(52.0f, 86.0f, 558.0f, 108.0f);
        for (float d = 10.0f; d <= 10000.0f; d *= 10.0f)
            for (int m = 1; m <= 9; ++m)
            {
                const float f = float(m) * d;
                if (f < 20.0f || f > 20000.0f)
                    continue;
                const float x = std::floor(freqX(f)) + 0.5f;
                line(x, fPY, x, fPY + fPH, theme::kBorder, m == 1 ? 1.0f : 0.5f);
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
            line(fPX, y, fPX + fPW, y, db == 0.0f ? theme::kTrackHover : theme::kBorder, db == 0.0f ? 1.0f : 0.6f);
            std::snprintf(buf, sizeof(buf), "%d", int(db));
            label(fPX - 5.0f, y, ALIGN_RIGHT, 8.0f, 0.0f, theme::kMuted, buf);
        }
        const float lo = value(7), hi = std::fmax(value(7), value(8));
        float x = freqX(lo);
        if (x > fPX)
            box(fPX, fPY, x - fPX, fPH, theme::kBackground, 0.55f);
        x = freqX(std::fmin(20000.0f, hi));
        if (x < fPX + fPW)
            box(x, fPY, fPX + fPW - x, fPH, theme::kBackground, 0.55f);
        static float xs[kCols], ys[kCols];
        if (v)
        {
            const int nb = v->n.load(std::memory_order_relaxed) / 2 + 1;
            const double df = v->df.load(std::memory_order_relaxed);
            for (int c = 0; c < kCols; ++c)
            {
                // the loudest bin under the column, or the two nearest bins interpolated
                const double f0 = 20.0 * std::pow(1000.0, double(c) / kCols);
                const double f1 = 20.0 * std::pow(1000.0, double(c + 1) / kCols);
                const double k0 = f0 / df, k1 = std::min(double(nb - 1), f1 / df);
                int a = int(std::ceil(k0));
                const int b = int(std::floor(k1));
                double pw = 0.0;
                if (a <= b)
                    for (; a <= b; ++a)
                        pw = std::max(pw, double(v->spec[0][a]));
                else
                {
                    const double kc = std::min(double(nb - 2), (k0 + k1) * 0.5);
                    const int i = int(std::floor(kc));
                    pw = v->spec[0][i] + (v->spec[0][i + 1] - v->spec[0][i]) * (kc - i);
                }
                xs[c] = fPX + fPW * (float(c) + 0.5f) / float(kCols);
                ys[c] = linY(float(10.0 * std::log10(pw + 1e-20)), -100.0f, 0.0f);
            }
            curve(xs, ys, kCols, fPY + fPH);
        }
        for (int k = 0; k < nullafs::kSlots; ++k)
            if (depth[k] < 0.0f)
            {
                const float mx = std::floor(freqX(freq[k])) + 0.5f;
                line(mx, fPY, mx, fPY + fPH, k < 12 ? theme::kText : theme::kAccent, k < 24 ? 0.9f : 0.5f);
            }

        // the notch curve: 0 to -24 dB, the left channel (and the right one fainter in Dual Mono)
        setPlot(52.0f, 214.0f, 558.0f, 34.0f);
        line(fPX, fPY, fPX + fPW, fPY, theme::kBorder, 0.6f);
        line(fPX, fPY + fPH, fPX + fPW, fPY + fPH, theme::kBorder, 0.6f);
        label(fPX - 5.0f, fPY, ALIGN_RIGHT, 8.0f, 0.0f, theme::kMuted, "0");
        label(fPX - 5.0f, fPY + fPH, ALIGN_RIGHT, 8.0f, 0.0f, theme::kMuted, "-24");
        const double sr = v ? double(v->sampleRate.load(std::memory_order_relaxed)) : 48000.0;
        static const double kBw[] = { 0.2, 0.1, 0.05, 0.025 };
        const double bw = kBw[std::min(3, std::max(0, int(std::lround(value(5)))))];
        const double qw = std::sqrt(std::pow(2.0, bw)) / (std::pow(2.0, bw) - 1.0);
        for (int ch = 0; ch < (dual ? 2 : 1); ++ch)
        {
            for (int c = 0; c < kCols; ++c)
            {
                const double f = std::min(0.5 * sr, 20.0 * std::pow(1000.0, (c + 0.5) / kCols));
                double db = 0.0;
                for (int i = 0; i < 24; ++i)
                {
                    const int k = ch && i >= 12 ? i + 12 : i;
                    if (depth[k] < 0.0f)
                        db += peakDb(f, std::min(double(freq[k]), 0.45 * sr), std::min(qw, freq[k] / 3.0), depth[k], sr);
                }
                xs[c] = fPX + fPW * (float(c) + 0.5f) / float(kCols);
                ys[c] = linY(float(std::max(-24.0, std::min(0.0, db))), -24.0f, 0.0f);
            }
            beginPath();
            moveTo(xs[0], ys[0]);
            for (int c = 1; c < kCols; ++c)
                lineTo(xs[c], ys[c]);
            strokeColor(col(ch ? theme::kMuted : theme::kText));
            strokeWidth(1.0f);
            stroke();
        }

        // the list: fixed, live (left) and live right, six rows of two columns each
        label(34.0f, 264.0f, ALIGN_LEFT, 7.5f, 1.5f, theme::kMuted, "FIXED (LEARN)", true);
        label(228.0f, 264.0f, ALIGN_LEFT, 7.5f, 1.5f, theme::kMuted, dual ? "LIVE LEFT" : "LIVE", true);
        label(422.0f, 264.0f, ALIGN_LEFT, 7.5f, 1.5f, theme::kMuted, "LIVE RIGHT", true);
        line(24.0f, 272.0f, 616.0f, 272.0f, theme::kBorder, 1.0f);
        for (int k = 0; k < nullafs::kSlots; ++k)
        {
            const int column = k / 12, j = k - column * 12;
            const float lx = 34.0f + column * 194.0f + (j >= 6 ? 96.0f : 0.0f), ly = 284.0f + (j % 6) * 11.0f;
            if (column == 2 && !dual)
            {
                if (j == 0)
                    label(lx, ly, ALIGN_LEFT, 8.0f, 0.0f, theme::kMuted, "DUAL MONO ONLY");
            }
            else if (target[k] < 0.0f || depth[k] < 0.0f)
            {
                if (freq[k] >= 1000.0f)
                    std::snprintf(buf, sizeof(buf), "%.2fk %d", double(freq[k]) / 1000.0, int(std::floor(target[k] + 0.5f)));
                else
                    std::snprintf(buf, sizeof(buf), "%d %d", int(std::floor(freq[k] + 0.5f)), int(std::floor(target[k] + 0.5f)));
                label(lx, ly, ALIGN_LEFT, 8.0f, 0.0f, column == 0 ? theme::kText : theme::kAccent, buf);
            }
            else
                label(lx, ly, ALIGN_LEFT, 8.0f, 0.0f, theme::kBorder, "-");
        }
    }

    // the gain (dB) at f of an RBJ peaking filter at f0, Q q, g dB
    static double peakDb(double f, double f0, double q, double g, double sr)
    {
        const double A = std::pow(10.0, g / 40.0), w0 = 2.0 * M_PI * f0 / sr, cw = std::cos(w0);
        const double al = std::sin(w0) / (2.0 * q), a0 = 1.0 + al / A;
        const double b0 = (1.0 + al * A) / a0, b1 = -2.0 * cw / a0, b2 = (1.0 - al * A) / a0, a1 = b1, a2 = (1.0 - al / A) / a0;
        const double w = 2.0 * M_PI * f / sr, c1 = std::cos(w), s1 = std::sin(w), c2 = std::cos(2.0 * w), s2 = std::sin(2.0 * w);
        const double nr = b0 + b1 * c1 + b2 * c2, ni = -(b1 * s1 + b2 * s2);
        const double dr = 1.0 + a1 * c1 + a2 * c2, di = -(a1 * s1 + a2 * s2);
        return 10.0 * std::log10((nr * nr + ni * ni) / (dr * dr + di * di + 1e-20) + 1e-20);
    }

    void formatValue(uint32_t param, float val, char* buf, size_t n) override
    {
        if (param == 3 || param == 4)
            std::snprintf(buf, n, "%.1f dB", double(val));
        else if (param == 7)
            std::snprintf(buf, n, "%d Hz", int(val));
        else if (param == 8)
        {
            if (val >= 10000.0f)
                std::snprintf(buf, n, "%.1f kHz", double(val) / 1000.0);
            else
                std::snprintf(buf, n, "%d Hz", int(val));
        }
        else if (param == 11)
            std::snprintf(buf, n, "%+.1f dB", double(val));
        else
            NullKnobsUI::formatValue(param, val, buf, n);
    }
};

UI* createUI()
{
    return new UIAssistedFeedbackSuppressor();
}

END_NAMESPACE_DISTRHO
