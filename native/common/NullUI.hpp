/*
 * NULL JSFX - shared interface for the VST3/CLAP plugins (DGL + NanoVG)
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * The C++ twin of DATA/Effects/null_jsfx/gfx/null_gfx.jsfx-inc: same design units, header,
 * cards, slider, knobs, plots, meters and scopes, so the GFX JSFX and the VST3/CLAP look
 * alike. A One Slider plugin derives from NullOneSliderUI (360x240), an Essentials or
 * Advanced plugin from NullKnobsUI; both implement drawDisplay().
 */

#pragma once

#include "DistrhoUI.hpp"
#include "NullPlugin.hpp"
#include "NullTheme.hpp"
#include "NullFonts.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

// the plugin's factory presets (written by tools/build_presets.py into the plugin's folder)
#if __has_include("FactoryPresets.hpp")
#include "FactoryPresets.hpp"
#define NULL_UI_PRESETS 1
#else
#define NULL_UI_PRESETS 0
#endif
#ifndef NULL_UI_HINTS
#define NULL_UI_HINTS 0 // FactoryPresets.hpp defines it with the hint texts (kHints)
#endif

START_NAMESPACE_DISTRHO

class NullUI : public UI
{
public:
    // design size in design units (the window starts at this size times the display scale)
    const uint kWidth, kHeight;

    explicit NullUI(uint width = 360, uint height = 240)
        : UI(width, height, false), kWidth(width), kHeight(height)
    {
        // We scale drawing and mouse input ourselves (onNanoDisplay, uiScale) instead of DPF's
        // automatic scaling, which stretches a 1x frame and blurs the text when resized.
        const double sf = getScaleFactor();
        setGeometryConstraints(uint(kWidth * sf), uint(kHeight * sf), true, false);
        // the size this instance's window had when it was closed (issue #427, NullWindowSize.hpp),
        // read before any resize below can overwrite it
        uint w = uint(kWidth * sf), h = uint(kHeight * sf);
        if (NullPluginWindow* const p = pluginWindow())
            if (p->uiZoomW > 0.0 && p->uiZoomH > 0.0)
            {
                w = std::max(w, uint(std::lround(double(kWidth) * sf * p->uiZoomW)));
                h = std::max(h, uint(std::lround(double(kHeight) * sf * p->uiZoomH)));
                fAnnounceSize = w != uint(kWidth * sf) || h != uint(kHeight * sf);
            }
        fSizeReady = true;
        if (w != getWidth() || h != getHeight())
        {
            setSize(w, h);
            // An embedded window is not "closed", so DPF's Window::setSize leaves the widget at
            // the design size and waits for a configure event, which Windows does not send for
            // the first size (issue #329). The frame (NanoVG, widget size) then stays 1x and is
            // stretched over the scaled viewport, while uiScale() reads 1 and the mouse lands
            // 1.5x off at 150 %. Set the widget to the window size here as well.
            Widget::setSize(getWindow().getWidth(), getWindow().getHeight());
        }
        createFontFromMemory("noto", kNotoSansRegular, sizeof(kNotoSansRegular), false);
        createFontFromMemory("noto-bold", kNotoSansBold, sizeof(kNotoSansBold), false);
        // A VST3 host learns the size from DPF right after the interface is built (postInit), a
        // CLAP host only from a request: it asked get_size before the interface existed and got
        // the default. So a window that opens at a kept size asks the host once, from the first
        // idle (after DPF's initialisation, when setSize reaches the host).
        if (fAnnounceSize)
            getWindow().addIdleCallback(&fSizeAnnouncer);
    }

    ~NullUI() override
    {
        if (fAnnounceSize)
            getWindow().removeIdleCallback(&fSizeAnnouncer);
    }

protected:
    // ---- window size (issue #427) --------------------------------------------------------------

    // the plugin instance's kept window size (NullWindowSize.hpp)
    NullPluginWindow* pluginWindow() const
    {
#if DISTRHO_PLUGIN_WANT_DIRECT_ACCESS
        return static_cast<NullPluginWindow*>(getPluginInstancePointer());
#else
        return nullptr;
#endif
    }

    // every resize (the user dragging the host's window, the host's own sizes) is kept by the
    // instance, as a factor of the default size, for the next time the window opens
    void onResize(const ResizeEvent& ev) override
    {
        UI::onResize(ev);
        if (!fSizeReady)
            return;
        NullPluginWindow* const p = pluginWindow();
        const double sf = getScaleFactor();
        if (p == nullptr || ev.size.getWidth() == 0 || ev.size.getHeight() == 0 || sf <= 0.0)
            return;
        p->uiZoomW = double(ev.size.getWidth()) / (double(kWidth) * sf);
        p->uiZoomH = double(ev.size.getHeight()) / (double(kHeight) * sf);
    }

    struct SizeAnnouncer : public DGL_NAMESPACE::IdleCallback
    {
        NullUI& ui;
        bool pending = true;
        explicit SizeAnnouncer(NullUI& u) : ui(u) {}
        void idleCallback() override
        {
            if (!pending)
                return;
            pending = false;
            ui.setSize(ui.getWidth(), ui.getHeight()); // after initialisation DPF asks the host
        }
    };
    bool fSizeReady = false;
    bool fAnnounceSize = false;
    SizeAnnouncer fSizeAnnouncer { *this };

    // ---- layout export ------------------------------------------------------------------------
    // For the 3D hardware renders (tools/hardware/layout.py): with NULL_UI_LAYOUT=<file> in the
    // environment, every frame writes what it drew (cards, knobs, sliders, selectors, tabs, the
    // header's buttons, keyboards; design units) to that file as JSON. Without it nothing is
    // recorded and nothing is written.
    struct LayoutItem { const char* kind; float x, y, w, h, v; std::string label; };
    std::vector<LayoutItem> fLayoutItems;
    const char* const fLayoutPath = std::getenv("NULL_UI_LAYOUT");
    const char* fLayoutLabel = "";

    void layoutNote(const char* kind, float x, float y, float w, float h, float v = -1.0f, const char* lbl = nullptr)
    {
        if (fLayoutPath)
            fLayoutItems.push_back({ kind, x, y, w, h, v, lbl ? lbl : fLayoutLabel });
    }

    void layoutFlush()
    {
        fLayoutLabel = "";
        if (!fLayoutPath)
            return;
        if (FILE* f = std::fopen(fLayoutPath, "w"))
        {
            std::fprintf(f, "{\"width\": %u, \"height\": %u, \"items\": [", kWidth, kHeight);
            for (size_t i = 0; i < fLayoutItems.size(); ++i)
            {
                const LayoutItem& it = fLayoutItems[i];
                std::string l;
                for (char ch : it.label)
                    if (ch == '"' || ch == '\\')
                        l += '\\', l += ch;
                    else if (ch >= ' ')
                        l += ch;
                std::fprintf(f, "%s\n {\"kind\": \"%s\", \"x\": %.2f, \"y\": %.2f, \"w\": %.2f, \"h\": %.2f, \"v\": %.4f, \"label\": \"%s\"}",
                             i ? "," : "", it.kind, it.x, it.y, it.w, it.h, it.v, l.c_str());
            }
            std::fprintf(f, "\n]}\n");
            std::fclose(f);
        }
        fLayoutItems.clear();
    }

    // ---- helpers -----------------------------------------------------------------------------

    static Color col(uint32_t rgb, float alpha = 1.0f)
    {
        return Color(int((rgb >> 16) & 0xff), int((rgb >> 8) & 0xff), int(rgb & 0xff), alpha);
    }

    static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

    float uiScale() const { return float(getWidth()) / float(kWidth); }

    // the plugin instance (DISTRHO_PLUGIN_WANT_DIRECT_ACCESS) for its Taps
    nulljsfx::Taps* taps() const
    {
#if DISTRHO_PLUGIN_WANT_DIRECT_ACCESS
        auto* p = static_cast<NullPluginBase*>(getPluginInstancePointer());
        return p ? &p->taps : nullptr;
#else
        return nullptr;
#endif
    }

    // NanoVG sizes text by its line height (ascent + descent), REAPER's gfx_setfont in the GFX
    // JSFX by the em size; Noto Sans has ascent + descent = 1.362 em
    static constexpr float kNotoLineToEm = 1.362f;

    // DPF's NanoVG::text and textBounds print an assertion ("string != nullptr && string[0] !=
    // '\0'") for an empty string and draw nothing. A display line with nothing to show (Delay's
    // status lines at the defaults) did that every frame, hundreds of lines a second on the
    // host's console. These hide NanoVG's two for every NullUI and skip an empty string quietly:
    // nothing drawn, as before, so nothing looks different. GFX's gfx_drawstr("") is silent already.
    float text(float x, float y, const char* str, const char* end)
    {
        if (str == nullptr || str[0] == '\0')
            return x;
        return NanoVG::text(x, y, str, end);
    }

    float textBounds(float x, float y, const char* str, const char* end, Rectangle<float>& bounds)
    {
        if (str == nullptr || str[0] == '\0')
        {
            bounds = Rectangle<float>(x, y, 0.0f, 0.0f);
            return 0.0f;
        }
        return NanoVG::textBounds(x, y, str, end, bounds);
    }

    // text with letter spacing, in Noto Sans (bold from the bold face, like the GFX 'b' flag)
    void label(float x, float y, int align, float size, float spacing, uint32_t rgb, const char* str, bool bold = false)
    {
        if (bold)
            fontFace("noto-bold");
        fontSize(size * kNotoLineToEm);
        textLetterSpacing(spacing);
        textAlign(align | ALIGN_MIDDLE);
        fillColor(col(rgb));
        text(x, y, str, nullptr);
        textLetterSpacing(0.0f);
        if (bold)
            fontFace("noto");
    }

