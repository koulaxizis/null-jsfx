/*
 * NULL JSFX - Spectral Edit (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * As spectral_edit_gfx.jsfx: a spectrogram of the input on the item's time, the edits drawn on
 * it as rectangles. Drag on empty ground draws an edit (-20 dB), a drag inside one moves it, on
 * its edge stretches it, the wheel over it sets its gain (1 dB a notch), a right-click deletes it;
 * the wheel elsewhere zooms the time and a drag on the seconds scrolls. The list goes to the
 * plugin as the state "edits".
 */

#include "NullUI.hpp"
#include "EelFft.hpp"
#include "SpectralEditPlugin.hpp"

#include <cmath>
#include <cstring>
#include <vector>

START_NAMESPACE_DISTRHO

static const NullKnobsUI::Control kControls[] = {
    { nullspedit::kAmount, NullKnobsUI::kKnob, "AMOUNT", 0, -1, false },
    { nullspedit::kEdits, NullKnobsUI::kSelect, "EDITS", 0, -1, false },
    { nullspedit::kTimeBase, NullKnobsUI::kSelect, "TIME BASE", 0, -1, false },
    { nullspedit::kSoloEdit, NullKnobsUI::kKnob, "SOLO", 0, -1, false },
};

class UISpectralEdit : public NullKnobsUI
{
public:
    UISpectralEdit()
        : NullKnobsUI({ "SPECTRAL EDIT", "ADVANCED", 480, 220, nullptr, 1, nullspedit::kSliders,
                        nullspedit::kNumSliders, kControls, sizeof(kControls) / sizeof(kControls[0]), true }),
          fFft(2048), fWin(1024), fCol(size_t(kCols) * kRows, -200.0f), fTag(kCols, -1.0)
    {
        for (int i = 0; i < 1024; ++i)
            fWin[size_t(i)] = 0.5 - 0.5 * std::cos(2.0 * M_PI * i / 1024);
    }

protected:
    // the plot, as in spectral_edit_gfx.jsfx: (54, 78, 400, 174)
    static constexpr float kPX = 54.0f, kPY = 78.0f, kPW = 400.0f, kPH = 174.0f;
    static constexpr int kRows = 64, kCols = 2048, kDrawCols = 134;

    double sampleRate() const
    {
        const double sr = getSampleRate();
        return sr > 0.0 ? sr : 48000.0;
    }
    double fhi() const { return std::fmin(20000.0, sampleRate() / 2.0); }

    float tx(double t) const { return kPX + kPW * float((t - fV0) / fSpan); }
    double xt(float x) const { return fV0 + fSpan * double(x - kPX) / kPW; }
    float fy(double f) const
    {
        return kPY + kPH * float(1.0 - std::log(std::fmax(30.0, std::fmin(fhi(), f)) / 30.0) / std::log(fhi() / 30.0));
    }
    double yf(float y) const
    {
        return 30.0 * std::pow(fhi() / 30.0, 1.0 - clampf((y - kPY) / kPH, 0.0f, 1.0f));
    }

    const nullspedit::SpecTap* tap() const
    {
#if DISTRHO_PLUGIN_WANT_DIRECT_ACCESS
        auto* p = static_cast<Plugin*>(getPluginInstancePointer());
        return p ? &static_cast<SpectralEditBase*>(p)->spec : nullptr;
#else
        return nullptr;
#endif
    }

    // new 1024-point columns of the input, on the 512-sample grid of the item's time
    void columns(const nullspedit::SpecTap& t)
    {
        const double last = t.last.load(std::memory_order_acquire), rs = t.start.load(std::memory_order_relaxed);
        const double len = nullspedit::SpecTap::kLen;
        if (fNext < 0 || fNext * 512 > last || fNext * 512 + len < last)
            fNext = std::fmax(std::ceil(rs / 512), std::floor((last - 1024) / 512) - 64);
        const double sr = sampleRate();
        for (int k = 0; k < 48 && fNext * 512 + 1024 <= last; ++k, fNext += 1)
        {
            if (!(fNext * 512 >= rs && fNext * 512 + len > last))
                continue;
            double* f = fFft.data();
            for (int i = 0; i < 1024; ++i)
            {
                f[2 * i] = t.ring[size_t(std::fmod(fNext * 512 + i, len))] * fWin[size_t(i)];
                f[2 * i + 1] = 0.0;
            }
            eelfft::fft(f, 1024);
            eelfft::fftPermute(f, 1024);
            float* c = &fCol[size_t(std::fmod(fNext, kCols)) * kRows];
            for (int r = 0; r < kRows; ++r)
            {
                const int b0 = int(std::min(512.0, std::floor(30.0 * std::pow(fhi() / 30.0, double(r) / kRows) * 1024 / sr + 0.5)));
                const int b1 = int(std::min(512.0, std::floor(30.0 * std::pow(fhi() / 30.0, double(r + 1) / kRows) * 1024 / sr + 0.5)));
                double mx = 0.0;
                for (int b = b0, n = std::max(1, b1 - b0); n > 0; --n, ++b)
                    mx = std::fmax(mx, f[2 * b] * f[2 * b] + f[2 * b + 1] * f[2 * b + 1]);
                c[r] = float(10.0 * std::log10(std::fmax(mx, 1e-10)) - 20.0 * std::log10(256.0));
            }
            fTag[size_t(std::fmod(fNext, kCols))] = fNext;
        }
    }

