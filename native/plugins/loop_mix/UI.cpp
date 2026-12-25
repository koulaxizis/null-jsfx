/*
 * NULL JSFX - Loop Mix (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * As loop_mix_gfx.jsfx: a lane per loop and a column per slice of the pattern playing, the
 * cell lit in the lane of the loop each slice comes from. A lane's label steps through the
 * .wav/.flac files of the null_jsfx_loops folder(s) (its left or right quarter); its middle
 * opens a file browser for any file. The choice is the "loop_a".."loop_d" state (a path).
 * GENERATE draws a new Seed.
 */

#include "NullUI.hpp"
#include "LoopMixSliders.hpp"
#include "../sampler/SamplerFiles.hpp"

#include <cctype>
#include <random>
#include <string>

START_NAMESPACE_DISTRHO

static const NullKnobsUI::Control kControls[] = {
    { 0, NullKnobsUI::kSelect, "LOOP LENGTH", 0, -1, false },
    { 1, NullKnobsUI::kSelect, "SLICES", 0, -1, false },
    { 2, NullKnobsUI::kKnob, "VARIATION", 0, -1, false },
    { 3, NullKnobsUI::kKnob, "SHUFFLE", 0, -1, false },
    { 4, NullKnobsUI::kKnob, "DENSITY", 0, -1, false },
    { 8, NullKnobsUI::kKnob, "SEED", 0, -1, false },
    { 5, NullKnobsUI::kKnob, "REVERSE", 1, -1, false },
    { 6, NullKnobsUI::kKnob, "REPEAT", 1, -1, false },
    { 7, NullKnobsUI::kKnob, "PITCH", 1, -1, false },
    { 9, NullKnobsUI::kSelect, "REROLL", 1, -1, false },
    { 10, NullKnobsUI::kKnob, "GATE", 1, -1, false },
    { 11, NullKnobsUI::kSelect, "INPUT", 1, -1, false },
    { 12, NullKnobsUI::kKnob, "VOLUME", 1, -1, true },
};

class UILoopMix : public NullKnobsUI
{
public:
    UILoopMix()
        : NullKnobsUI({ "LOOP MIX", "ADVANCED", 560, 150, nullptr, 2, nullloopmix::kUiSliders,
                        nullloopmix::kNumSliders, kControls, sizeof(kControls) / sizeof(kControls[0]), true }) {}

protected:
    // design units, as in loop_mix_gfx.jsfx
    float laneX() const { return fVX + 70.0f; }
    float laneW() const { return fVW - 70.0f - 104.0f; }
    float laneY(int k) const { return fVY + 16.0f + float(k) * 28.0f; }
    float genX() const { return fVX + fVW - 92.0f; }
    float genY() const { return fVY + 16.0f; }

    // the inputs of pick() as the DSP holds them: the settings, and from the taps the MIDI
    // variation and the loops that play
    nullloopmix::PickIn pickIn(nulljsfx::Taps* t) const
    {
        nullloopmix::PickIn in;
        double v[nullloopmix::kNumParams];
        for (uint32_t i = 0; i < nullloopmix::kNumSliders; ++i)
            v[i] = nullloopmix::sliderValue(i, value(i));
        in.ns = v[1] == 0 ? 8 : v[1] == 1 ? 16 : 32;
        in.va = v[2] / 100;
        in.sh = v[3] / 100;
        in.dn = v[4] / 100;
        in.rv = v[5] / 100;
        in.rp = v[6] / 100;
        in.pc = v[7] / 100;
        in.sd = v[8];
        in.vr = t ? double(std::lround(t->aux[1].load(std::memory_order_relaxed))) : 0.0;
        in.nl = t ? int(std::lround(t->aux[2].load(std::memory_order_relaxed))) : 4;
        for (int k = 0; k < 4; ++k)
            in.li[k] = t ? std::max(0, std::min(3, int(std::lround(t->aux[3 + k].load(std::memory_order_relaxed))))) : k;
        in.nl = std::max(0, std::min(4, in.nl));
        return in;
    }