    void drawLogo(float x, float y, float size)
    {
        beginPath();
        roundedRect(x + 0.5f, y + 0.5f, size - 1.0f, size - 1.0f, size * 0.15f);
        fillColor(col(theme::kLogoTile));
        fill();
        strokeColor(col(theme::kLogoEdge));
        strokeWidth(1.0f);
        stroke();

        beginPath();
        // the mirrored "N" of assets/img/logo.svg, the same four points as ng_logo
        moveTo(x + size * 0.30f, y + size * 0.25f);
        lineTo(x + size * 0.30f, y + size * 0.75f);
        lineTo(x + size * 0.70f, y + size * 0.25f);
        lineTo(x + size * 0.70f, y + size * 0.75f);
        strokePaint(linearGradient(x, y + size * 0.75f, x, y + size * 0.25f, col(theme::kIconLo), col(theme::kIconHi)));
        strokeWidth(size * 0.075f);
        lineJoin(ROUND);
        lineCap(ROUND);
        stroke();
        lineCap(BUTT);
    }

    void drawHeader(const char* name, const char* category)
    {
        fLayoutItems.clear();
        layoutNote("logo", 14.0f, 10.0f, 24.0f, 24.0f, -1.0f, "NULL JSFX");
        drawLogo(14.0f, 10.0f, 24.0f);
        label(46.0f, 15.0f, ALIGN_LEFT, 8.5f, 2.5f, theme::kMuted, "NULL JSFX", true);
        label(46.0f, 28.0f, ALIGN_LEFT, 15.0f, 2.0f, theme::kText, name, true);
        label(kWidth - 14.0f, 15.0f, ALIGN_RIGHT, 7.5f, 2.0f, theme::kSlogan, "AUDIO WITHOUT NOISE", true);
        if (numPresets() > 0)
            drawHistBar();
        if (numPresets() > 0)
            drawPresetBox();
        else
            label(kWidth - 14.0f, 29.0f, ALIGN_RIGHT, 8.5f, 2.0f, theme::kMuted, category, true);

        beginPath();
        moveTo(0, 44.5f);
        lineTo(kWidth, 44.5f);
        strokeColor(col(theme::kBorder));
        strokeWidth(1.0f);
        stroke();
    }

    // ---- factory presets ---------------------------------------------------------------------
    // The twin of the GFX selector (ng_pre_* in null_gfx.jsfx-inc): a box in the header in place
    // of the category, the arrows step through the presets, a click on the name opens the list.
    // The name is the preset every parameter matches, or CUSTOM. A preset is applied as one
    // host edit per changed parameter, so the host records it like moving the controls.
    // Subclasses give access to their values with presetGet / presetSet, draw the list last
    // (drawPresetMenu) and pass the mouse to presetMouse / presetMotion first.

    static constexpr float kPresetW = 150.0f, kPresetY = 21.0f, kPresetH = 16.0f, kPresetRow = 15.0f;

    virtual float presetGet(uint32_t) const { return 0.0f; }
    virtual void presetSet(uint32_t, float) {}

    static uint32_t numPresets()
    {
#if NULL_UI_PRESETS
        return nullpresets::kNumPresets;
#else
        return 0;
#endif
    }

    static const char* presetName(int p)
    {
#if NULL_UI_PRESETS
        return nullpresets::kPresets[p].name;
#else
        (void)p;
        return "";
#endif
    }

    // a parameter the presets, A/B and undo leave alone (FactoryPresets.hpp kKeep: the switch
    // of a file slider, such as Noise Reduction's Use Noise File; 4.2)
    static bool presetKept(uint32_t i)
    {
#if NULL_UI_PRESETS && defined(NULL_UI_KEEP)
        for (uint32_t k = 0; k < nullpresets::kNumKeep; ++k)
            if (nullpresets::kKeep[k] == i)
                return true;
#else
        (void)i;
#endif
        return false;
    }

    // the first preset every parameter matches (to 1e-4, relative above 1), or -1
    int presetMatch() const
    {
#if NULL_UI_PRESETS
        for (uint32_t p = 0; p < nullpresets::kNumPresets; ++p)
        {
            bool same = true;
            for (uint32_t i = 0; i < nullpresets::kNumValues && same; ++i)
            {
                if (presetKept(i))
                    continue;
                const float v = nullpresets::kPresets[p].values[i];
                same = std::fabs(presetGet(i) - v) <= 1e-4f * std::max(1.0f, std::fabs(v));
            }
            if (same)
                return int(p);
        }
#endif
        return -1;
    }

    void presetLoad(int p)
    {
#if NULL_UI_PRESETS
        if (p < 0 || p >= int(nullpresets::kNumPresets))
            return;
        for (uint32_t i = 0; i < nullpresets::kNumValues; ++i)
        {
            const float v = nullpresets::kPresets[p].values[i];
            if (presetKept(i) || presetGet(i) == v)
                continue;
            editParameter(i, true);
            presetSet(i, v);
            editParameter(i, false);
        }
        histEnd();
#else
        (void)p;
#endif
        repaint();
    }

    float presetX() const { return float(kWidth) - 14.0f - kPresetW; }
    int presetRows() const
    {
        return std::max(1, std::min(int(numPresets()), int((float(kHeight) - 54.0f) / kPresetRow)));
    }
    int presetCols() const { return (int(numPresets()) + presetRows() - 1) / presetRows(); }
    float presetMenuX() const { return presetX() - float(presetCols() - 1) * kPresetW; }

    bool inPresetBox(float x, float y) const
    {
        return x >= presetX() && x < presetX() + kPresetW && y >= kPresetY && y < kPresetY + kPresetH;
    }

    int presetItemAt(float x, float y) const
    {
        const float x0 = presetMenuX();
        if (x < x0 || y < 44.0f)
            return -1;
        const int col = int((x - x0) / kPresetW), row = int((y - 44.0f) / kPresetRow);
        if (col >= presetCols() || row >= presetRows())
            return -1;
        const int i = col * presetRows() + row;
        return i < int(numPresets()) ? i : -1;
    }

    void drawPresetBox()
    {
        const float x0 = presetX(), y0 = kPresetY;
        layoutNote("select", x0, y0, kPresetW, kPresetH, -1.0f, "PRESET");
        beginPath();
        roundedRect(x0 + 0.5f, y0 + 0.5f, kPresetW - 1.0f, kPresetH - 1.0f, 4.0f);
        fillColor(col(theme::kBackground));
        fill();
        strokeColor(col(fPresetHoverBox || fPresetOpen ? theme::kTrackHover : theme::kBorder));
        strokeWidth(1.0f);
        stroke();
        const int cur = presetMatch();
        label(x0 + kPresetW * 0.5f, y0 + 8.0f, ALIGN_CENTER, 7.5f, 0.3f, cur >= 0 ? theme::kText : theme::kMuted,
              cur >= 0 ? presetName(cur) : "CUSTOM", true);
        drawArrow(x0 + 7.0f, y0 + 8.0f, -1.0f);
        drawArrow(x0 + kPresetW - 7.0f, y0 + 8.0f, 1.0f);
        if (fFocus == 1)
            drawRing(x0 - 2.0f, y0 - 2.0f, kPresetW + 4.0f, 20.0f);
    }

    // the open list, under the selector; call it after everything else
    void drawPresetMenu()
    {
        if (!fPresetOpen)
            return;
        const int n = int(numPresets()), rows = presetRows(), cols = presetCols(), cur = presetMatch();
        const float x0 = presetMenuX();
        beginPath();
        roundedRect(x0 + 0.5f, 40.5f, float(cols) * kPresetW - 1.0f, float(rows) * kPresetRow + 7.0f, 4.0f);
        fillColor(col(theme::kCard));
        fill();
        strokeColor(col(theme::kTrackHover));
        strokeWidth(1.0f);
        stroke();
        for (int i = 0; i < n; ++i)
        {
            const float x = x0 + float(i / rows) * kPresetW, y = 44.0f + float(i % rows) * kPresetRow;
            if (i == fPresetHover)
            {
                beginPath();
                rect(x + 2.0f, y, kPresetW - 4.0f, kPresetRow);
                fillColor(col(0x2d2b28));
                fill();
            }
            label(x + 12.0f, y + kPresetRow * 0.5f, ALIGN_LEFT, 7.5f, 0.3f,
                  i == cur || i == fPresetHover ? theme::kText : theme::kMuted, presetName(i), true);
            if (i == cur)
            {
                beginPath();
                rect(x + 4.0f, y + kPresetRow * 0.5f - 1.5f, 3.0f, 3.0f);
                fillColor(col(theme::kAccent));
                fill();
            }
        }
    }

    bool presetOpen() const { return fPresetOpen; }
    void presetClose() { fPresetOpen = false; }

    // a press on the selector or while the list is open; true when it took the event
    bool presetMouse(const MouseEvent& ev)
    {
        if (numPresets() == 0 || !ev.press)
            return false;
        const float s = uiScale();
        const float x = float(ev.pos.getX()) / s, y = float(ev.pos.getY()) / s;
        if (fPresetOpen)
        {
            // a click anywhere closes the list; on an item it also loads that preset
            fPresetOpen = false;
            if (ev.button == 1)
                presetLoad(presetItemAt(x, y));
            repaint();
            return true;
        }
        if (ev.button == 1 && histClick(x, y, (ev.mod & kModifierShift) != 0))
            return true;
        if (ev.button != 1 || !inPresetBox(x, y))
            return false;
        const int n = int(numPresets()), cur = presetMatch();
        if (x < presetX() + 22.0f)
            presetLoad(cur < 0 ? n - 1 : (cur + n - 1) % n);
        else if (x >= presetX() + kPresetW - 22.0f)
            presetLoad((cur + 1) % n);
        else
        {
            fPresetOpen = true;
            fPresetHover = -1;
            repaint();
        }
        return true;
    }

