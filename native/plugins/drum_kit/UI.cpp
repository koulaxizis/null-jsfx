/*
 * NULL JSFX - Drum Kit (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * As drum_kit_gfx.jsfx: the kit's status and its 16 pads (keys 36..51, two rows from the
 * bottom left), lit while a hit of their key sounds; a click plays a pad and selects it for the
 * three pad cells (LEVEL, PAN, TUNE) of the second row, which then control that pad's sliders.
 * KIT FILE (4.8) turns Use Kit File on; the status line then names the kit file, and a click on
 * it chooses another (DPF's file browser, or the next .txt in null_jsfx_kits/kitfiles where there is
 * none).
 */

#include "NullUI.hpp"
#include "DrumKitShared.hpp"
#include "DrumKitSliders.hpp"

#include "../sampler/SamplerFiles.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

START_NAMESPACE_DISTRHO

static const SliderInfo* uiSliders()
{
    static SliderInfo s[nulldk::kNumParams];
    for (uint32_t i = 0; i < nulldk::kNumParams; ++i)
        s[i] = nulldk::kSliders[i];
    s[0].options = nulldk::kKitShort;
    s[7].options = nulldk::kOutputsShort;
    s[nulldk::kUseKitFile].options = nulldk::kOffOnShort;
    return s;
}