    void drawDisplay() override
    {
        const nullspedit::SpecTap* t = tap();
        const double sr = sampleRate();
        double rate = 1.0, play = -1.0;
        if (t)
        {
            columns(*t);
            rate = t->rate.load(std::memory_order_relaxed);
            if (t->tracking.load(std::memory_order_acquire))
                play = (t->last.load(std::memory_order_relaxed) - 2048) * rate / sr;
        }
        if (play >= 0.0 && (play < fV0 || play > fV0 + 0.9 * fSpan))
            fV0 = play - 0.1 * fSpan;

        // spectrogram
        const float cw = kPW / kDrawCols, rh = kPH / kRows;
        for (int j = 0; j < kDrawCols; ++j)
        {
            const double fr = std::floor((fV0 + (j + 0.5) * fSpan / kDrawCols) * sr / rate / 512 - 1 + 0.5);
            if (fr < 0 || fTag[size_t(std::fmod(fr, kCols))] != fr)
                continue;
            const float* c = &fCol[size_t(std::fmod(fr, kCols)) * kRows];
            for (int r = 0; r < kRows; ++r)
            {
                const float l = (c[r] + 96.0f) / 84.0f;
                if (!(l > 0.06f))
                    continue;
                const float v = 0.11f + 0.66f * std::pow(std::fmin(1.0f, l), 1.6f);
                beginPath();
                rect(kPX + j * cw, kPY + kPH - (r + 1) * rh, std::ceil(cw), std::ceil(rh));
                fillColor(Color(v, v, v));
                fill();
            }
        }

        // axes
        for (double f = 100; f <= 10000; f *= 10)
        {
            const float y = fy(f);
            beginPath();
            moveTo(kPX, y);
            lineTo(kPX + kPW, y);
            strokeColor(col(theme::kBorder));
            strokeWidth(1.0f);
            stroke();
            label(kPX - 6.0f, y, ALIGN_RIGHT, 8.0f, 0.0f, theme::kMuted, f < 500 ? "100" : f < 5000 ? "1k" : "10k");
        }
        const double st = fSpan <= 3 ? 0.5 : fSpan <= 8 ? 1 : fSpan <= 20 ? 2 : 5;
        char buf[128];
        for (double s = std::ceil(fV0 / st) * st; s <= fV0 + fSpan; s += st)
        {
            const float x = tx(s);
            beginPath();
            moveTo(x, kPY);
            lineTo(x, kPY + kPH);
            strokeColor(col(theme::kBorder));
            stroke();
            if (st < 1)
                std::snprintf(buf, sizeof(buf), "%.1f", s);
            else
                std::snprintf(buf, sizeof(buf), "%d", int(std::lround(s)));
            label(x, kPY + kPH + 8.0f, ALIGN_CENTER, 8.0f, 0.0f, theme::kMuted, buf);
        }

        // edits
        scissor(kPX, kPY, kPW, kPH);
        fHover = -1;
        for (int i = 0; i < int(fEd.size()); ++i)
        {
            const nullspedit::Edit& e = fEd[size_t(i)];
            const float ax = std::fmax(kPX, tx(e.a)), bx = std::fmin(kPX + kPW, tx(e.b));
            const float hy = fy(e.hi), ly = fy(e.lo);
            if (!(bx > ax))
                continue;
            beginPath();
            rect(ax, hy, bx - ax, ly - hy);
            fillColor(e.g < 0 ? Color(0.0f, 0.0f, 0.0f, float(std::fmin(0.75, -e.g / 60))) : Color(1.0f, 1.0f, 1.0f, float(std::fmin(0.35, e.g / 40))));
            fill();
            const bool lit = i == fSel || i == int(std::lround(value(nullspedit::kSoloEdit))) - 1;
            strokeColor(col(lit ? theme::kAccent : theme::kMuted));
            strokeWidth(i == fSel ? 2.0f : 1.0f);
            stroke();
            std::snprintf(buf, sizeof(buf), "%d", i + 1);
            label(ax + 3.0f, hy + 6.0f, ALIGN_LEFT, 7.0f, 0.0f, lit ? theme::kAccent : theme::kMuted, buf);
            if (fMX >= ax - 4 && fMX <= bx + 4 && fMY >= hy - 4 && fMY <= ly + 4 && inPlot(fMX, fMY))
            {
                fHover = i;
                fEdge = (std::fabs(fMX - ax) <= 4 ? 1 : 0) | (std::fabs(fMX - bx) <= 4 ? 2 : 0) |
                        (std::fabs(fMY - hy) <= 4 ? 4 : 0) | (std::fabs(fMY - ly) <= 4 ? 8 : 0);
            }
        }
        if (play >= fV0 && play <= fV0 + fSpan)
        {
            beginPath();
            moveTo(tx(play), kPY);
            lineTo(tx(play), kPY + kPH);
            strokeColor(col(theme::kAccent, 0.9f));
            strokeWidth(1.0f);
            stroke();
        }
        resetScissor();

        if (fSel >= 0 && fSel < int(fEd.size()))
        {
            const nullspedit::Edit& e = fEd[size_t(fSel)];
            std::snprintf(buf, sizeof(buf), "EDIT %d   %.3f - %.3f s   %d - %d Hz   %+.0f dB", fSel + 1, e.a, e.b,
                          int(e.lo), int(e.hi), e.g);
        }
        else
            std::snprintf(buf, sizeof(buf), "%d EDITS   DRAG TO DRAW, WHEEL = GAIN, RIGHT-CLICK = DELETE", int(fEd.size()));
        label(kPX, kPY - 8.0f, ALIGN_LEFT, 8.0f, 0.0f, theme::kMuted, buf);
    }