    // hover over the selector and the list; true while the list is open (it takes the motion)
    bool presetMotion(const MotionEvent& ev)
    {
        if (numPresets() == 0)
            return false;
        const float s = uiScale();
        const float x = float(ev.pos.getX()) / s, y = float(ev.pos.getY()) / s;
        const bool box = inPresetBox(x, y);
        const int item = fPresetOpen ? presetItemAt(x, y) : -1;
        const int hist = fPresetOpen ? -1 : histAt(x, y);
        if (box != fPresetHoverBox || item != fPresetHover || hist != fHistHover)
        {
            fPresetHoverBox = box;
            fPresetHover = item;
            fHistHover = hist;
            repaint();
        }
        return fPresetOpen;
    }

    // ---- A/B and undo/redo ---------------------------------------------------------------------
    // The twin of ng_hist* in null_gfx.jsfx-inc: undo, redo, A, B and a copy button left of the
    // slogan, over the parameters the presets set. The subclasses call histTouch() before the UI
    // changes a value and histEnd() when the edit is over (mouse up, or after a one-shot change):
    // the values from before it then go on the undo list, and the redo list empties. A and B are
    // two sets of values: a click on the other letter keeps the values in this one and loads that
    // one (the first time it starts as a copy); A>B (B>A) copies this one into the other. Loading
    // the other letter, undo and redo are steps like an edit, applied as host edits. Up to 32
    // steps (fewer when 32 would not fit in 16000 bytes as doubles, like the GFX strings).

    void histTouch()
    {
        const uint32_t n = numPresets() > 0 ? histCount() : 0;
        if (n == 0 || fHistApplying || fHistPending)
            return;
        histStore(fHistPre);
        fHistPending = true;
    }

    void histEnd()
    {
        if (!fHistPending)
            return;
        fHistPending = false;
        if (!histSame(fHistPre))
        {
            histPush(fHistUndo, fHistUndoCount, fHistUndoPos, fHistPre);
            fHistRedoCount = 0;
        }
    }

    static uint32_t histCount()
    {
#if NULL_UI_PRESETS
        return nullpresets::kNumValues;
#else
        return 0;
#endif
    }

    uint32_t histDepth() const
    {
        return uint32_t(std::max(1, std::min(32, int(16000 / (8 * std::max<uint32_t>(1, histCount()))))));
    }

    void histStore(std::vector<float>& to) const
    {
        to.resize(histCount());
        for (uint32_t i = 0; i < histCount(); ++i)
            to[i] = presetGet(i);
    }

    bool histSame(const std::vector<float>& a) const
    {
        for (uint32_t i = 0; i < histCount() && i < a.size(); ++i)
            if (!presetKept(i) && a[i] != presetGet(i))
                return false;
        return true;
    }

    void histApply(const std::vector<float>& a)
    {
        fHistApplying = true;
        for (uint32_t i = 0; i < histCount() && i < a.size(); ++i)
        {
            if (presetKept(i) || presetGet(i) == a[i])
                continue;
            editParameter(i, true);
            presetSet(i, a[i]);
            editParameter(i, false);
        }
        fHistApplying = false;
    }

    void histPush(std::vector<std::vector<float>>& list, uint32_t& count, uint32_t& pos, const std::vector<float>& v)
    {
        const uint32_t d = histDepth();
        if (list.size() != d)
            list.assign(d, std::vector<float>());
        list[pos] = v;
        pos = (pos + 1) % d;
        count = std::min(count + 1, d);
    }

    void histPop(std::vector<std::vector<float>>& list, uint32_t& count, uint32_t& pos)
    {
        const uint32_t d = histDepth();
        pos = (pos + d - 1) % d;
        --count;
        histApply(list[pos]);
    }

    static uint32_t numDice()
    {
#if NULL_UI_PRESETS && defined(NULL_UI_DICE)
        return nullpresets::kNumDice;
#else
        return 0;
#endif
    }

    // a number in [0, 1) for the dice (the interface only, so it need not match the JSFX's rand)
    double diceRand()
    {
        fDiceState = fDiceState * 6364136223846793005ull + 1442695040888963407ull;
        return double(fDiceState >> 11) * (1.0 / 9007199254740992.0);
    }

    // the dice, as ng_dice_roll in null_gfx.jsfx-inc: every listed parameter moves by up to a quarter
    // of its range (full: anywhere in it; a log one on its log scale), snapped to its step
    void diceRoll(bool full)
    {
#if NULL_UI_PRESETS && defined(NULL_UI_DICE)
        fHistApplying = true;
        for (uint32_t k = 0; k < nullpresets::kNumDice; ++k)
        {
            const nullpresets::DiceParam& d = nullpresets::kDice[k];
            const double lo = d.lo, hi = d.hi, cur = presetGet(d.index);
            double t = d.log ? std::log(std::max(lo, cur) / lo) / std::log(hi / lo) : (cur - lo) / (hi - lo);
            t = full ? diceRand() : std::max(0.0, std::min(1.0, t + (diceRand() * 2.0 - 1.0) * 0.25));
            double v = d.log ? lo * std::exp(t * std::log(hi / lo)) : lo + t * (hi - lo);
            if (d.step > 0.0f)
                v = lo + std::floor((v - lo) / d.step + 0.5) * d.step;
            const float f = float(std::max(lo, std::min(hi, v)));
            if (f == presetGet(d.index))
                continue;
            editParameter(d.index, true);
            presetSet(d.index, f);
            editParameter(d.index, false);
        }
        fHistApplying = false;
#else
        (void)full;
#endif
    }

    // a click on the buttons: 1 undo, 2 redo, 3 A, 4 B, 5 copy, 6 dice (Shift: full)
    void histRequest(int req, bool shift = false)
    {
        fHistPending = false;
        std::vector<float> cur;
        histStore(cur);
        if (req == 1 && fHistUndoCount > 0)
        {
            histPush(fHistRedo, fHistRedoCount, fHistRedoPos, cur);
            histPop(fHistUndo, fHistUndoCount, fHistUndoPos);
        }
        else if (req == 2 && fHistRedoCount > 0)
        {
            histPush(fHistUndo, fHistUndoCount, fHistUndoPos, cur);
            histPop(fHistRedo, fHistRedoCount, fHistRedoPos);
        }
        else if ((req == 3 || req == 4) && req - 3 != fHistAB)
        {
            fHistSlot[fHistAB] = cur;
            fHistAB = req - 3;
            if (fHistHasB)
            {
                histApply(fHistSlot[fHistAB]);
                if (!histSame(cur))
                {
                    histPush(fHistUndo, fHistUndoCount, fHistUndoPos, cur);
                    fHistRedoCount = 0;
                }
            }
            else
                fHistHasB = true;
        }
        else if (req == 5)
        {
            fHistSlot[1 - fHistAB] = cur;
            fHistHasB = true;
        }
        else if (req == 6)
        {
            diceRoll(shift);
            if (!histSame(cur))
            {
                histPush(fHistUndo, fHistUndoCount, fHistUndoPos, cur);
                fHistRedoCount = 0;
            }
        }
        repaint();
    }

    // the buttons: x and width in design units, at y 9.5..20.5, right-aligned 143 from the edge
    static constexpr float kHistY = 9.5f, kHistH = 11.0f;
    float histX(int b) const
    {
        static const float off[6] = { 88.0f, 72.0f, 52.0f, 36.0f, 20.0f, 106.0f };
        return float(kWidth) - 143.0f - off[b];
    }
    static float histW(int b) { return b == 4 ? 20.0f : 14.0f; }
    bool histOn(int b) const { return b == 0 ? fHistUndoCount > 0 : b == 1 ? fHistRedoCount > 0 : true; }
    static int histButtons() { return numDice() > 0 ? 6 : 5; }

    int histAt(float x, float y) const
    {
        if (numPresets() == 0 || histCount() == 0 || y < kHistY || y >= kHistY + kHistH)
            return -1;
        for (int b = 0; b < histButtons(); ++b)
            if (histOn(b) && x >= histX(b) && x < histX(b) + histW(b))
                return b;
        return -1;
    }

    bool histClick(float x, float y, bool shift = false)
    {
        const int b = histAt(x, y);
        if (b < 0)
            return false;
        histRequest(b + 1, shift);
        return true;
    }

    // curved arrow for undo (dir -1, head on the left) and redo (1), like ng_h_arrow
    void drawHistArrow(float x, float dir, uint32_t rgb)
    {
        const float cx = x - dir, r = 3.2f, hp = 0.5f * float(M_PI);
        beginPath();
        if (dir < 0.0f)
            arc(cx, 16.0f, r, -hp, hp, CW);
        else
            arc(cx, 16.0f, r, hp, 3.0f * hp, CW);
        moveTo(cx - dir * 2.2f, 11.2f);
        lineTo(cx, 12.8f);
        lineTo(cx - dir * 2.2f, 14.4f);
        strokeColor(col(rgb));
        strokeWidth(1.0f);
        stroke();
    }

