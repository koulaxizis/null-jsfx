/*
 * NULL JSFX - Sample Keys (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * As sample_keys_gfx.jsfx: the instrument's status and a keyboard from A0 to C8 with the
 * sampled notes marked under their keys and the keys sounding lit (as loud as their strongest
 * voice); a click plays a key for as long as the mouse button is held. With Source on Set File
 * the status line names the set file and a click on it chooses another (DPF's file browser, or
 * the next map in null_jsfx_keys/studio where there is none).
 */

#include "NullUI.hpp"
#include "SampleKeysShared.hpp"
#include "SampleKeysSliders.hpp"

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
    static SliderInfo s[nullsk::kNumParams];
    for (uint32_t i = 0; i < nullsk::kNumParams; ++i)
        s[i] = nullsk::kSliders[i];
    s[0].options = nullsk::kSetShort;
    s[7].options = nullsk::kPedalShort;
    s[9].options = nullsk::kExprShort;
    s[10].options = nullsk::kWheelShort;
    s[11].options = nullsk::kSourceShort;
    s[12].options = nulltuning::kTuningShort;
    s[14].options = nullsk::kMpeShort;
    return s;
}

static const NullKnobsUI::Control kControls[] = {
    { 0, NullKnobsUI::kSelect, "INSTRUMENT", 0, 0, false },
    { 1, NullKnobsUI::kKnob, "VOLUME", 0, 0, false },
    { 2, NullKnobsUI::kKnob, "VELOCITY", 0, 0, false },
    { 3, NullKnobsUI::kKnob, "TRANSPOSE", 0, 0, true },
    { 4, NullKnobsUI::kKnob, "FINE", 0, 0, true },
    { 11, NullKnobsUI::kSelect, "SOURCE", 0, 0, false },
    { 14, NullKnobsUI::kSelect, "MPE", 0, 0, false },
    { 15, NullKnobsUI::kKnob, "BEND RANGE", 0, 0, false },
    { 5, NullKnobsUI::kKnob, "ATTACK", 1, 0, false },
    { 6, NullKnobsUI::kKnob, "RELEASE", 1, 0, false, true },
    { 7, NullKnobsUI::kSelect, "SUSTAIN PEDAL", 1, 0, false },
    { 8, NullKnobsUI::kKnob, "WIDTH", 1, 0, false },
    { 9, NullKnobsUI::kSelect, "EXPRESSION", 1, 0, false },
    { 10, NullKnobsUI::kSelect, "MOD WHEEL", 1, 0, false },
    { 12, NullKnobsUI::kSelect, "TUNING", 1, 0, false },
    { 13, NullKnobsUI::kSelect, "ROOT", 1, 0, false },
};
static constexpr uint32_t kNumControls = sizeof(kControls) / sizeof(kControls[0]);

class UISampleKeys : public NullKnobsUI
{
public:
    UISampleKeys()
        : NullKnobsUI({ "SAMPLE KEYS", "INSTRUMENTS", 640, 160, nullptr, 2, uiSliders(), nullsk::kNumParams, kControls, kNumControls, true }) {}

protected:
    static constexpr float kX0 = 28.0f, kY0 = 82.0f, kKH = 104.0f;
    static constexpr float kWW = 584.0f / 52.0f, kBW = kWW * 0.62f, kBH = kKH * 0.6f;

    static bool isWhite(int pc) { return pc == 0 || pc == 2 || pc == 4 || pc == 5 || pc == 7 || pc == 9 || pc == 11; }

    SampleKeysPluginBase* view() const
    {
        return static_cast<SampleKeysPluginBase*>(getPluginInstancePointer());
    }

    void box(float x, float y, float w, float h, uint32_t rgb, float alpha = 1.0f)
    {
        beginPath();
        rect(x, y, w, h);
        fillColor(col(rgb, alpha));
        fill();
    }

    // the x of key n's left edge (a black key's is half its width left of the white key after it)
    static float keyX(int n)
    {
        int i = 0;
        for (int k = 21; k < n; ++k)
            i += isWhite(k % 12);
        return isWhite(n % 12) ? kX0 + float(i) * kWW : kX0 + float(i) * kWW - kBW * 0.5f;
    }

    // the key under (x, y), a black key first as it lies on top, or -1
    static int keyAt(float x, float y)
    {
        for (int n = 21; n <= 108; ++n)
            if (!isWhite(n % 12))
            {
                const float kx = keyX(n);
                if (x >= kx && x < kx + kBW && y >= kY0 && y < kY0 + kBH)
                    return n;
            }
        for (int n = 21; n <= 108; ++n)
            if (isWhite(n % 12))
            {
                const float kx = keyX(n);
                if (x >= kx && x < kx + kWW && y >= kY0 && y < kY0 + kKH)
                    return n;
            }
        return -1;
    }

    bool setFileOn() const { return value(11) >= 0.5f; }