    void drawDisplay() override
    {
        nulljsfx::Taps* t = taps();
        const nullloopmix::PickIn in = pickIn(t);
        const int ns = int(in.ns);
        const bool bi = !t || t->aux[7].load(std::memory_order_relaxed) > 0.5f;
        const int cur = t ? int(std::lround(t->extra.load(std::memory_order_relaxed))) : -1;
        const double blk = t ? double(std::lround(t->aux[0].load(std::memory_order_relaxed))) : 0.0;
        const int len = int(std::lround(value(0)));
        char buf[96];
        std::snprintf(buf, sizeof(buf), "%d SLICES - %s", ns, len == 0 ? "1 BAR" : len == 1 ? "2 BARS" : len == 2 ? "4 BARS" : "8 BARS");
        label(laneX(), fVY + 6.0f, ALIGN_LEFT, 7.5f, 1.0f, theme::kMuted, buf, true);
        static const char* const kL[4] = { "A", "B", "C", "D" };
        static const char* const kBi[4] = { "DRUMS", "BREAK", "PERC", "BASS" };
        for (int k = 0; k < 4; ++k)
        {
            const float y = laneY(k);
            beginPath();
            rect(fVX, y, 64.0f, 24.0f);
            fillColor(col(theme::kBackground));
            fill();
            const bool ok = t && t->aux[8 + k].load(std::memory_order_relaxed) > 0.5f;
            label(fVX + 6.0f, y + 12.0f, ALIGN_LEFT, 7.5f, 1.0f, ok || bi ? theme::kAccent : theme::kMuted, kL[k], true);
#if DISTRHO_UI_FILE_BROWSER
            const char* none = "LOAD";
#else
            const char* none = "EMPTY";
#endif
            bool used = false;
            for (int i = 0; i < in.nl; ++i)
                used = used || in.li[i] == k;
            label(fVX + 18.0f, y + 12.0f, ALIGN_LEFT, 7.5f, 1.0f, theme::kMuted,
                  ok ? (used ? fShort[k].c_str() : "SAME") : bi ? kBi[k] : none, true);
        }
        const float lx = laneX(), cw = laneW() / float(ns);
        for (int j = 0; j < ns; ++j)
        {
            const float x = lx + float(j) * cw, w = std::max(1.0f / uiScale(), cw - 1.0f);
            if (j == cur)
            {
                beginPath();
                rect(x, fVY + 16.0f, w, 4.0f * 28.0f - 4.0f);
                fillColor(col(theme::kBorder));
                fill();
            }
            if (in.nl <= 0)
                continue;
            const nullloopmix::Pick p = nullloopmix::pick(in, double(j), blk);
            const float y = laneY(p.src);
            beginPath();
            rect(x, y, w, 24.0f);
            if (p.on)
            {
                fillColor(col(theme::kAccent, j == cur ? 0.85f : 0.4f));
                fill();
            }
            else
            {
                strokeColor(col(theme::kMuted, 0.6f));
                strokeWidth(1.0f / uiScale());
                stroke();
            }
            if (ns <= 16)
            {
                if (p.pit == 1) std::snprintf(buf, sizeof(buf), "+");
                else if (p.pit == -1) std::snprintf(buf, sizeof(buf), "-");
                else if (p.rep) std::snprintf(buf, sizeof(buf), "x2");
                else if (p.rev) std::snprintf(buf, sizeof(buf), "R");
                else std::snprintf(buf, sizeof(buf), "%d", int(p.pos) + 1);
                label(x + (cw - 1.0f) / 2.0f, y + 12.0f, ALIGN_CENTER, 7.0f, 0.0f, p.on ? theme::kBackground : theme::kMuted, buf, true);
            }
        }

        // GENERATE, the variation, the meter
        const float bx = genX(), by = genY();
        beginPath();
        rect(bx, by, 92.0f, 24.0f);
        fillColor(col(theme::kBackground));
        fill();
        strokeColor(col(fGenHover ? theme::kTrackHover : theme::kBorder));
        strokeWidth(1.0f / uiScale());
        stroke();
        label(bx + 46.0f, by + 12.0f, ALIGN_CENTER, 7.5f, 1.0f, theme::kText, "GENERATE", true);
        std::snprintf(buf, sizeof(buf), "SEED %d", int(in.sd));
        label(bx, by + 44.0f, ALIGN_LEFT, 7.5f, 1.0f, theme::kMuted, buf, true);
        if (in.vr == 0)
            std::snprintf(buf, sizeof(buf), "MIDI: SEED'S OWN");
        else
            std::snprintf(buf, sizeof(buf), "MIDI: VARIATION %+d", int(in.vr));
        label(bx, by + 60.0f, ALIGN_LEFT, 7.5f, 1.0f, theme::kMuted, buf, true);
        const float out = t ? t->outLevel.load(std::memory_order_relaxed) : 0.0f;
        meter(bx, fVY + fVH - 10.0f, 92.0f, 8.0f, "OUT", nulljsfx::toDb(out), -140.0f, -60.0f);
    }