    void drawHistBar()
    {
        if (histCount() == 0)
            return;
        for (int b = 0; b < histButtons(); ++b)
        {
            const float x = histX(b), w = histW(b);
            layoutNote("button", x, kHistY, w, kHistH, -1.0f, "header");
            const bool on = histOn(b), hover = on && b == fHistHover;
            const bool lit = (b == 2 && fHistAB == 0) || (b == 3 && fHistAB == 1);
            beginPath();
            roundedRect(x + 0.5f, kHistY + 0.5f, w - 1.0f, kHistH - 1.0f, 3.0f);
            fillColor(col(theme::kBackground));
            fill();
            strokeColor(col(lit ? theme::kAccent : hover ? theme::kTrackHover : theme::kBorder));
            strokeWidth(1.0f);
            stroke();
            const uint32_t fg = !on ? theme::kLogoEdge : lit || hover ? theme::kText : theme::kMuted;
            if (b == 5)
            {
                // the dice: a die face with three pips, like ng_h_bar
                beginPath();
                roundedRect(x + 3.0f, 11.5f, 8.0f, 7.0f, 1.5f);
                strokeColor(col(fg));
                strokeWidth(1.0f);
                stroke();
                for (int k = 0; k < 3; ++k)
                {
                    beginPath();
                    circle(x + 5.0f + 2.0f * float(k), 13.3f + 1.7f * float(k), 0.75f);
                    fillColor(col(fg));
                    fill();
                }
            }
            else if (b < 2)
                drawHistArrow(x + 7.0f, b == 0 ? -1.0f : 1.0f, fg);
            else
                label(x + w * 0.5f, 15.0f, ALIGN_CENTER, 7.0f, 0.0f, fg,
                      b == 2 ? "A" : b == 3 ? "B" : fHistAB ? "B>A" : "A>B", true);
        }
    }

    void card(float x, float y, float w, float h)
    {
        layoutNote("card", x, y, w, h, -1.0f, "");
        beginPath();
        roundedRect(x + 0.5f, y + 0.5f, w - 1.0f, h - 1.0f, 6.0f);
        fillColor(col(theme::kCard));
        fill();
        strokeColor(col(theme::kBorder));
        strokeWidth(1.0f);
        stroke();
    }

    // horizontal slider (the One Slider series); norm 0..1, bipolar fills from the centre
    void drawSlider(float x, float y, float w, float norm, bool bipolar, bool lit)
    {
        const float th = 6.0f;
        const float tx = x + norm * w;
        layoutNote("slider", x, y - th * 0.5f, w, th, norm);
        const float f0 = bipolar ? x + w * 0.5f : x;

        beginPath();
        roundedRect(x, y - th * 0.5f, w, th, th * 0.5f);
        fillColor(col(lit ? theme::kTrackHover : theme::kBorder));
        fill();

        if (std::fabs(tx - f0) > 0.25f)
        {
            beginPath();
            rect(std::fmin(f0, tx), y - th * 0.5f, std::fabs(tx - f0), th);
            fillColor(col(theme::kAccent));
            fill();
        }

        if (bipolar)
        {
            beginPath();
            moveTo(x + w * 0.5f, y - th * 0.5f - 4.0f);
            lineTo(x + w * 0.5f, y - th * 0.5f - 7.0f);
            strokeColor(col(theme::kMuted));
            strokeWidth(1.0f);
            stroke();
        }

        // thumb: shadow, grey-gradient body like the site icons, dark grip line
        const float tw = 12.0f, tth = 22.0f;
        beginPath();
        roundedRect(tx - tw * 0.5f, y - tth * 0.5f + 2.0f, tw, tth, 3.0f);
        fillColor(Color(0, 0, 0, 0.35f));
        fill();

        beginPath();
        roundedRect(tx - tw * 0.5f, y - tth * 0.5f, tw, tth, 3.0f);
        fillPaint(linearGradient(tx, y - tth * 0.5f, tx, y + tth * 0.5f, col(theme::kIconHi), col(theme::kIconLo)));
        fill();

        beginPath();
        rect(tx - 1.0f, y - tth * 0.3f, 2.0f, tth * 0.6f);
        fillColor(col(theme::kCard));
        fill();
    }

    // knob (same as ng_knob): body radius r, value arc on a track at r + 10; norm 0..1
    void drawKnob(float x, float y, float r, float norm, bool bipolar, bool lit)
    {
        const float tr = r + 10.0f, amax = 0.75f * float(M_PI);
        layoutNote("knob", x - r, y - r, 2.0f * r, 2.0f * r, norm);
        const float ang = (norm * 2.0f - 1.0f) * amax, a0 = bipolar ? 0.0f : -amax;
        // NanoVG angles: 0 = right, clockwise; ours: 0 = up, clockwise
        const float off = -0.5f * float(M_PI);

        beginPath();
        arc(x, y, tr, -amax + off, amax + off, CW);
        strokeColor(col(lit ? theme::kTrackHover : theme::kBorder));
        strokeWidth(4.0f);
        stroke();
        if (std::fabs(ang - a0) > 0.001f)
        {
            beginPath();
            arc(x, y, tr, std::fmin(a0, ang) + off, std::fmax(a0, ang) + off, CW);
            strokeColor(col(theme::kAccent));
            stroke();
        }
        if (bipolar)
        {
            beginPath();
            // centre mark inside the track, clear of the label above the knob
            moveTo(x, y - tr + 3.5f);
            lineTo(x, y - tr + 6.5f);
            strokeColor(col(theme::kMuted));
            strokeWidth(1.0f);
            stroke();
        }

        // body: shadow, grey-gradient rim like the site icons, dark cap
        beginPath();
        circle(x, y + 2.0f, r + 1.5f);
        fillColor(Color(0, 0, 0, 0.35f));
        fill();
        beginPath();
        circle(x, y - 1.0f, r);
        fillPaint(linearGradient(x, y + r, x, y - r, col(theme::kIconLo), col(theme::kIconHi)));
        fill();
        beginPath();
        circle(x, y - 1.0f, r - 3.0f);
        fillPaint(linearGradient(x, y + r, x, y - r, col(theme::kCard), col(theme::kCapTop)));
        fill();

        // pointer
        beginPath();
        moveTo(x + std::sin(ang) * r * 0.25f, y - std::cos(ang) * r * 0.25f);
        lineTo(x + std::sin(ang) * r * 0.72f, y - std::cos(ang) * r * 0.72f);
        strokeColor(col(theme::kText));
        strokeWidth(2.4f);
        lineCap(ROUND);
        stroke();
        lineCap(BUTT);
    }

    // small chevron at (x, y) pointing left (dir -1) or right (1), like ng_arrow
    void drawArrow(float x, float y, float dir)
    {
        beginPath();
        moveTo(x - dir * 1.5f, y - 3.0f);
        lineTo(x + dir * 1.5f, y);
        lineTo(x - dir * 1.5f, y + 3.0f);
        strokeColor(col(theme::kMuted));
        strokeWidth(1.0f);
        stroke();
    }

    // ---- keyboard (2026-12-25), the twin of ng_keys / ng_kf / ng_kval in null_gfx.jsfx-inc ----
    // Tab and Shift+Tab move a focus ring through the preset selector, the tab bar and the
    // controls in Tab order; Esc clears it, and so does a click. On the focused control
    // Left/Down and Right/Up step it (1% of the range, at least one step; Shift one step; a
    // log knob 1% of its log scale, Shift 0.1%), Page Down/Up ten steps, Home/End the ends,
    // Backspace/Delete the default; a selector, the tab bar and the preset selector step by
    // one option. Keys the UI does not use go back to the host (onKeyboard returns false).

    int fFocus = 0; // the focused item in Tab order, from 1; 0 for none

    // -1, 1 for a step key (Left/Down, Right/Up), -10, 10 for Page Down/Up, else 0
    static int keyDir(uint key)
    {
        switch (key)
        {
        case kKeyLeft: case kKeyDown: return -1;
        case kKeyRight: case kKeyUp: return 1;
        case kKeyPageDown: return -10;
        case kKeyPageUp: return 10;
        default: return 0;
        }
    }

    // the plain step of a slider: 1% of its range, on its step grid, at least one step
    static float keyStep(float lo, float hi, float step)
    {
        return step > 0.0f ? std::max(step, std::floor((hi - lo) / 100.0f / step + 0.5f) * step) : (hi - lo) / 100.0f;
    }

    // the keys on a focused value in [lo, hi]; took = whether the key was one of them
    static float keyValue(uint key, bool shift, float v, float lo, float hi, float def, float fine, float coarse,
                          bool& took)
    {
        took = true;
        if (const int d = keyDir(key))
            return clampf(v + float(d) * (shift ? fine : coarse), lo, hi);
        if (key == kKeyHome)
            return lo;
        if (key == kKeyEnd)
            return hi;
        if (key == kKeyBackspace || key == kKeyDelete)
            return def;
        took = false;
        return v;
    }

    // the keys on a focused list of n options: the new index; took as above
    static int keyOption(uint key, int cur, int n, bool& took)
    {
        took = true;
        if (const int d = keyDir(key))
            return std::max(0, std::min(n - 1, cur + (d > 0 ? 1 : -1)));
        if (key == kKeyHome)
            return 0;
        if (key == kKeyEnd)
            return n - 1;
        took = false;
        return cur;
    }

    // the focus ring, as ng_ring
    void drawRing(float x, float y, float w, float h)
    {
        beginPath();
        roundedRect(x + 0.5f, y + 0.5f, w - 1.0f, h - 1.0f, 4.0f);
        strokeColor(col(theme::kAccent));
        strokeWidth(1.0f);
        stroke();
    }

    // Tab, Shift+Tab and Esc over n focusable items; true when it took the key
    bool focusKey(const KeyboardEvent& ev, int n)
    {
        if (fFocus > n)
            fFocus = n;
        if (ev.key == kKeyTab && n > 0)
        {
            fFocus = (ev.mod & kModifierShift) ? (fFocus <= 1 ? n : fFocus - 1) : (fFocus >= n ? 1 : fFocus + 1);
            repaint();
            return true;
        }
        if (ev.key == kKeyEscape && (fFocus != 0 || presetOpen()))
        {
            fFocus = 0;
            presetClose();
            repaint();
            return true;
        }
        return false;
    }