    // the maps (.txt) in the null_jsfx_keys/studio folders, sorted by name
    static std::vector<std::string> listSetFiles()
    {
#ifdef _WIN32
        const char* folder = "null_jsfx_keys\\studio";
        const char* sep = "\\";
#else
        const char* folder = "null_jsfx_keys/studio";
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

    // the next map of the studio folders after the one chosen (the first after the last)
    void stepSetFile()
    {
        const std::vector<std::string> list = listSetFiles();
        if (list.empty())
            return;
        size_t next = 0;
        for (size_t i = 0; i < list.size(); ++i)
            if (list[i] == fSetPath)
                next = (i + 1) % list.size();
        setState("setfile", list[next].c_str());
        stateChanged("setfile", list[next].c_str());
    }

    // the set file's name, upper case, without folder and extension
    void stateChanged(const char* key, const char* value) override
    {
        if (std::strcmp(key, "setfile") != 0)
            return;
        fSetPath = value ? value : "";
        std::string name = fSetPath;
        const size_t slash = name.find_last_of("/\\");
        if (slash != std::string::npos)
            name = name.substr(slash + 1);
        const size_t dot = name.find_last_of('.');
        if (dot != std::string::npos && dot > 0)
            name = name.substr(0, dot);
        for (char& c : name)
            c = char(std::toupper(static_cast<unsigned char>(c)));
        fSetName = name.size() > 32 ? name.substr(0, 30) + ".." : name;
        repaint();
    }

    void drawDisplay() override
    {
        SampleKeysPluginBase* p = view();
        char buf[160];
        if (setFileOn())
        {
            drawSetFileLine(p, buf, sizeof(buf));
            drawKeys(p, p && p->setOk.load(std::memory_order_relaxed) && p->set.load(std::memory_order_relaxed) == nullsk::kSetFile, buf, sizeof(buf));
            return;
        }
        const int k = std::max(0, std::min(nullsk::kSets - 1, int(std::lround(value(0)))));
        const bool ok = p && p->setOk.load(std::memory_order_relaxed) && p->set.load(std::memory_order_relaxed) == k;
        if (ok)
            std::snprintf(buf, sizeof(buf), "%s: %d SAMPLES, %.1f KHZ, %.1f S", nullsk::kSetShort[k],
                          p->zones.load(std::memory_order_relaxed), double(p->setRate.load()) / 1000.0, double(p->seconds.load()));
        else if (p && p->loading.load(std::memory_order_relaxed))
            std::snprintf(buf, sizeof(buf), "%s: LOADING", nullsk::kSetShort[k]);
        else
            std::snprintf(buf, sizeof(buf), "INSTRUMENT NOT INSTALLED: GET NULL JSFX SOUNDS FROM NULLJSFX.TECH");
        label(28.0f, 71.0f, ALIGN_LEFT, 7.0f, 1.0f, theme::kMuted, buf, true);
        drawKeys(p, ok, buf, sizeof(buf));
    }

    // Source Set File: the set file's name and what it holds, or how to get one (a click chooses)
    void drawSetFileLine(SampleKeysPluginBase* p, char* buf, size_t n)
    {
        const bool ok = p && p->setOk.load(std::memory_order_relaxed) && p->set.load(std::memory_order_relaxed) == nullsk::kSetFile;
        if (ok)
            std::snprintf(buf, n, "SET FILE %s: %d ZONES, %.1f KHZ, %.1f S", fSetName.c_str(),
                          p->zones.load(std::memory_order_relaxed), double(p->setRate.load()) / 1000.0, double(p->seconds.load()));
        else if (p && p->loading.load(std::memory_order_relaxed))
            std::snprintf(buf, n, "SET FILE %s: LOADING", fSetName.c_str());
        else if (!fSetPath.empty())
            std::snprintf(buf, n, "SET FILE %s: NOT A CONVERTED SET, OR ITS AUDIO IS MISSING", fSetName.c_str());
        else
            std::snprintf(buf, n, "NO SET FILE: CLICK HERE TO CHOOSE A CONVERTED SET (SFZ2NULL, .TXT)");
        label(28.0f, 71.0f, ALIGN_LEFT, 7.0f, 1.0f, fSetHover ? theme::kText : theme::kMuted, buf, true);
    }

    static bool inSetLine(float x, float y) { return x >= 28.0f && x < 612.0f && y >= 62.0f && y < 78.0f; }

    // the transpose note, the keyboard and the voices line
    void drawKeys(SampleKeysPluginBase* p, bool ok, char* buf, size_t bufSize)
    {
        const int tr = int(std::lround(value(3))), fi = int(std::lround(value(4)));
        if (tr != 0 || fi != 0)
        {
            std::snprintf(buf, bufSize, "TRANSPOSE %+d, FINE %+d CT", tr, fi);
            label(612.0f, 71.0f, ALIGN_RIGHT, 7.0f, 1.0f, theme::kMuted, buf, true);
        }

        bool root[128] = {};
        float lv[128] = {};
        if (ok)
            for (int n = 0; n < 128; ++n)
                root[n] = (p->roots[n / 32].load(std::memory_order_relaxed) >> (n % 32)) & 1u;
        if (p)
            for (int n = 0; n < 128; ++n)
                lv[n] = p->level[n].load(std::memory_order_relaxed);

        layoutNote("keyboard", kX0, kY0, 584.0f, kKH, -1.0f, "");
        for (int n = 21; n <= 108; ++n)
        {
            if (!isWhite(n % 12))
                continue;
            const float x = keyX(n);
            box(x + 0.5f, kY0, kWW - 1.0f, kKH, n == fHover ? 0x45433f : 0x2d2b28);
            if (lv[n] > 0.0f)
                box(x + 0.5f, kY0, kWW - 1.0f, kKH, theme::kAccent, 0.25f + 0.75f * std::fmin(1.0f, lv[n]));
            if (root[n])
                box(x + kWW * 0.5f - 1.5f, kY0 + kKH - 16.0f, 3.0f, 3.0f, lv[n] > 0.0f ? theme::kBackground : theme::kMuted);
            if (n % 12 == 0)
            {
                char c[8];
                std::snprintf(c, sizeof(c), "C%d", n / 12 - 1);
                label(x + kWW * 0.5f, kY0 + kKH - 5.0f, ALIGN_CENTER, 6.0f, 1.0f, lv[n] > 0.0f ? theme::kBackground : theme::kMuted, c);
            }
        }
        for (int n = 21; n <= 108; ++n)
        {
            if (isWhite(n % 12))
                continue;
            const float x = keyX(n);
            box(x - 1.0f, kY0, kBW + 2.0f, kBH + 1.0f, theme::kCard);
            box(x, kY0, kBW, kBH, n == fHover ? 0x3a3835 : 0x131211);
            if (lv[n] > 0.0f)
                box(x, kY0, kBW, kBH, theme::kAccent, 0.25f + 0.75f * std::fmin(1.0f, lv[n]));
            if (root[n])
                box(x + kBW * 0.5f - 1.5f, kY0 + kBH - 8.0f, 3.0f, 3.0f, lv[n] > 0.0f ? theme::kBackground : theme::kMuted);
        }

        const int nv = p ? p->voices.load(std::memory_order_relaxed) : 0;
        std::snprintf(buf, bufSize, "%d / 64 VOICES%s", nv, p && p->sustain.load(std::memory_order_relaxed) ? ", SUSTAIN" : "");
        label(28.0f, 206.0f, ALIGN_LEFT, 7.0f, 1.0f, theme::kMuted, buf, true);
        label(612.0f, 206.0f, ALIGN_RIGHT, 7.0f, 1.0f, theme::kMuted, "CLICK A KEY TO HEAR IT; THE MARKS ARE THE SAMPLED NOTES", true);
    }

    void formatValue(uint32_t param, float v, char* buf, size_t n) override
    {
        if (param == 1)
            std::snprintf(buf, n, "%+.1f dB", double(v));
        else if (param == 3)
            std::snprintf(buf, n, "%+d st", int(std::lround(v)));
        else if (param == 4)
            std::snprintf(buf, n, "%+d ct", int(std::lround(v)));
        else if (param == 5)
            std::snprintf(buf, n, "%d ms", int(std::lround(v)));
        else if (param == 6)
        {
            if (v >= 1000.0f)
                std::snprintf(buf, n, "%.2f s", double(v) / 1000.0);
            else
                std::snprintf(buf, n, "%d ms", int(std::lround(v)));
        }
        else
            NullKnobsUI::formatValue(param, v, buf, n);
    }

    bool onMouse(const MouseEvent& ev) override
    {
        if (presetMouse(ev))
            return true;
        const float s = uiScale();
        const float x = float(ev.pos.getX()) / s, y = float(ev.pos.getY()) / s;
        if (ev.button == 1 && ev.press && setFileOn() && inSetLine(x, y))
        {
#if DISTRHO_UI_FILE_BROWSER
            requestStateFile("setfile");
#else
            stepSetFile();
#endif
            return true;
        }
        if (ev.button == 1 && ev.press)
        {
            const int n = keyAt(x, y);
            if (n >= 0)
            {
                fDown = n;
                if (SampleKeysPluginBase* p = view())
                    p->press.store(n + 1);
                return true;
            }
        }
        if (ev.button == 1 && !ev.press && fDown >= 0)
        {
            if (SampleKeysPluginBase* p = view())
                p->release.store(fDown + 1);
            fDown = -1;
            return true;
        }
        return NullKnobsUI::onMouse(ev);
    }

    bool onMotion(const MotionEvent& ev) override
    {
        const float s = uiScale();
        const float x = float(ev.pos.getX()) / s, y = float(ev.pos.getY()) / s;
        const int h = keyAt(x, y);
        const bool sh = setFileOn() && inSetLine(x, y);
        if (h != fHover || sh != fSetHover)
        {
            fHover = h;
            fSetHover = sh;
            repaint();
        }
        return NullKnobsUI::onMotion(ev);
    }

private:
    int fDown = -1, fHover = -1;
    bool fSetHover = false;
    std::string fSetPath, fSetName;
};

UI* createUI()
{
    return new UISampleKeys();
}

END_NAMESPACE_DISTRHO