    // the previous (dir -1) or next (1) file of the folder(s) for loop k, none before the first
    void stepFile(int k, int dir)
    {
        std::vector<std::string> list = nullsmp::listSampleFiles("null_jsfx_loops");
        list.insert(list.begin(), std::string()); // none
        int cur = 0;
        for (size_t i = 0; i < list.size(); ++i)
            if (list[i] == fPath[k])
                cur = int(i);
        const int n = int(list.size());
        const int next = (cur + dir + n) % n;
        setState(nullloopmix::kStateKeys[k], list[size_t(next)].c_str());
        stateChanged(nullloopmix::kStateKeys[k], list[size_t(next)].c_str());
    }

    // the file's name, upper case, without folder and extension, short for the lane's label
    void stateChanged(const char* key, const char* value) override
    {
        for (int k = 0; k < 4; ++k)
        {
            if (std::strcmp(key, nullloopmix::kStateKeys[k]) != 0)
                continue;
            fPath[k] = value ? value : "";
            std::string name = fPath[k];
            const size_t slash = name.find_last_of("/\\");
            if (slash != std::string::npos)
                name = name.substr(slash + 1);
            const size_t dot = name.find_last_of('.');
            if (dot != std::string::npos && dot > 0)
                name = name.substr(0, dot);
            for (char& c : name)
                c = char(std::toupper(static_cast<unsigned char>(c)));
            fShort[k] = name.size() > 7 ? name.substr(0, 5) + ".." : name;
        }
        repaint();
    }

    bool onMouse(const MouseEvent& ev) override
    {
        if (presetMouse(ev))
            return true;
        if (ev.button == 1 && ev.press)
        {
            const float s = uiScale();
            const float x = float(ev.pos.getX()) / s, y = float(ev.pos.getY()) / s;
            for (int k = 0; k < 4; ++k)
            {
                if (x < fVX || x >= fVX + 64.0f || y < laneY(k) || y >= laneY(k) + 24.0f)
                    continue;
                if (x < fVX + 16.0f)
                    stepFile(k, -1);
                else if (x >= fVX + 48.0f)
                    stepFile(k, 1);
                else
                {
#if DISTRHO_UI_FILE_BROWSER
                    requestStateFile(nullloopmix::kStateKeys[k]);
#else
                    stepFile(k, 1);
#endif
                }
                return true;
            }
            if (x >= genX() && x < genX() + 92.0f && y >= genY() && y < genY() + 24.0f)
            {
                std::uniform_int_distribution<int> d(1, 999);
                setGesture(8, float(d(fRng)));
                return true;
            }
        }
        return NullKnobsUI::onMouse(ev);
    }

    bool onMotion(const MotionEvent& ev) override
    {
        const float s = uiScale();
        const float x = float(ev.pos.getX()) / s, y = float(ev.pos.getY()) / s;
        const bool h = x >= genX() && x < genX() + 92.0f && y >= genY() && y < genY() + 24.0f;
        if (h != fGenHover)
        {
            fGenHover = h;
            repaint();
        }
        return NullKnobsUI::onMotion(ev);
    }

    void formatValue(uint32_t param, float v, char* buf, size_t n) override
    {
        const double x = nullloopmix::sliderValue(param, v);
        switch (param)
        {
        case 8: std::snprintf(buf, n, "%d", int(x)); break;
        case 12: std::snprintf(buf, n, "%+.1f dB", x); break;
        case 2: case 3: case 4: case 5: case 6: case 7: case 10: std::snprintf(buf, n, "%d%%", int(x)); break;
        default: NullKnobsUI::formatValue(param, v, buf, n);
        }
    }

private:
    std::string fPath[4], fShort[4];
    bool fGenHover = false;
    std::mt19937 fRng { std::random_device {}() };
};

UI* createUI()
{
    return new UILoopMix();
}

END_NAMESPACE_DISTRHO