    // a left click clears the focus (as ng_keys)
    void focusClick(const MouseEvent& ev)
    {
        if (ev.press && ev.button == 1 && fFocus != 0)
        {
            fFocus = 0;
            repaint();
        }
    }

    // the preset selector is item 1 when there are presets
    int presetItems() const { return numPresets() > 0 ? 1 : 0; }

    // a key on the focused preset selector: Left/Right the previous/next preset, Home/End the
    // first/last; true when it took the key
    bool presetKey(uint key)
    {
        const int n = int(numPresets()), cur = presetMatch(), d = keyDir(key);
        if (d < 0)
            presetLoad(cur < 0 ? n - 1 : (cur + n - 1) % n);
        else if (d > 0)
            presetLoad((cur + 1) % n);
        else if (key == kKeyHome)
            presetLoad(0);
        else if (key == kKeyEnd)
            presetLoad(n - 1);
        else
            return false;
        return true;
    }

    // ---- plots (same mapping as ng_plot / ng_freq_x / ng_lin_y) -------------------------------

    float fPX = 0, fPY = 0, fPW = 0, fPH = 0;

    void setPlot(float x, float y, float w, float h) { fPX = x; fPY = y; fPW = w; fPH = h; }
    float freqX(float f) const { return fPX + fPW * std::log(std::fmax(f, 20.0f) / 20.0f) / std::log(1000.0f); }
    float linX(float v, float lo, float hi) const { return fPX + fPW * (v - lo) / (hi - lo); }
    float linY(float v, float lo, float hi) const { return fPY + fPH * (1.0f - (clampf(v, lo, hi) - lo) / (hi - lo)); }

    // log-frequency grid (20 Hz to 20 kHz), dB lines at +-range/2 and 0 on a +-range*2/3 scale
    void gridFreq(float range)
    {
        strokeWidth(1.0f);
        for (int pass = 0; pass < 2; ++pass)
        {
            beginPath();
            for (float d = 10.0f; d <= 10000.0f; d *= 10.0f)
                for (int m = 1; m <= 9; ++m)
                {
                    const float f = float(m) * d;
                    if (f < 20.0f || f > 20000.0f || (m == 1) != (pass == 1))
                        continue;
                    const float x = std::round(freqX(f)) + 0.5f;
                    moveTo(x, fPY);
                    lineTo(x, fPY + fPH);
                }
            strokeColor(col(theme::kBorder, pass == 1 ? 1.0f : 0.5f));
            stroke();
        }
        for (int i = -1; i <= 1; ++i)
        {
            const float db = i * range * 0.5f;
            const float y = std::round(linY(db, -range * 2.0f / 3.0f, range * 2.0f / 3.0f)) + 0.5f;
            beginPath();
            moveTo(fPX, y);
            lineTo(fPX + fPW, y);
            strokeColor(i == 0 ? col(theme::kTrackHover) : col(theme::kBorder, 0.6f));
            stroke();
            char buf[16];
            std::snprintf(buf, sizeof(buf), db > 0 ? "+%g" : "%g", double(db));
            label(fPX - 6.0f, y, ALIGN_RIGHT, 8.0f, 0.0f, theme::kMuted, buf);
        }
        const float capY = fPY + fPH + 11.0f;
        label(freqX(100.0f), capY, ALIGN_CENTER, 8.0f, 0.0f, theme::kMuted, "100");
        label(freqX(1000.0f), capY, ALIGN_CENTER, 8.0f, 0.0f, theme::kMuted, "1k");
        label(freqX(10000.0f), capY, ALIGN_CENTER, 8.0f, 0.0f, theme::kMuted, "10k");
    }

    // plain nx x ny grid with a brighter centre cross when centre is true
    void grid(int nx, int ny, bool centre)
    {
        strokeWidth(1.0f);
        for (int i = 0; i <= nx; ++i)
        {
            const float x = std::round(fPX + fPW * i / nx) + 0.5f;
            const bool c = centre && i * 2 == nx;
            beginPath();
            moveTo(x, fPY);
            lineTo(x, fPY + fPH);
            strokeColor(c ? col(theme::kTrackHover) : col(theme::kBorder, 0.6f));
            stroke();
        }
        for (int i = 0; i <= ny; ++i)
        {
            const float y = std::round(fPY + fPH * i / ny) + 0.5f;
            const bool c = centre && i * 2 == ny;
            beginPath();
            moveTo(fPX, y);
            lineTo(fPX + fPW, y);
            strokeColor(c ? col(theme::kTrackHover) : col(theme::kBorder, 0.6f));
            stroke();
        }
    }

    // curve through n points (x, y in design units); fillToY >= 0 also shades down/up to that y
    void curve(const float* xs, const float* ys, int n, float fillToY = -1.0f)
    {
        if (n < 2)
            return;
        scissor(fPX, fPY, fPW, fPH);
        if (fillToY >= 0.0f)
        {
            beginPath();
            moveTo(xs[0], fillToY);
            for (int i = 0; i < n; ++i)
                lineTo(xs[i], ys[i]);
            lineTo(xs[n - 1], fillToY);
            closePath();
            fillColor(col(theme::kAccent, 0.10f));
            fill();
        }
        beginPath();
        moveTo(xs[0], ys[0]);
        for (int i = 1; i < n; ++i)
            lineTo(xs[i], ys[i]);
        strokeColor(col(theme::kAccent));
        strokeWidth(2.0f);
        lineJoin(ROUND);
        stroke();
        resetScissor();
    }

    // dashed vertical marker at x
    void dashedV(float x, float alpha = 0.5f)
    {
        x = std::round(x) + 0.5f;
        beginPath();
        for (float y = fPY; y < fPY + fPH; y += 6.0f)
        {
            moveTo(x, y);
            lineTo(x, std::fmin(y + 3.0f, fPY + fPH));
        }
        strokeColor(col(theme::kAccent, alpha));
        strokeWidth(1.0f);
        stroke();
    }

    // ---- meters (same as ng_meter / ng_gr_meter) ---------------------------------------------

    static float dbNorm(float db, float lo) { return clampf((db - lo) / -lo, 0.0f, 1.0f); }

    void meter(float x, float y, float w, float h, const char* name, float db, float peakDb, float lo)
    {
        label(x, y + h * 0.5f, ALIGN_LEFT, 7.5f, 1.0f, theme::kMuted, name, true);
        const float bx = x + 30.0f, bw = w - 30.0f;
        beginPath();
        rect(bx, y, bw, h);
        fillColor(col(theme::kBorder));
        fill();
        const float f = dbNorm(db, lo);
        if (f > 0.0f)
        {
            beginPath();
            rect(bx, y, bw * f, h);
            fillColor(col(theme::kAccent));
            fill();
        }
        const float p = dbNorm(peakDb, lo);
        if (p > 0.0f)
        {
            beginPath();
            rect(bx + bw * p - 1.0f, y, 1.0f, h);
            fillColor(col(theme::kText));
            fill();
        }
    }

    void grMeter(float x, float y, float w, float h, const char* name, float gr, float maxDb)
    {
        label(x, y + h * 0.5f, ALIGN_LEFT, 7.5f, 1.0f, theme::kMuted, name, true);
        const float bx = x + 30.0f, bw = w - 30.0f;
        beginPath();
        rect(bx, y, bw, h);
        fillColor(col(theme::kBorder));
        fill();
        const float f = clampf(gr / maxDb, 0.0f, 1.0f);
        if (f > 0.0f)
        {
            beginPath();
            rect(bx + bw * (1.0f - f), y, bw * f, h);
            fillColor(col(theme::kAccent));
            fill();
        }
    }

    // ---- scopes (same as ng_scope / ng_vector), read from the plugin's Taps ------------------

    void scope(float gain)
    {
        nulljsfx::Taps* t = taps();
        if (!t)
            return;
        const uint32_t len = nulljsfx::Taps::kScopeLen, pos = t->scopePos.load(std::memory_order_acquire);
        const int n = int(fPW);
        const uint32_t per = std::max<uint32_t>(1, len / uint32_t(n));
        beginPath();
        for (int i = 0; i < n; ++i)
        {
            float mn = 1.0f, mx = -1.0f;
            for (uint32_t j = 0; j < per; ++j)
            {
                const uint32_t k = (pos + uint32_t(i) * per + j) % len;
                const float v = (t->scopeL[k] + t->scopeR[k]) * 0.5f * gain;
                mn = std::fmin(mn, v);
                mx = std::fmax(mx, v);
            }
            const float x = fPX + float(i) + 0.5f;
            moveTo(x, fPY + fPH * (0.5f - std::fmin(1.0f, mx) * 0.5f));
            lineTo(x, fPY + fPH * (0.5f - std::fmax(-1.0f, mn) * 0.5f) + 0.5f);
        }
        strokeColor(col(theme::kAccent, 0.9f));
        strokeWidth(1.0f);
        stroke();
    }

