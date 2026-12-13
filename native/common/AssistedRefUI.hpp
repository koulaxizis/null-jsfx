/*
 * NULL JSFX - Assisted plugins: the interface's Reference File cell (4.3)
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * The REF FILE cell, drawn over a placeholder control as Noise Reduction's NOISE FILE is: it
 * steps through the WAV files of Data/null_jsfx_reference (NullWavFiles.hpp) and sets the
 * plugin's "referencefile" state (AssistedRefFile.hpp). As in the GFX JSFX's REF FILE cell, the
 * name is bright while Reference From is File.
 */

#pragma once

#include "NullUI.hpp"
#include "AssistedRefFile.hpp"

#include <cctype>
#include <cstring>
#include <string>
#include <vector>

START_NAMESPACE_DISTRHO

class NullAssistedUI : public NullKnobsUI
{
public:
    // fileCell: the placeholder control's index in the layout; fromParam: Reference From
    NullAssistedUI(const Layout& l, uint32_t fileCell, uint32_t fromParam)
        : NullKnobsUI(l), fFileCell(fileCell), fFromParam(fromParam) {}

protected:
    void onNanoDisplay() override
    {
        NullKnobsUI::onNanoDisplay();
        resetTransform();
        const float s = uiScale();
        scale(s, s);
        float cx, ry;
        cell(fFileCell, cx, ry);
        const float pw = cellW(fFileCell) - 10.0f;
        beginPath();
        roundedRect(cx - pw * 0.5f + 0.5f, ry + 33.5f, pw - 1.0f, 21.0f, 4.0f);
        fillColor(col(theme::kBackground));
        fill();
        strokeColor(col(fFileHover ? theme::kTrackHover : theme::kBorder));
        strokeWidth(1.0f);
        stroke();
        label(cx, ry + 44.0f, ALIGN_CENTER, 8.0f, 0.5f, value(fFromParam) >= 0.5f ? theme::kText : theme::kMuted,
              fFileName.empty() ? "NONE" : fFileName.c_str(), true);
        drawArrow(cx - pw * 0.5f + 7.0f, ry + 44.0f, -1.0f);
        drawArrow(cx + pw * 0.5f - 7.0f, ry + 44.0f, 1.0f);
        drawPresetMenu();
    }

    void stateChanged(const char* key, const char* value) override
    {
        if (std::strcmp(key, "referencefile") != 0)
            return;
        fFilePath = value ? value : "";
        std::string name = fFilePath;
        const size_t slash = name.find_last_of("/\\");
        if (slash != std::string::npos)
            name = name.substr(slash + 1);
        const size_t dot = name.find_last_of('.');
        if (dot != std::string::npos && dot > 0)
            name = name.substr(0, dot);
        for (char& c : name)
            c = char(std::toupper(static_cast<unsigned char>(c)));
        if (name.size() > 8)
            name = name.substr(0, 6) + "..";
        fFileName = name;
        repaint();
    }

    bool onMouse(const MouseEvent& ev) override
    {
        if (presetMouse(ev))
            return true;
        const float s = uiScale();
        const float x = float(ev.pos.getX()) / s, y = float(ev.pos.getY()) / s;
        if (ev.button == 1 && ev.press && hit(fFileCell, x, y))
        {
            float cx, ry;
            cell(fFileCell, cx, ry);
            stepFile(x < cx ? -1 : 1);
            return true;
        }
        return NullKnobsUI::onMouse(ev);
    }

    bool onMotion(const MotionEvent& ev) override
    {
        const float s = uiScale();
        const bool h = hit(fFileCell, float(ev.pos.getX()) / s, float(ev.pos.getY()) / s);
        if (h != fFileHover)
        {
            fFileHover = h;
            repaint();
        }
        return NullKnobsUI::onMotion(ev);
    }

    bool onScroll(const ScrollEvent& ev) override
    {
        if (presetOpen())
            return true;
        const float s = uiScale();
        if (hit(fFileCell, float(ev.pos.getX()) / s, float(ev.pos.getY()) / s))
        {
            const float d = float(ev.delta.getY()) + float(ev.delta.getX());
            if (d != 0.0f)
                stepFile(d > 0.0f ? 1 : -1);
            return true;
        }
        return NullKnobsUI::onScroll(ev);
    }

private:
    void stepFile(int dir)
    {
        const std::vector<std::string> files = nulljsfx::listWavFiles(nullassisted::kRefFolder);
        if (files.empty())
        {
            fFileName = "NONE";
            repaint();
            return;
        }
        int cur = -1;
        for (size_t i = 0; i < files.size(); ++i)
            if (files[i] == fFilePath)
                cur = int(i);
        const int n = int(files.size());
        const int next = cur < 0 ? (dir > 0 ? 0 : n - 1) : (cur + dir + n) % n;
        setState("referencefile", files[size_t(next)].c_str());
        stateChanged("referencefile", files[size_t(next)].c_str());
    }

    const uint32_t fFileCell, fFromParam;
    std::string fFileName, fFilePath;
    bool fFileHover = false;
};

END_NAMESPACE_DISTRHO