static const char* const kPitch[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

// the pad cells are the last three controls
static constexpr uint32_t kPadCell = 8;

class UIDrumKit : public NullKnobsUI
{
public:
    UIDrumKit()
        : NullKnobsUI(layout(fControls)) {}

protected:
    // the controls, writable: the pad cells follow the selected pad
    Control fControls[12] = {
        { 0, kSelect, "KIT", 0, 0, false },
        { 1, kKnob, "VOLUME", 0, 0, false },
        { 2, kKnob, "VELOCITY", 0, 0, false },
        { 3, kKnob, "TUNE", 0, 0, true },
        { 4, kKnob, "DECAY", 0, 0, false },
        { 5, kKnob, "HUMANIZE", 0, 0, false },
        { 7, kSelect, "OUTPUTS", 1, 0, false },
        { 6, kKnob, "SEED", 1, 0, false },
        { 8, kKnob, "KICK LEVEL", 1, 0, false },
        { 9, kKnob, "KICK PAN", 1, 0, true },
        { 10, kKnob, "KICK TUNE", 1, 0, true },
        { nulldk::kUseKitFile, kSelect, "KIT FILE", 1, 0, false },
    };

    static Layout layout(const Control* c)
    {
        return { "DRUM KIT", "INSTRUMENTS", 640, 160, nullptr, 2, uiSliders(), nulldk::kNumParams, c, 12, true };
    }

    DrumKitPluginBase* view() const
    {
        return static_cast<DrumKitPluginBase*>(getPluginInstancePointer());
    }

    void selectPad(int pad)
    {
        fSel = pad;
        const char* name = nulldk::kPadNames[pad];
        std::snprintf(fLabels[0], sizeof(fLabels[0]), "%s LEVEL", name);
        std::snprintf(fLabels[1], sizeof(fLabels[1]), "%s PAN", name);
        std::snprintf(fLabels[2], sizeof(fLabels[2]), "%s TUNE", name);
        for (int i = 0; i < 3; ++i)
        {
            fControls[kPadCell + i].param = uint32_t(8 + pad * 3 + i);
            fControls[kPadCell + i].label = fLabels[i];
        }
        repaint();
    }

    static constexpr float kX0 = 28.0f, kY0 = 82.0f, kPH = 54.0f;
    static constexpr float kPW = (584.0f - 7.0f * 6.0f) / 8.0f;

    void padRect(int r, float& x, float& y) const
    {
        x = kX0 + float(r % 8) * (kPW + 6.0f);
        y = kY0 + (r < 8 ? kPH + 6.0f : 0.0f);
    }

    bool kitFileOn() const { return value(nulldk::kUseKitFile) >= 0.5f; }
    static bool inKitLine(float x, float y) { return x >= 28.0f && x < 612.0f && y >= 62.0f && y < 78.0f; }

    // the kit files (.txt) in the null_jsfx_kits/kitfiles folders, sorted by name
    static std::vector<std::string> listKitFiles()
    {
#ifdef _WIN32
        const char* folder = "null_jsfx_kits\\kitfiles";
        const char* sep = "\\";
#else
        const char* folder = "null_jsfx_kits/kitfiles";
        const char* sep = "/";
#endif
        std::vector<std::pair<std::string, std::string>> found;
        for (const std::string& dir : nullsmp::sampleFolders(folder))
        {
#ifdef _WIN32
            WIN32_FIND_DATAA fd;
            HANDLE hd = FindFirstFileA((dir + "\\*.txt").c_str(), &fd);
            if (hd == INVALID_HANDLE_VALUE)
                continue;
            do
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd.cFileName[0] != '.')
                    found.emplace_back(fd.cFileName, dir + sep + fd.cFileName);
            while (FindNextFileA(hd, &fd));
            FindClose(hd);
#else
            DIR* d = opendir(dir.c_str());
            if (!d)
                continue;
            while (dirent* e = readdir(d))
            {
                const std::string n = e->d_name;
                if (n.size() > 4 && n[0] != '.' && n.compare(n.size() - 4, 4, ".txt") == 0)
                    found.emplace_back(n, dir + sep + n);
            }
            closedir(d);
#endif
        }
        std::sort(found.begin(), found.end());
        std::vector<std::string> paths;
        for (auto& f : found)
            paths.push_back(f.second);
        return paths;
    }

    // the next kit file of the user folders after the one chosen (the first after the last)
    void stepKitFile()
    {
        const std::vector<std::string> list = listKitFiles();
        if (list.empty())
            return;
        size_t next = 0;
        for (size_t i = 0; i < list.size(); ++i)
            if (list[i] == fKitPath)
                next = (i + 1) % list.size();
        setState("kitfile", list[next].c_str());
        stateChanged("kitfile", list[next].c_str());
    }

    // the kit file's name, upper case, without folder and extension
    void stateChanged(const char* key, const char* value) override
    {
        if (std::strcmp(key, "kitfile") != 0)
            return;
        fKitPath = value ? value : "";
        std::string name = fKitPath;
        const size_t slash = name.find_last_of("/\\");
        if (slash != std::string::npos)
            name = name.substr(slash + 1);
        const size_t dot = name.find_last_of('.');
        if (dot != std::string::npos && dot > 0)
            name = name.substr(0, dot);
        for (char& c : name)
            c = char(std::toupper(static_cast<unsigned char>(c)));
        fKitName = name.size() > 32 ? name.substr(0, 30) + ".." : name;
        repaint();
    }

    void drawDisplay() override
    {
        if (fSel < 0)
            selectPad(0);
        DrumKitPluginBase* p = view();
        char buf[160];
        const int k = kitFileOn() ? nulldk::kKitFileSrc : std::max(0, std::min(nulldk::kKits - 1, int(std::lround(value(0)))));
        const bool ok = p && p->kitOk.load(std::memory_order_relaxed) && p->kit.load(std::memory_order_relaxed) == k;
        if (k == nulldk::kKitFileSrc)
        {
            const int miss = p ? p->missing.load(std::memory_order_relaxed) : 0;
            if (fKitPath.empty())
                std::snprintf(buf, sizeof(buf), "NO KIT FILE: CLICK HERE TO CHOOSE ONE (.TXT, ONE HIT PER LINE)");
            else if (ok && miss > 0)
                std::snprintf(buf, sizeof(buf), "KIT FILE %s: %d HITS, %.1f S, %d NOT READ", fKitName.c_str(),
                              p->zones.load(std::memory_order_relaxed), double(p->seconds.load()), miss);
            else if (ok)
                std::snprintf(buf, sizeof(buf), "KIT FILE %s: %d HITS, %.1f S", fKitName.c_str(),
                              p->zones.load(std::memory_order_relaxed), double(p->seconds.load()));
            else if (p && p->loading.load(std::memory_order_relaxed))
                std::snprintf(buf, sizeof(buf), "KIT FILE %s: LOADING", fKitName.c_str());
            else
                std::snprintf(buf, sizeof(buf), "KIT FILE %s: NO HIT READ (LINES: KEY, WAV OR FLAC FILE)", fKitName.c_str());
        }
        else if (ok)
            std::snprintf(buf, sizeof(buf), "%s: %d SAMPLES, %.1f KHZ, %.1f S", nulldk::kKitShort[k],
                          p->zones.load(std::memory_order_relaxed), double(p->kitRate.load()) / 1000.0, double(p->seconds.load()));
        else if (p && p->loading.load(std::memory_order_relaxed))
            std::snprintf(buf, sizeof(buf), "%s: LOADING", nulldk::kKitShort[k]);
        else
            std::snprintf(buf, sizeof(buf), "KIT NOT INSTALLED: GET NULL JSFX SOUNDS FROM NULLJSFX.TECH");
        label(28.0f, 71.0f, ALIGN_LEFT, 7.0f, 1.0f, theme::kMuted, buf, true);
        label(612.0f, 71.0f, ALIGN_RIGHT, 7.0f, 1.0f, theme::kMuted,
              value(7) >= 0.5f ? "GROUPS: KICK 1/2, SNARES 3/4, HATS 5/6, REST 7/8" : "MAIN OUTPUT 1/2", true);

        nulljsfx::Taps* tp = taps();
        int nv = 0;
        for (int r = 0; r < 16; ++r)
        {
            float x, y;
            padRect(r, x, y);
            const float lit = tp ? tp->aux[r].load(std::memory_order_relaxed) : 0.0f;
            box(x, y, kPW, kPH, theme::kBackground, 1.0f);
            if (lit > 0.0f)
            {
                ++nv;
                box(x, y, kPW, kPH, theme::kAccent, 0.15f + 0.55f * std::fmin(1.0f, lit));
            }
            beginPath();
            rect(x + 0.5f, y + 0.5f, kPW - 1.0f, kPH - 1.0f);
            strokeColor(r == fSel ? col(theme::kText, 0.9f) : col(r == fHoverPad ? theme::kTrackHover : theme::kBorder));
            strokeWidth(1.0f);
            stroke();
            label(x + kPW * 0.5f, y + 22.0f, ALIGN_CENTER, 7.0f, 1.0f, ok ? theme::kText : theme::kMuted, nulldk::kPadNames[r], true);
            char nb[8];
            std::snprintf(nb, sizeof(nb), "%s%d", kPitch[(36 + r) % 12], (36 + r) / 12 - 1);
            label(x + kPW * 0.5f, y + 38.0f, ALIGN_CENTER, 6.5f, 0.0f, theme::kMuted, nb);
        }
        std::snprintf(buf, sizeof(buf), "%d / 16 PADS SOUNDING", nv);
        label(28.0f, 206.0f, ALIGN_LEFT, 7.0f, 1.0f, theme::kMuted, buf, true);
        label(612.0f, 206.0f, ALIGN_RIGHT, 7.0f, 1.0f, theme::kMuted, "CLICK A PAD TO HEAR IT AND EDIT IT BELOW", true);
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
        if (param == 1)
            std::snprintf(buf, n, "%+.1f dB", double(v));
        else if (param == 3)
            std::snprintf(buf, n, "%+.1f st", double(v));
        else if (param >= 8 && (param - 8) % 3 == 0)
            std::snprintf(buf, n, "%+.1f dB", double(v));
        else if (param >= 8 && (param - 8) % 3 == 1)
        {
            const int pan = int(std::lround(v));
            if (pan == 0)
                std::snprintf(buf, n, "C");
            else
                std::snprintf(buf, n, "%d %s", std::abs(pan), pan < 0 ? "L" : "R");
        }
        else if (param >= 8)
            std::snprintf(buf, n, "%+.1f st", double(v));
        else
            NullKnobsUI::formatValue(param, v, buf, n);
    }

    int padAt(float x, float y) const
    {
        for (int r = 0; r < 16; ++r)
        {
            float px, py;
            padRect(r, px, py);
            if (x >= px && x < px + kPW && y >= py && y < py + kPH)
                return r;
        }
        return -1;
    }

    bool onMouse(const MouseEvent& ev) override
    {
        if (presetMouse(ev))
            return true;
        const float s = uiScale();
        const float x = float(ev.pos.getX()) / s, y = float(ev.pos.getY()) / s;
        if (ev.button == 1 && ev.press && kitFileOn() && inKitLine(x, y))
        {
#if DISTRHO_UI_FILE_BROWSER
            requestStateFile("kitfile");
#else
            stepKitFile();
#endif
            return true;
        }
        if (ev.button == 1 && ev.press)
        {
            const int r = padAt(x, y);
            if (r >= 0)
            {
                selectPad(r);
                if (nulljsfx::Taps* tp = taps())
                    tp->request.store(36 + r);
                return true;
            }
        }
        return NullKnobsUI::onMouse(ev);
    }

    bool onMotion(const MotionEvent& ev) override
    {
        const float s = uiScale();
        const int h = padAt(float(ev.pos.getX()) / s, float(ev.pos.getY()) / s);
        if (h != fHoverPad)
        {
            fHoverPad = h;
            repaint();
        }
        return NullKnobsUI::onMotion(ev);
    }

private:
    int fSel = -1, fHoverPad = -1;
    char fLabels[3][32] = {};
    std::string fKitPath, fKitName;
};

UI* createUI()
{
    return new UIDrumKit();
}

END_NAMESPACE_DISTRHO