    void vectorscope(float gain)
    {
        const float cx = fPX + fPW * 0.5f, cy = fPY + fPH * 0.5f, rad = std::fmin(fPW, fPH) * 0.5f;
        beginPath();
        moveTo(cx, cy - rad); lineTo(cx, cy + rad);
        moveTo(cx - rad, cy); lineTo(cx + rad, cy);
        strokeColor(col(theme::kBorder));
        strokeWidth(1.0f);
        stroke();
        nulljsfx::Taps* t = taps();
        if (!t)
            return;
        const uint32_t len = nulljsfx::Taps::kScopeLen;
        beginPath();
        for (uint32_t k = 0; k < len; ++k)
        {
            const float l = t->scopeL[k] * gain, r = t->scopeR[k] * gain;
            const float m = (l + r) * 0.7071f, s = (r - l) * 0.7071f;
            rect(cx + clampf(s, -1.0f, 1.0f) * rad, cy - clampf(m, -1.0f, 1.0f) * rad, 1.0f, 1.0f);
        }
        fillColor(col(theme::kAccent, 0.35f));
        fill();
    }

private:
    bool fPresetOpen = false, fPresetHoverBox = false;
    int fPresetHover = -1;
    std::vector<float> fHistPre, fHistSlot[2];
    std::vector<std::vector<float>> fHistUndo, fHistRedo;
    uint32_t fHistUndoCount = 0, fHistUndoPos = 0, fHistRedoCount = 0, fHistRedoPos = 0;
    int fHistAB = 0, fHistHover = -1;
    uint64_t fDiceState = 0x9E3779B97F4A7C15ull;
    bool fHistHasB = false, fHistPending = false, fHistApplying = false;
};

// ------------------------------------------------------------------------------------------------
// One Slider layout: header, display card (14,54,332,110), slider card (14,172,332,54)

class NullOneSliderUI : public NullUI
{
public:
    struct Info {
        const char* title;    // header, e.g. "TILT"
        const char* label;    // slider card label, e.g. "AMOUNT"
        const char* left;     // end labels, e.g. "DARK" / "BRIGHT"
        const char* right;
        float min, max, def;
        bool bipolar;         // fill from the centre
        bool animated;        // repaint continuously (meters, scopes)
    };

    explicit NullOneSliderUI(const Info& info)
        : fInfo(info), fValue(info.def) {}

protected:
    // display area (design units): card interior is 24..336 x 62..156
    virtual void drawDisplay() = 0;
    // value text at the right of the slider card; default "+N" for bipolar, "N" otherwise
    virtual void formatValue(char* buf, size_t n, float v)
    {
        const int i = int(std::lround(v));
        std::snprintf(buf, n, fInfo.bipolar && i > 0 ? "+%d" : "%d", i);
    }
    // optional detail line in the middle of the slider card
    virtual void formatCaption(char* buf, size_t, float) { buf[0] = '\0'; }

    float value() const { return fValue; }

    void parameterChanged(uint32_t index, float v) override
    {
        if (index != 0)
            return;
        fValue = v;
        repaint();
    }

    void sampleRateChanged(double) override { repaint(); }

    void uiIdle() override
    {
        if (fInfo.animated)
            repaint();
    }

    void onNanoDisplay() override
    {
        const float s = uiScale();
        scale(s, s);

        beginPath();
        rect(0, 0, kWidth, kHeight);
        fillColor(col(theme::kBackground));
        fill();

        fontFace("noto");

        drawHeader(fInfo.title, "ONE SLIDER");
        card(14.0f, 54.0f, 332.0f, 110.0f);
        drawDisplay();
        drawSliderCard();
        drawPresetMenu();
        layoutFlush();
    }

    float presetGet(uint32_t index) const override { return index == 0 ? fValue : 0.0f; }
    void presetSet(uint32_t index, float v) override
    {
        if (index == 0)
            setFromUI(v);
    }

    void drawSliderCard()
    {
        fLayoutLabel = fInfo.label;
        card(14.0f, 172.0f, 332.0f, 54.0f);
        label(28.0f, 187.0f, ALIGN_LEFT, 8.5f, 2.0f, theme::kMuted, fInfo.label, true);
        char buf[64];
        formatCaption(buf, sizeof(buf), fValue);
        label(180.0f, 187.0f, ALIGN_CENTER, 8.0f, 0.3f, theme::kMuted, buf);
        formatValue(buf, sizeof(buf), fValue);
        label(332.0f, 187.0f, ALIGN_RIGHT, 14.0f, 0.0f, theme::kText, buf, true);
        label(28.0f, kSliderY, ALIGN_LEFT, 7.5f, 1.0f, theme::kMuted, fInfo.left, true);
        label(332.0f, kSliderY, ALIGN_RIGHT, 7.5f, 1.0f, theme::kMuted, fInfo.right, true);
        drawSlider(kSliderX, kSliderY, kSliderW, (fValue - fInfo.min) / (fInfo.max - fInfo.min), fInfo.bipolar,
                   fDragging || fHover);
        if (fFocus == presetItems() + 1)
            drawRing(16.0f, 174.0f, 328.0f, 50.0f);
    }

    // the keys (as ng_one_slider_control): the preset selector, then the slider
    bool onKeyboard(const KeyboardEvent& ev) override
    {
        if (!ev.press)
            return false;
        if (focusKey(ev, presetItems() + 1))
            return true;
        if (fFocus == 0)
            return false;
        if (fFocus <= presetItems())
            return presetKey(ev.key);
        bool took;
        const float v = keyValue(ev.key, (ev.mod & kModifierShift) != 0, fValue, fInfo.min, fInfo.max, fInfo.def,
                                 1.0f, keyStep(fInfo.min, fInfo.max, 1.0f), took);
        if (took)
            setGesture(std::round(v));
        return took;
    }

    // ---- interaction: drag sideways (Ctrl/Shift fine), double-click resets, wheel steps -----

    static constexpr float kSliderX = 74.0f, kSliderY = 210.0f, kSliderW = 212.0f;

    bool inSlider(float x, float y) const
    {
        return x > kSliderX - 10.0f && x < kSliderX + kSliderW + 10.0f && std::fabs(y - kSliderY) < 16.0f;
    }

    void setFromUI(float v)
    {
        v = clampf(v, fInfo.min, fInfo.max);
        if (v == fValue)
            return;
        histTouch();
        fValue = v;
        setParameterValue(0, v);
        repaint();
    }

    void setGesture(float v)
    {
        editParameter(0, true);
        setFromUI(v);
        editParameter(0, false);
        histEnd();
    }

    bool onMouse(const MouseEvent& ev) override
    {
        focusClick(ev);
        if (presetMouse(ev))
            return true;
        if (ev.button != 1)
            return false;
        const float s = uiScale();
        const float x = float(ev.pos.getX()) / s, y = float(ev.pos.getY()) / s;

        if (ev.press)
        {
            if (!inSlider(x, y))
                return false;
            if (fLastClickTime != 0 && ev.time - fLastClickTime < 350 &&
                std::fabs(x - fLastClickX) < 4.0f && std::fabs(y - fLastClickY) < 4.0f)
            {
                fLastClickTime = 0;
                setGesture(fInfo.def);
                return true;
            }
            fLastClickTime = ev.time;
            fLastClickX = x;
            fLastClickY = y;
            fDragging = true;
            fDragLastX = x;
            fDragValue = fValue;
            editParameter(0, true);
            return true;
        }
        if (fDragging)
        {
            fDragging = false;
            editParameter(0, false);
            histEnd();
            repaint();
            return true;
        }
        return false;
    }

    bool onMotion(const MotionEvent& ev) override
    {
        if (presetMotion(ev))
            return true;
        const float s = uiScale();
        const float x = float(ev.pos.getX()) / s, y = float(ev.pos.getY()) / s;
        const bool hover = inSlider(x, y);
        if (hover != fHover)
        {
            fHover = hover;
            repaint();
        }
        if (!fDragging)
            return false;

        const float dx = x - fDragLastX;
        fDragLastX = x;
        const bool fine = (ev.mod & (kModifierControl | kModifierShift)) != 0;
        // the full range over the slider width normally, 10x finer with Ctrl/Shift
        fDragValue = clampf(fDragValue + dx * (fInfo.max - fInfo.min) / kSliderW * (fine ? 0.1f : 1.0f),
                            fInfo.min, fInfo.max);
        setFromUI(fine ? std::round(fDragValue * 10.0f) / 10.0f : std::round(fDragValue));
        return true;
    }

    bool onScroll(const ScrollEvent& ev) override
    {
        if (presetOpen())
            return true;
        const float s = uiScale();
        if (!inSlider(float(ev.pos.getX()) / s, float(ev.pos.getY()) / s))
            return false;
        const float d = float(ev.delta.getY()) + float(ev.delta.getX());
        if (d == 0.0f)
            return false;
        setGesture(std::round(fValue) + (d > 0.0f ? 1.0f : -1.0f));
        return true;
    }

private:
    const Info fInfo;
    float fValue;
    bool fDragging = false, fHover = false;
    float fDragLastX = 0.0f, fDragValue = 0.0f;
    uint fLastClickTime = 0;
    float fLastClickX = 0.0f, fLastClickY = 0.0f;
};

// ------------------------------------------------------------------------------------------------
// Knob layout (Essentials, Advanced), the twin of ng_knobs_begin / ng_tabs / ng_row /
// ng_knob_ctl / ng_select_ctl: header, display card (14, 54, W-28, D), controls card below
// with an optional tab bar and rows of up to 6 centred cells of width (W-44)/6, 86 high:
// label at +10, knob (radius 14) at +44, value text at +77.

class NullKnobsUI : public NullUI
{
public:
    enum Kind { kKnob, kSelect };

    struct Control {
        uint32_t param;    // parameter index (= the JSFX slider's position)
        Kind kind;
        const char* label; // e.g. "TIME"
        int row;           // row in the controls card, from 0
        int page;          // tab the control is on, or -1 for every tab
        bool bipolar;      // knob arc from the centre
        bool log = false;  // knob on a log scale, for sliders REAPER shows as ":log" (min > 0)
    };

    // knob position 0..1 for a value, and back
    static float knobNorm(const Control& c, const SliderInfo& in, float v)
    {
        if (c.log)
            return std::log(std::max(v, in.min) / in.min) / std::log(in.max / in.min);
        return (v - in.min) / (in.max - in.min);
    }
    static float knobValue(const Control& c, const SliderInfo& in, float t)
    {
        if (c.log)
            return in.min * std::exp(t * std::log(in.max / in.min));
        return in.min + t * (in.max - in.min);
    }