    static bool inPlot(float x, float y) { return x >= kPX && x < kPX + kPW && y >= kPY && y < kPY + kPH; }

    void stateChanged(const char* key, const char* value) override
    {
        if (std::strcmp(key, "edits") == 0)
        {
            fEd = nullspedit::decodeEdits(value);
            if (fSel >= int(fEd.size()))
                fSel = -1;
            repaint();
        }
    }

    void sendEdits()
    {
        setState("edits", nullspedit::encodeEdits(fEd).c_str());
        repaint();
    }

    void remove(int k)
    {
        fEd.erase(fEd.begin() + k);
        const int solo = int(std::lround(value(nullspedit::kSoloEdit)));
        if (solo == k + 1)
            setGesture(nullspedit::kSoloEdit, 0.0f);
        else if (solo > k + 1)
            setGesture(nullspedit::kSoloEdit, float(solo - 1));
        fSel = -1;
        sendEdits();
    }

    bool onMouse(const MouseEvent& ev) override
    {
        if (presetMouse(ev))
            return true;
        const float s = uiScale();
        const float x = float(ev.pos.getX()) / s, y = float(ev.pos.getY()) / s;
        fMX = x;
        fMY = y;
        if (ev.press && ev.button == 3 && fHover >= 0 && !fDrag)
        {
            remove(fHover);
            return true;
        }
        if (ev.press && ev.button == 1 && inPlot(x, y))
        {
            fMT = xt(x);
            fMF = yf(y);
            if (fHover >= 0)
            {
                fSel = fHover;
                fDrag = fEdge ? 2 : 3;
                fDEdge = fEdge;
                fOrig = fEd[size_t(fSel)];
            }
            else if (int(fEd.size()) < nullspedit::kMaxEdits)
            {
                fEd.push_back({ fMT, fMT, fMF, fMF, -20.0 });
                fSel = int(fEd.size()) - 1;
                fDrag = 1;
            }
            repaint();
            return true;
        }
        if (ev.press && ev.button == 1 && x >= kPX && x < kPX + kPW && y >= kPY + kPH && y < kPY + kPH + 16.0f)
        {
            fDrag = 4;
            fMX0 = x;
            fOV0 = fV0;
            return true;
        }
        if (!ev.press && ev.button == 1 && fDrag)
        {
            if (fDrag == 1)
            {
                const nullspedit::Edit& e = fEd[size_t(fSel)];
                if (e.b - e.a < 0.02 || e.hi < e.lo * 1.06)
                {
                    fEd.pop_back();
                    fSel = -1;
                    repaint();
                }
                else
                    sendEdits();
            }
            else if (fDrag <= 3)
                sendEdits();
            fDrag = 0;
            return true;
        }
        return NullKnobsUI::onMouse(ev);
    }

