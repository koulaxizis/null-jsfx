/*
 * NULL JSFX - Violin (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * As violin_gfx.jsfx: the display holds the bow over the last 100 frames, the vibrato after a
 * note over 2 s, the note sounding, the range, and a keyboard from C3 to C8 with the note
 * sounding lit and the keys outside the range dim. Three rows of controls below.
 */

#include "NullUI.hpp"
#include "ViolinDSP.hpp"
#include "ViolinSliders.hpp"

#include <cstdio>

START_NAMESPACE_DISTRHO

static const NullKnobsUI::Control kControls[] = {
    { 0, NullKnobsUI::kSelect, "SOURCE", 0, -1, false },
    { 1, NullKnobsUI::kKnob, "SPEED", 0, -1, false },
    { 2, NullKnobsUI::kKnob, "PRESSURE", 0, -1, false },
    { 3, NullKnobsUI::kKnob, "POSITION", 0, -1, false },
    { 4, NullKnobsUI::kKnob, "BODY", 0, -1, false },
    { 5, NullKnobsUI::kKnob, "TONE", 0, -1, false },
    { 12, NullKnobsUI::kKnob, "VOLUME", 0, -1, false },
    { 15, NullKnobsUI::kSelect, "MPE", 0, -1, false },
    { 6, NullKnobsUI::kKnob, "VIBRATO", 1, -1, false },
    { 7, NullKnobsUI::kKnob, "RATE", 1, -1, false },
    { 8, NullKnobsUI::kKnob, "DELAY", 1, -1, false },
    { 9, NullKnobsUI::kKnob, "ATTACK", 1, -1, false, true },
    { 10, NullKnobsUI::kKnob, "RELEASE", 1, -1, false, true },
    { 11, NullKnobsUI::kKnob, "GLIDE", 1, -1, false },
    { 13, NullKnobsUI::kSelect, "TUNING", 1, -1, false },
    { 14, NullKnobsUI::kSelect, "ROOT", 1, -1, false },
    { 16, NullKnobsUI::kKnob, "MPE BEND", 2, -1, false },
    { 17, NullKnobsUI::kKnob, "BEND", 2, -1, false },
    { 18, NullKnobsUI::kSelect, "GLIDE BY", 2, -1, false },
    { 19, NullKnobsUI::kSelect, "ORNAMENT", 2, -1, false },
    { 20, NullKnobsUI::kSelect, "ORN KEYS", 2, -1, false },
    { 21, NullKnobsUI::kSelect, "STEP", 2, -1, false },
    { 22, NullKnobsUI::kKnob, "ORN SPEED", 2, -1, false },
};
static constexpr uint32_t kNumControls = sizeof(kControls) / sizeof(kControls[0]);

static const SliderInfo* uiSliders()
{
    static SliderInfo s[nullviolin::kNumParams];
    for (uint32_t i = 0; i < nullviolin::kNumParams; ++i)
        s[i] = nullviolin::kSliders[i];
    s[0].options = nullviolin::kSourceShort;
    s[13].options = nulltuning::kTuningShort;
    s[15].options = nullviolin::kOnShort;
    s[18].options = nullviolin::kGlideShort;
    s[19].options = nullviolin::kOrnShort;
    s[20].options = nullviolin::kOnShort;
    s[21].options = nullviolin::kStepShort;
    return s;
}

static const char* const kNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

class UIViolin : public NullKnobsUI
{
public:
    UIViolin()
        : NullKnobsUI({ "VIOLIN", "INSTRUMENTS", 560, 156, nullptr, 3, uiSliders(), nullviolin::kNumParams, kControls, kNumControls, true })
    {
    }

protected:
    static bool white(int pc) { return pc == 0 || pc == 2 || pc == 4 || pc == 5 || pc == 7 || pc == 9 || pc == 11; }

    void box(float x, float y, float w, float h, uint32_t rgb, float alpha = 1.0f)
    {
        beginPath();
        rect(x, y, w, h);
        fillColor(col(rgb, alpha));
        fill();
    }

    void line(const float* xs, const float* ys, int n, float alpha)
    {
        beginPath();
        moveTo(xs[0], ys[0]);
        for (int i = 1; i < n; ++i)
            lineTo(xs[i], ys[i]);
        strokeColor(col(theme::kAccent, alpha));
        strokeWidth(2.0f);
        lineJoin(ROUND);
        stroke();
    }