    struct Layout {
        const char* title;    // e.g. "DELAY"
        const char* category; // e.g. "ESSENTIALS"
        uint width;           // design width, usually 480
        uint display;         // display card height D, usually 120
        const char* tabs;     // "A|B|C", or nullptr for no tab bar
        int rows;             // rows in the controls card (the most any tab shows)
        const SliderInfo* sliders;
        uint32_t numSliders;
        const Control* controls;
        uint32_t numControls;
        bool animated;        // repaint continuously (meters, scopes)
    };

    static uint heightFor(const Layout& l)
    {
        return 54 + l.display + 8 + 8 + (l.tabs ? 28 : 0) + uint(l.rows) * 86 + 4 + 14;
    }

    explicit NullKnobsUI(const Layout& l)
        : NullUI(l.width, heightFor(l)), fL(l)
    {
        for (uint32_t i = 0; i < l.numSliders && i < kMax; ++i)
            fValues[i] = l.sliders[i].def;
        fNumTabs = 0;
        if (l.tabs)
        {
            fNumTabs = 1;
            for (const char* c = l.tabs; *c; ++c)
                fNumTabs += *c == '|';
        }
    }

protected:
    static constexpr uint32_t kMax = 64;

    // the display area (design units) is fVX, fVY, fVW, fVH
    virtual void drawDisplay() = 0;

    // value text under a knob; default: the value with the slider's unit
    virtual void formatValue(uint32_t param, float v, char* buf, size_t n)
    {
        const SliderInfo& in = fL.sliders[param];
        const char* sep = (in.unit[0] && std::strcmp(in.unit, "%") != 0) ? " " : "";
        if (in.step >= 1.0f)
            std::snprintf(buf, n, "%d%s%s", int(std::lround(v)), sep, in.unit);
        else
            std::snprintf(buf, n, "%.2f%s%s", v, sep, in.unit);
    }

    float value(uint32_t param) const { return param < kMax ? fValues[param] : 0.0f; }
    int page() const { return fPage; }
    void setPage(int p)
    {
        fPage = std::max(0, std::min(fNumTabs - 1, p));
        repaint();
    }

    float fVX = 0, fVY = 0, fVW = 0, fVH = 0;

    void parameterChanged(uint32_t index, float v) override
    {
        if (index >= kMax)
            return;
        fValues[index] = v;
        repaint();
    }

    void sampleRateChanged(double) override { repaint(); }

    void uiIdle() override
    {
        if (fL.animated)
            repaint();
    }

    // ---- geometry -----------------------------------------------------------------------------

    float cardY() const { return 54.0f + float(fL.display) + 8.0f; }
    float cellW() const { return (float(kWidth) - 44.0f) / 6.0f; }
    // the width of control i's cell: a row of more than 6 controls shares the row's width (4.0,
    // as ng_row in null_gfx.jsfx-inc)
    float cellW(uint32_t i) const { return (float(kWidth) - 44.0f) / float(std::max(6, rowCount(i))); }

    // the number of visible controls in control i's row
    int rowCount(uint32_t i) const
    {
        const Control& c = fL.controls[i];
        int n = 0;
        for (uint32_t j = 0; j < fL.numControls; ++j)
            if (visible(fL.controls[j]) && fL.controls[j].row == c.row)
                ++n;
        return n;
    }

    bool visible(const Control& c) const { return c.page < 0 || c.page == fPage; }

    // centre x and row top of control i
    void cell(uint32_t i, float& cx, float& ry) const
    {
        const Control& c = fL.controls[i];
        int n = 0, k = 0;
        for (uint32_t j = 0; j < fL.numControls; ++j)
        {
            const Control& o = fL.controls[j];
            if (!visible(o) || o.row != c.row)
                continue;
            if (j < i)
                ++k;
            ++n;
        }
        const float cw = (float(kWidth) - 44.0f) / float(std::max(6, n));
        cx = 22.0f + float(6 - std::min(6, n)) * cw * 0.5f + (float(k) + 0.5f) * cw;
        ry = cardY() + 8.0f + (fL.tabs ? 28.0f : 0.0f) + float(c.row) * 86.0f;
    }

    bool hit(uint32_t i, float x, float y) const
    {
        float cx, ry;
        cell(i, cx, ry);
        const Control& c = fL.controls[i];
        if (c.kind == kKnob)
            return std::hypot(x - cx, y - (ry + 44.0f)) < 14.0f + 10.0f + 6.0f;
        const float pw = cellW(i) - 10.0f;
        return x >= cx - pw * 0.5f && x < cx + pw * 0.5f && std::fabs(y - (ry + 44.0f)) < 14.0f;
    }

    float tabW() const { return (float(kWidth) - 44.0f - float(fNumTabs - 1) * 4.0f) / float(fNumTabs); }

    int tabAt(float x, float y) const
    {
        if (!fL.tabs)
            return -1;
        const float ty = cardY() + 8.0f, tw = tabW();
        if (y < ty || y >= ty + 20.0f)
            return -1;
        for (int i = 0; i < fNumTabs; ++i)
        {
            const float tx = 22.0f + float(i) * (tw + 4.0f);
            if (x >= tx && x < tx + tw)
                return i;
        }
        return -1;
    }

    // ---- drawing ------------------------------------------------------------------------------

    void onNanoDisplay() override
    {
        const float s = uiScale();
        scale(s, s);

        beginPath();
        rect(0, 0, kWidth, kHeight);
        fillColor(col(theme::kBackground));
        fill();

        fontFace("noto");

        drawHeader(fL.title, fL.category);
        card(14.0f, 54.0f, float(kWidth) - 28.0f, float(fL.display));
        fVX = 24.0f; fVY = 62.0f; fVW = float(kWidth) - 48.0f; fVH = float(fL.display) - 16.0f;
        drawDisplay();

        const float cy = cardY();
        card(14.0f, cy, float(kWidth) - 28.0f, float(kHeight) - 14.0f - cy);
        if (fL.tabs)
            drawTabs(cy + 8.0f);
        char buf[64];
        for (uint32_t i = 0; i < fL.numControls; ++i)
        {
            const Control& c = fL.controls[i];
            if (!visible(c))
                continue;
            float cx, ry;
            cell(i, cx, ry);
            const SliderInfo& in = fL.sliders[c.param];
            const float v = fValues[c.param];
            const bool lit = int(i) == fHover || int(i) == fDrag;
            if (int(i) == focusedControl())
                drawRing(cx - cellW(i) * 0.5f + 3.0f, ry + 1.0f, cellW(i) - 6.0f, 84.0f);
            fLayoutLabel = c.label;
            label(cx, ry + 10.0f, ALIGN_CENTER, 7.5f, 1.5f, theme::kMuted, c.label, true);
            if (c.kind == kKnob)
            {
                drawKnob(cx, ry + 44.0f, 14.0f, knobNorm(c, in, v), c.bipolar, lit);
                formatValue(c.param, v, buf, sizeof(buf));
                label(cx, ry + 77.0f, ALIGN_CENTER, 8.5f, 0.0f, theme::kText, buf);
            }
            else
            {
                const float pw = cellW(i) - 10.0f;
                layoutNote("select", cx - pw * 0.5f, ry + 33.5f, pw, 21.0f);
                beginPath();
                roundedRect(cx - pw * 0.5f + 0.5f, ry + 33.5f, pw - 1.0f, 21.0f, 4.0f);
                fillColor(col(theme::kBackground));
                fill();
                strokeColor(col(lit ? theme::kTrackHover : theme::kBorder));
                strokeWidth(1.0f);
                stroke();
                const int n = int(in.max - in.min + 0.5f) + 1;
                const int k = std::max(0, std::min(n - 1, int(std::lround(v - in.min))));
                const char* opt = in.options ? in.options[k] : "";
                // a long option shrinks to fit between the arrows (as ng_select_ctl)
                float fs = 8.0f;
                fontFace("noto-bold");
                fontSize(fs * kNotoLineToEm);
                textLetterSpacing(0.5f);
                Rectangle<float> tb;
                const float tw = textBounds(0.0f, 0.0f, opt, nullptr, tb);
                textLetterSpacing(0.0f);
                fontFace("noto");
                if (tw > pw - 24.0f)
                    fs *= (pw - 24.0f) / tw;
                label(cx, ry + 44.0f, ALIGN_CENTER, fs, 0.5f, theme::kText, opt, true);
                drawArrow(cx - pw * 0.5f + 7.0f, ry + 44.0f, -1.0f);
                drawArrow(cx + pw * 0.5f - 7.0f, ry + 44.0f, 1.0f);
            }
        }
        fLayoutLabel = "";
        drawHint();
        drawPresetMenu();
        layoutFlush();
    }

    // the hint line in the bottom margin: the help text of the control under the mouse (or being
    // dragged), as ng_hint in null_gfx.jsfx-inc
    void drawHint()
    {
#if NULL_UI_HINTS
        const int i = fDrag >= 0 ? fDrag : fHintCtl >= 0 ? fHintCtl : focusedControl();
        if (i < 0 || presetOpen() || !visible(fL.controls[i]))
            return;
        const uint32_t param = fL.controls[i].param;
        if (param >= sizeof(nullpresets::kHints) / sizeof(nullpresets::kHints[0]) || !*nullpresets::kHints[param])
            return;
        label(float(kWidth) * 0.5f, float(kHeight) - 7.0f, ALIGN_CENTER, 7.0f, 0.0f, theme::kMuted,
              nullpresets::kHints[param]);
#endif
    }

