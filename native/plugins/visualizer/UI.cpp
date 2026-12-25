/*
 * NULL JSFX - Visualizer (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "NullUI.hpp"
#include "VisualizerSliders.hpp"

#include <chrono>

START_NAMESPACE_DISTRHO

// one row, as in visualizer_gfx.jsfx
static const NullKnobsUI::Control kControls[] = {
    { 0, NullKnobsUI::kKnob, "REACT", 0, -1, false },
    { 1, NullKnobsUI::kKnob, "CHAOS", 0, -1, false },
    { 2, NullKnobsUI::kKnob, "TRAILS", 0, -1, false },
    { 3, NullKnobsUI::kSelect, "SYMMETRY", 0, -1, false },
    { 4, NullKnobsUI::kSelect, "SHAPE", 0, -1, false },
    { 5, NullKnobsUI::kSelect, "COLOR", 0, -1, false },
    { 6, NullKnobsUI::kSelect, "MOTION", 0, -1, false },
};

class UIVisualizer : public NullKnobsUI
{
public:
    UIVisualizer()
        : NullKnobsUI({ "VISUALIZER", "ADVANCED", 560, 300, nullptr, 1, nullviz::kUiSliders, nullviz::kNumSliders,
                        kControls, sizeof(kControls) / sizeof(kControls[0]), true }) {}

protected:
    // the picture as in visualizer_gfx.jsfx (vz_make, vz_draw, vz_frame): kPoints points per
    // picture in one sector, kKeep pictures for the trails, a new one 30 times a second
    static constexpr int kPoints = 96, kKeep = 16, kN = nullviz::kRing;
    static constexpr double kPi = 3.141592653589793;

    const nullviz::View* view() const
    {
#if DISTRHO_PLUGIN_WANT_DIRECT_ACCESS
        auto* p = static_cast<Plugin*>(getPluginInstancePointer());
        return p ? &static_cast<VisualizerBase*>(p)->view : nullptr;
#else
        return nullptr;
#endif
    }

    static double now()
    {
        using namespace std::chrono;
        return duration<double>(steady_clock::now().time_since_epoch()).count();
    }

    int symmetry() const
    {
        static const int kSym[] = { 1, 2, 4, 6, 8 };
        return kSym[std::max(0, std::min(4, int(std::floor(nullviz::sliderValue(3, value(3)) + 0.5))))];
    }

    // rand(2) - 1 of the GFX (display only, so any uniform generator will do)
    double jitterRand()
    {
        fSeed = fSeed * 1664525u + 1013904223u;
        return double(fSeed >> 8) / 8388608.0 - 1.0;
    }

    // vz_make: the picture of now into slot k
    void make(int k)
    {
        const nullviz::View* v = view();
        const int n = v ? v->w.load(std::memory_order_relaxed) : 0;
        const double pk = v ? v->peak.load(std::memory_order_relaxed) : 0.0;
        const double ev = v ? v->level.load(std::memory_order_relaxed) : 0.0;
        const double g = 1.0 / std::max(pk, 0.01);
        // the waveform follows the level of now (with a floor at a third of the peak)
        const double gw = 1.0 / std::max(std::max(ev, 0.3 * pk), 0.01);
        const double a = nullviz::sliderValue(0, value(0)) / 100.0, c = nullviz::sliderValue(1, value(1)) / 100.0;
        const double lv = std::min(1.0, ev * g);
        const double lo = v ? std::min(1.0, v->low.load(std::memory_order_relaxed) * g) : 0.0;
        const double mi = v ? std::min(1.0, v->mids.load(std::memory_order_relaxed) * g) : 0.0;
        const double hi = v ? std::min(1.0, v->high.load(std::memory_order_relaxed) * g) : 0.0;
        const int shape = int(std::floor(nullviz::sliderValue(4, value(4)) + 0.5));
        const int color = int(std::floor(nullviz::sliderValue(5, value(5)) + 0.5));
        const double al = 2.0 * kPi / symmetry();
        const auto mid = [v](int i) { return v ? double(v->mid[i]) : 0.0; };
        const auto side = [v](int i) { return v ? double(v->side[i]) : 0.0; };
        for (int j = 0; j < kPoints; ++j)
        {
            const double jit = c * 0.12 * jitterRand() * (0.25 + lv);
            double u, w, r, t;
            double vv;
            if (shape == 1)
            {
                // Orbit: the last samples, side across and mid up
                const int idx = (n - 1 - j * 4 + 2 * kN) % kN;
                const double kk = 0.5 + 0.5 * a;
                u = side(idx) * gw * kk + jit * 0.6;
                vv = mid(idx) * gw * kk + c * 0.072 * jitterRand() * (0.25 + lv);
                r = std::sqrt(u * u + vv * vv);
                if (r > 1.0)
                {
                    u /= r;
                    vv /= r;
                }
                fPen[k][j] = j > 0;
            }
            else if (shape == 2)
            {
                // Rings: four arcs, each swelling with its band, bent by the waveform
                const int i = j / 24, jj = j - i * 24;
                t = jj / 23.0;
                const double b = i == 0 ? lo : i == 1 ? mi : i == 2 ? hi : lv;
                const int idx = (n - 1 - i * 96 - int(std::floor(t * 95.0)) + 2 * kN) % kN;
                w = mid(idx) * gw;
                r = std::max(0.0, std::min(1.0, (0.22 + 0.21 * i) * (1.0 + 0.35 * a * b) + 0.10 * a * w + jit));
                u = r * std::cos(t * al);
                vv = r * std::sin(t * al);
                fPen[k][j] = jj > 0;
            }
            else
            {
                // Bloom: a circle that swells with the lows, bent by the waveform
                t = j / double(kPoints - 1);
                const int idx = (n - 1 - int(std::floor(t * 383.0)) + 2 * kN) % kN;
                w = mid(idx) * gw;
                r = std::max(0.0, std::min(1.0, 0.40 + 0.25 * a * lo + 0.45 * a * w + jit));
                u = r * std::cos(t * al);
                vv = r * std::sin(t * al);
                fPen[k][j] = j > 0;
            }
            fU[k][j] = float(u);
            fV[k][j] = float(vv);
        }
        fRotOf[k] = float(fRot);
        fGrey[k] = color == 1 ? 0x8a / 255.0f : color == 2 ? 0xf4 / 255.0f : color == 3 ? float(0x8a / 255.0 + 0.22 * fGlow) : 0xc4 / 255.0f;
    }

    // vz_glow: the Level glow rises only at a glow, at most 3 a second (at least 0.334 s apart),
    // to the level of now; between glows it fades (0.25 s). Graphite plus at most 0.22, never
    // white (the photosensitivity limits of orOS VIS-1)
    void glow(double t, double dt)
    {
        const nullviz::View* v = view();
        const double pk = v ? v->peak.load(std::memory_order_relaxed) : 0.0;
        const double ev = v ? v->level.load(std::memory_order_relaxed) : 0.0;
        const double lv = std::min(1.0, ev / std::max(pk, 0.01));
        if (lv > fGlow && t - fGlowAt >= 0.334)
        {
            fGlow = lv;
            fGlowAt = t;
        }
        else
        {
            fGlow *= std::exp(-dt / 0.25);
            if (fGlow < 0.0001)
                fGlow = 0.0;
        }
    }

    // vz_draw: slot k at alpha al around (cx, cy), radius rr; every second sector mirrored
    void drawSlot(int k, float al, float cx, float cy, float rr)
    {
        const int S = symmetry();
        const double sa = 2.0 * kPi / S;
        beginPath();
        for (int s = 0; s < S; ++s)
        {
            const bool mir = (s % 2) != 0;
            const double ph = fRotOf[k] + (mir ? (s + 1) * sa : s * sa);
            const float cs = float(std::cos(ph)), sn = float(std::sin(ph));
            for (int j = 0; j < kPoints; ++j)
            {
                const float u = fU[k][j], v = mir ? -fV[k][j] : fV[k][j];
                const float x = cx + rr * (u * cs - v * sn), y = cy - rr * (u * sn + v * cs);
                if (fPen[k][j])
                    lineTo(x, y);
                else
                    moveTo(x, y);
            }
        }
        const int gl = int(fGrey[k] * 255.0f + 0.5f);
        strokeColor(Color(gl, gl, gl, al));
        strokeWidth(1.0f / std::max(0.25f, uiScale()));
        lineJoin(ROUND);
        stroke();
    }

    // vz_frame: one frame of the picture around (cx, cy), radius rr
    void frame(float cx, float cy, float rr)
    {
        const double t = now();
        const double dt = std::max(0.0, std::min(0.1, t - fT0));
        fT0 = t;
        const nullviz::View* v = view();
        const double pk = v ? v->peak.load(std::memory_order_relaxed) : 0.0;
        const double lo = v ? std::min(1.0, v->low.load(std::memory_order_relaxed) / std::max(pk, 0.01)) : 0.0;
        const double a = nullviz::sliderValue(0, value(0)) / 100.0, c = nullviz::sliderValue(1, value(1)) / 100.0;
        fRot += dt * (0.05 + 0.6 * a * lo + 0.4 * c);
        if (fRot > 2.0 * kPi)
            fRot -= 2.0 * kPi;
        glow(t, dt);
        // a new slot 30 times a second, so the trails last the same at any frame rate
        if (t - fSnap >= 1.0 / 30.0)
        {
            fHead = (fHead + 1) % kKeep;
            fCount = std::min(fCount + 1, kKeep);
            fSnap = t;
        }
        make(fHead);
        const double trails = nullviz::sliderValue(2, value(2)) / 100.0;
        const int nh = std::min(fCount - 1, int(std::floor(trails * (kKeep - 1) + 0.5)));
        for (int k = nh; k >= 0; --k)
        {
            const int slot = (fHead - k + kKeep) % kKeep;
            const double q = 1.0 - double(k) / double(nh + 1);
            drawSlot(slot, k == 0 ? 1.0f : float(0.8 * q * q), cx, cy, rr);
        }
    }

    bool calm() const { return std::floor(nullviz::sliderValue(6, value(6)) + 0.5) >= 1.0; }

    // vz_calm_frame: Motion Calm (reduce motion), a calm 12-bar level meter instead of the
    // picture. A bar is 4 dB of the level (-48 to 0 dBFS); it rises in 0.12 s and falls in 0.5 s;
    // nothing turns, shakes, glows or trails, and it is never brighter than silver
    void calmFrame(float cx, float cy, float rr)
    {
        const double t = now();
        const double dt = std::max(0.0, std::min(0.1, t - fT0));
        fT0 = t;
        const nullviz::View* v = view();
        const double ev = v ? v->level.load(std::memory_order_relaxed) : 0.0;
        const double tg = ev > 0.000001 ? std::max(0.0, std::min(12.0, 12.0 + 20.0 * std::log10(ev) / 4.0)) : 0.0;
        fMeter += (tg - fMeter) * (1.0 - std::exp(-dt / (tg > fMeter ? 0.12 : 0.5)));
        const int color = int(std::floor(nullviz::sliderValue(5, value(5)) + 0.5));
        const int gl = color == 1 || color == 3 ? 0x8a : 0xc4;
        const float cw = 1.6f * rr / 12.0f, bw = 0.7f * cw, yb = cy + 0.45f * rr;
        for (int i = 0; i < 12; ++i)
        {
            const double f = std::max(0.0, std::min(1.0, fMeter - i));
            const float h = 0.9f * rr * (0.25f + 0.75f * float(i + 1) / 12.0f);
            beginPath();
            rect(cx - 0.8f * rr + i * cw + 0.15f * cw, yb - h, bw, h);
            fillColor(Color(gl, gl, gl, float(0.12 + 0.68 * f)));
            fill();
        }
    }

    // vz_show: the picture, or the calm meter with Motion Calm
    void show(float cx, float cy, float rr)
    {
        if (calm())
            calmFrame(cx, cy, rr);
        else
            frame(cx, cy, rr);
    }

    void drawDisplay() override
    {
        show(fVX + fVW * 0.5f, fVY + fVH * 0.5f, 0.47f * std::min(fVW, fVH));
        const int shape = int(std::floor(nullviz::sliderValue(4, value(4)) + 0.5));
        char buf[32];
        if (calm())
            std::snprintf(buf, sizeof(buf), "CALM  12 BARS");
        else
            std::snprintf(buf, sizeof(buf), "%s  X%d", shape == 1 ? "ORBIT" : shape == 2 ? "RINGS" : "BLOOM", symmetry());
        label(fVX + 6.0f, fVY + 8.0f, ALIGN_LEFT, 7.0f, 1.0f, theme::kAccent, buf, true);
        label(fVX + fVW - 6.0f, fVY + 8.0f, ALIGN_RIGHT, 7.0f, 1.0f, theme::kMuted, "DOUBLE-CLICK: FULL WINDOW", true);
    }

    // the full window: the picture alone; a double-click anywhere goes back
    void onNanoDisplay() override
    {
        if (!fFull)
        {
            NullKnobsUI::onNanoDisplay();
            return;
        }
        const float s = uiScale();
        scale(s, s);
        beginPath();
        rect(0, 0, kWidth, kHeight);
        fillColor(col(theme::kBackground));
        fill();
        fontFace("noto");
        show(kWidth * 0.5f, kHeight * 0.5f, 0.47f * float(std::min(kWidth, kHeight)));
        if (now() - fSince < 2.0)
            label(kWidth * 0.5f, kHeight - 8.0f, ALIGN_CENTER, 7.0f, 1.0f, theme::kMuted, "DOUBLE-CLICK TO GO BACK", true);
    }

    // two clicks within 0.35 s (vz_dbl)
    bool doubleClick(const MouseEvent& ev)
    {
        const bool d = fClick != 0 && ev.time - fClick < 350;
        fClick = d ? 0 : (ev.time ? ev.time : 1);
        return d;
    }

    bool onMouse(const MouseEvent& ev) override
    {
        if (fFull)
        {
            if (ev.button == 1 && ev.press && doubleClick(ev))
            {
                fFull = false;
                repaint();
            }
            return true;
        }
        if (ev.button == 1 && ev.press && !presetOpen())
        {
            const float s = uiScale();
            const float x = float(ev.pos.getX()) / s, y = float(ev.pos.getY()) / s;
            if (x >= fVX && x < fVX + fVW && y >= fVY && y < fVY + fVH && doubleClick(ev))
            {
                fFull = true;
                fSince = now();
                repaint();
                return true;
            }
        }
        return NullKnobsUI::onMouse(ev);
    }

    bool onMotion(const MotionEvent& ev) override { return fFull ? true : NullKnobsUI::onMotion(ev); }
    bool onScroll(const ScrollEvent& ev) override { return fFull ? true : NullKnobsUI::onScroll(ev); }

    void formatValue(uint32_t param, float v, char* buf, size_t n) override
    {
        if (param <= 2)
            std::snprintf(buf, n, "%d%%", int(std::lround(nullviz::sliderValue(param, v))));
        else
            NullKnobsUI::formatValue(param, v, buf, n);
    }

private:
    float fU[kKeep][kPoints] = {}, fV[kKeep][kPoints] = {}, fRotOf[kKeep] = {}, fGrey[kKeep] = {};
    bool fPen[kKeep][kPoints] = {};
    int fHead = 0, fCount = 0;
    double fRot = 0.0, fT0 = 0.0, fSnap = 0.0, fSince = -10.0;
    double fGlow = 0.0, fGlowAt = -10.0, fMeter = 0.0; // vz_gl, vz_glt, vz_ml
    uint32_t fSeed = 1;
    uint fClick = 0;
    bool fFull = false;
};

UI* createUI()
{
    return new UIVisualizer();
}

END_NAMESPACE_DISTRHO