    void drawDisplay() override
    {
        double vals[nullviolin::kNumParams];
        for (uint32_t i = 0; i < nullviolin::kNumParams; ++i)
            vals[i] = jsfxValue(nullviolin::kSliders[i], value(i));
        int note = -1;
        float bow = 0.0f;
        if (nulljsfx::Taps* t = taps())
        {
            note = int(std::lround(t->aux[0].load(std::memory_order_relaxed)));
            bow = t->aux[1].load(std::memory_order_relaxed);
        }
        const int lo = nullviolin::kLo, hi = nullviolin::kHi;

        // the bow of the last 100 frames
        fHist[fHp] = bow;
        fHp = (fHp + 1) % 100;
        setPlot(24.0f, 66.0f, 252.0f, 70.0f);
        grid(4, 3, false);
        float xs[201], ys[201];
        for (int j = 0; j < 100; ++j)
        {
            xs[j] = fPX + fPW * float(j) / 99.0f;
            ys[j] = linY(fHist[(fHp + j) % 100], 0.0f, 1.0f);
        }
        line(xs, ys, 100, 1.0f);
        label(30.0f, 72.0f, ALIGN_LEFT, 6.5f, 0.5f, theme::kMuted, "BOW", true);

        // the vibrato after a note, 2 s
        setPlot(284.0f, 66.0f, 252.0f, 70.0f);
        grid(4, 2, false);
        const double vib = vals[6] / 100.0 * 0.4, rate = vals[7], del = vals[8] * 0.001;
        for (int j = 0; j <= 200; ++j)
        {
            const double t = j / 100.0;
            const double v = vib * std::max(0.0, std::min(1.0, (t - del) / 0.3)) * std::sin(2.0 * M_PI * rate * t);
            xs[j] = fPX + fPW * float(j) / 200.0f;
            ys[j] = linY(float(v), -0.5f, 0.5f);
        }
        line(xs, ys, 201, 1.0f);
        label(530.0f, 72.0f, ALIGN_RIGHT, 6.5f, 0.5f, theme::kMuted, "VIBRATO, 2 S", true);

        // the note sounding and the range
        char info[32];
        if (note >= 0)
            std::snprintf(info, sizeof(info), "NOTE %s%d", kNames[note % 12], note / 12 - 1);
        else
            std::snprintf(info, sizeof(info), "NOTE -");
        label(24.0f, 146.0f, ALIGN_LEFT, 7.0f, 1.0f, theme::kText, info, true);
        label(536.0f, 146.0f, ALIGN_RIGHT, 7.0f, 1.0f, theme::kMuted, "VIOLIN  G3-E7", true);

        // the keyboard from C3 to C8
        const float ky = 156.0f, kh = 44.0f, ww = 512.0f / 36.0f, bw = ww * 0.62f, bh = kh * 0.6f;
        int i = 0;
        for (int n = 48; n <= 108; ++n)
        {
            if (!white(n % 12))
                continue;
            const float x = 24.0f + float(i) * ww;
            const bool in = n >= lo && n <= hi;
            box(x + 0.5f, ky, ww - 1.0f, kh, n == note ? theme::kAccent : in ? 0x2d2b28 : 0x1c1b19);
            if (n % 12 == 0)
            {
                char b[8];
                std::snprintf(b, sizeof(b), "C%d", n / 12 - 1);
                label(x + ww * 0.5f, ky + kh - 5.0f, ALIGN_CENTER, 6.0f, 0.0f, n == note ? theme::kBackground : theme::kMuted, b, true);
            }
            ++i;
        }
        i = 0;
        for (int n = 48; n <= 108; ++n)
        {
            if (white(n % 12))
            {
                ++i;
                continue;
            }
            const float x = 24.0f + float(i) * ww - bw * 0.5f;
            box(x - 1.0f, ky, bw + 2.0f, bh + 1.0f, theme::kCard);
            box(x, ky, bw, bh, n == note ? theme::kAccent : 0x131211);
        }
    }

    void formatValue(uint32_t param, float v, char* buf, size_t n) override
    {
        if (param == 12)
            std::snprintf(buf, n, "%+.1f dB", v);
        else if (param == 7)
            std::snprintf(buf, n, "%.1f Hz", v);
        else if (param == 8 || param == 11 || param == 22)
            std::snprintf(buf, n, "%d ms", int(std::lround(v)));
        else if (param == 9 || param == 10)
        {
            if (v >= 1000.0f)
                std::snprintf(buf, n, "%.2f s", v / 1000.0f);
            else
                std::snprintf(buf, n, "%d ms", int(std::lround(v)));
        }
        else
            NullKnobsUI::formatValue(param, v, buf, n);
    }

private:
    float fHist[100] = {};
    int fHp = 0;
};

UI* createUI()
{
    return new UIViolin();
}

END_NAMESPACE_DISTRHO