    // the control whose whole cell (its column, 86 units tall) holds (x, y), for the hint line
    int cellAt(float x, float y) const
    {
        for (uint32_t i = 0; i < fL.numControls; ++i)
        {
            if (!visible(fL.controls[i]))
                continue;
            float cx, ry;
            cell(i, cx, ry);
            const float hw = cellW(i) * 0.5f;
            if (x >= cx - hw && x < cx + hw && y >= ry && y < ry + 86.0f)
                return int(i);
        }
        return -1;
    }

    float presetGet(uint32_t param) const override { return value(param); }
    void presetSet(uint32_t param, float v) override
    {
        if (param < fL.numSliders && param < kMax)
            setFromUI(param, v);
    }

    void drawTabs(float ty)
    {
        const float tw = tabW();
        const char* p = fL.tabs;
        const bool foc = fFocus == presetItems() + 1;
        for (int i = 0; i < fNumTabs; ++i)
        {
            const char* q = std::strchr(p, '|');
            const size_t len = q ? size_t(q - p) : std::strlen(p);
            char name[32];
            std::snprintf(name, sizeof(name), "%.*s", int(len), p);
            const float tx = 22.0f + float(i) * (tw + 4.0f);
            layoutNote("tab", tx, ty, tw, 20.0f, i == fPage ? 1.0f : 0.0f, name);
            beginPath();
            roundedRect(tx + 0.5f, ty + 0.5f, tw - 1.0f, 19.0f, 4.0f);
            fillColor(col(i == fPage ? 0x2d2b28 : theme::kBackground));
            fill();
            strokeColor(col(i == fPage || i == fHoverTab ? theme::kTrackHover : theme::kBorder));
            strokeWidth(1.0f);
            stroke();
            label(tx + tw * 0.5f, ty + 10.0f, ALIGN_CENTER, 7.5f, 1.5f, i == fPage ? theme::kText : theme::kMuted, name, true);
            if (foc && i == fPage)
                drawRing(tx - 2.0f, ty - 2.0f, tw + 4.0f, 24.0f);
            p = q ? q + 1 : p + len;
        }
    }

    // ---- interaction --------------------------------------------------------------------------

    // Tab order (as the GFX JSFX draws them): the preset selector, the tab bar, then the
    // visible controls in their order; the index of the focused control, or -1
    int tabItems() const { return fL.tabs ? 1 : 0; }
    int numVisible() const
    {
        int n = 0;
        for (uint32_t i = 0; i < fL.numControls; ++i)
            n += visible(fL.controls[i]) ? 1 : 0;
        return n;
    }
    int focusedControl() const
    {
        int k = fFocus - presetItems() - tabItems();
        if (k < 1)
            return -1;
        for (uint32_t i = 0; i < fL.numControls; ++i)
            if (visible(fL.controls[i]) && --k == 0)
                return int(i);
        return -1;
    }

    bool onKeyboard(const KeyboardEvent& ev) override
    {
        if (!ev.press)
            return false;
        if (focusKey(ev, presetItems() + tabItems() + numVisible()))
            return true;
        if (fFocus == 0)
            return false;
        if (fFocus <= presetItems())
            return presetKey(ev.key);
        bool took;
        if (fFocus <= presetItems() + tabItems())
        {
            const int t = keyOption(ev.key, fPage, fNumTabs, took);
            if (took)
                setPage(t);
            return took;
        }
        const int i = focusedControl();
        if (i < 0)
            return false;
        const Control& c = fL.controls[i];
        const SliderInfo& in = fL.sliders[c.param];
        const float v = fValues[c.param];
        const bool shift = (ev.mod & kModifierShift) != 0;
        if (c.kind == kSelect)
        {
            const int n = int(in.max - in.min + 0.5f) + 1;
            const int k = keyOption(ev.key, std::max(0, std::min(n - 1, int(std::lround(v - in.min)))), n, took);
            if (took)
                setGesture(c.param, in.min + float(k));
            return took;
        }
        if (c.log)
        {
            // on the log scale (ng_knob_ctl_log): 1% a step, Shift 0.1%
            const float t = keyValue(ev.key, shift, knobNorm(c, in, v), 0.0f, 1.0f, knobNorm(c, in, in.def),
                                     0.001f, 0.01f, took);
            if (took)
                setGesture(c.param, snap(in, knobValue(c, in, t)));
            return took;
        }
        const float nv = keyValue(ev.key, shift, v, in.min, in.max, in.def, in.step > 0.0f ? in.step : (in.max - in.min) / 1000.0f,
                                  keyStep(in.min, in.max, in.step), took);
        if (took)
            setGesture(c.param, snap(in, nv));
        return took;
    }

    int controlAt(float x, float y) const
    {
        for (uint32_t i = 0; i < fL.numControls; ++i)
            if (visible(fL.controls[i]) && hit(i, x, y))
                return int(i);
        return -1;
    }

    float snap(const SliderInfo& in, float v) const
    {
        v = clampf(v, in.min, in.max);
        if (in.step > 0.0f)
            v = clampf(in.min + std::round((v - in.min) / in.step) * in.step, in.min, in.max);
        return v;
    }

    void setFromUI(uint32_t param, float v)
    {
        if (v == fValues[param])
            return;
        histTouch();
        fValues[param] = v;
        setParameterValue(param, v);
        repaint();
    }

    void setGesture(uint32_t param, float v)
    {
        editParameter(param, true);
        setFromUI(param, v);
        editParameter(param, false);
        histEnd();
    }

    void step(int i, int dir, bool wrap)
    {
        const Control& c = fL.controls[i];
        const SliderInfo& in = fL.sliders[c.param];
        if (c.kind == kKnob && c.log)
        {
            // 1% of the log range per step
            const float t = clampf(knobNorm(c, in, fValues[c.param]) + float(dir) * 0.01f, 0.0f, 1.0f);
            setGesture(c.param, snap(in, knobValue(c, in, t)));
            return;
        }
        const float st = in.step > 0.0f ? in.step : (in.max - in.min) / 100.0f;
        float v = fValues[c.param] + float(dir) * st;
        if (wrap && v > in.max + st * 0.5f)
            v = in.min;
        else if (wrap && v < in.min - st * 0.5f)
            v = in.max;
        setGesture(c.param, snap(in, v));
    }

    bool onMouse(const MouseEvent& ev) override
    {
        focusClick(ev);
        if (presetMouse(ev))
            return true;
        if (ev.button != 1)
            return false;
        const float s = uiScale();
        const float x = float(ev.pos.getX()) / s, y = float(ev.pos.getY()) / s;

        if (ev.press)
        {
            const int t = tabAt(x, y);
            if (t >= 0)
            {
                fPage = t;
                repaint();
                return true;
            }
            const int i = controlAt(x, y);
            if (i < 0)
                return false;
            const Control& c = fL.controls[i];
            if (c.kind == kSelect)
            {
                float cx, ry;
                cell(uint32_t(i), cx, ry);
                step(i, x < cx ? -1 : 1, true);
                return true;
            }
            if (fLastClickTime != 0 && ev.time - fLastClickTime < 350 && fLastClick == i)
            {
                fLastClickTime = 0;
                setGesture(c.param, fL.sliders[c.param].def);
                return true;
            }
            fLastClickTime = ev.time;
            fLastClick = i;
            fDrag = i;
            fDragX = x;
            fDragY = y;
            fDragValue = knobNorm(c, fL.sliders[c.param], fValues[c.param]);
            editParameter(c.param, true);
            return true;
        }
        if (fDrag >= 0)
        {
            editParameter(fL.controls[fDrag].param, false);
            histEnd();
            fDrag = -1;
            repaint();
            return true;
        }
        return false;
    }

    bool onMotion(const MotionEvent& ev) override
    {
        if (presetMotion(ev))
            return true;
        const float s = uiScale();
        const float x = float(ev.pos.getX()) / s, y = float(ev.pos.getY()) / s;
        const int h = controlAt(x, y), ht = tabAt(x, y), hc = cellAt(x, y);
        if (h != fHover || ht != fHoverTab || hc != fHintCtl)
        {
            fHover = h;
            fHoverTab = ht;
            fHintCtl = hc;
            repaint();
        }
        if (fDrag < 0)
            return false;
        const Control& c = fL.controls[fDrag];
        const SliderInfo& in = fL.sliders[c.param];
        const bool fine = (ev.mod & (kModifierControl | kModifierShift)) != 0;
        // up or right raises the value: the full range over 200 design units, 10x finer with Ctrl/Shift
        const float mv = (x - fDragX) + (fDragY - y);
        fDragX = x;
        fDragY = y;
        fDragValue = clampf(fDragValue + mv / 200.0f * (fine ? 0.1f : 1.0f), 0.0f, 1.0f);
        setFromUI(c.param, snap(in, knobValue(c, in, fDragValue)));
        return true;
    }

    bool onScroll(const ScrollEvent& ev) override
    {
        if (presetOpen())
            return true;
        const float s = uiScale();
        const int i = controlAt(float(ev.pos.getX()) / s, float(ev.pos.getY()) / s);
        if (i < 0)
            return false;
        const float d = float(ev.delta.getY()) + float(ev.delta.getX());
        if (d == 0.0f)
            return false;
        step(i, d > 0.0f ? 1 : -1, false);
        return true;
    }

private:
    const Layout fL;
    float fValues[kMax] = {};
    int fNumTabs = 0, fPage = 0;
    int fHover = -1, fHoverTab = -1, fDrag = -1, fLastClick = -1, fHintCtl = -1;
    float fDragX = 0.0f, fDragY = 0.0f, fDragValue = 0.0f;
    uint fLastClickTime = 0;
};

END_NAMESPACE_DISTRHO