    bool onMotion(const MotionEvent& ev) override
    {
        const float s = uiScale();
        fMX = float(ev.pos.getX()) / s;
        fMY = float(ev.pos.getY()) / s;
        if (fDrag == 4)
        {
            fV0 = fOV0 - fSpan * double(fMX - fMX0) / kPW;
            repaint();
            return true;
        }
        if (fDrag && fSel >= 0 && fSel < int(fEd.size()))
        {
            nullspedit::Edit& e = fEd[size_t(fSel)];
            const double t = xt(fMX), f = yf(fMY);
            if (fDrag == 1)
            {
                e.a = std::fmin(fMT, t);
                e.b = std::fmax(fMT, t);
                e.lo = std::fmin(fMF, f);
                e.hi = std::fmax(fMF, f);
            }
            else if (fDrag == 2)
            {
                if (fDEdge & 1) e.a = std::fmin(t, e.b - 0.01);
                if (fDEdge & 2) e.b = std::fmax(t, e.a + 0.01);
                if (fDEdge & 4) e.hi = std::fmax(f, e.lo * 1.06);
                if (fDEdge & 8) e.lo = std::fmin(f, e.hi / 1.06);
            }
            else
            {
                const double d = t - fMT;
                const double q = std::fmax(30.0 / fOrig.lo, std::fmin(fhi() / fOrig.hi, f / fMF));
                e.a = fOrig.a + d;
                e.b = fOrig.b + d;
                e.lo = fOrig.lo * q;
                e.hi = fOrig.hi * q;
            }
            repaint();
            return true;
        }
        repaint();
        return NullKnobsUI::onMotion(ev);
    }

    bool onScroll(const ScrollEvent& ev) override
    {
        const float s = uiScale();
        const float x = float(ev.pos.getX()) / s, y = float(ev.pos.getY()) / s;
        const float d = float(ev.delta.getY()) + float(ev.delta.getX());
        if (presetOpen() || !inPlot(x, y) || d == 0.0f || fDrag)
            return NullKnobsUI::onScroll(ev);
        if (fHover >= 0)
        {
            nullspedit::Edit& e = fEd[size_t(fHover)];
            e.g = std::fmax(-60.0, std::fmin(24.0, std::floor(e.g + (d > 0 ? 1 : -1) + 0.5)));
            fSel = fHover;
            sendEdits();
        }
        else
        {
            const double t = xt(x);
            fSpan = std::fmax(1.0, std::fmin(60.0, fSpan * (d > 0 ? 0.8 : 1.25)));
            fV0 = t - fSpan * double(x - kPX) / kPW;
            repaint();
        }
        return true;
    }

    void formatValue(uint32_t param, float v, char* buf, size_t n) override
    {
        const double x = nullspedit::sliderValue(param, v);
        if (param == nullspedit::kAmount)
            std::snprintf(buf, n, "%d%%", int(std::lround(x)));
        else if (param == nullspedit::kSoloEdit)
        {
            if (x < 0.5)
                std::snprintf(buf, n, "OFF");
            else
                std::snprintf(buf, n, "EDIT %d", int(std::lround(x)));
        }
        else
            std::snprintf(buf, n, "%g", x);
    }

private:
    std::vector<double> fFft, fWin;
    std::vector<float> fCol;
    std::vector<double> fTag;
    std::vector<nullspedit::Edit> fEd;
    nullspedit::Edit fOrig;
    double fNext = -1.0, fV0 = 0.0, fSpan = 8.0, fMT = 0.0, fMF = 0.0, fOV0 = 0.0;
    int fHover = -1, fEdge = 0, fDEdge = 0, fSel = -1, fDrag = 0;
    float fMX = -1.0f, fMY = -1.0f, fMX0 = 0.0f;
};

UI* createUI()
{
    return new UISpectralEdit();
}

END_NAMESPACE_DISTRHO
