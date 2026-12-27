/*
 * NULL JSFX - Spectral Edit: the JSFX sliders, shared by the plugin and the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullSliders.hpp"

namespace nullspedit {

static const char* const kOffOn[] = { "OFF", "ON" };
static const char* const kBaseOptions[] = { "ITEM", "PROJECT" };
static const char* const kBaseHostOptions[] = { "Source (Item)", "Project" };

// slider1..slider5 of spectral_edit.jsfx, in order (4: the take's playrate, hidden in REAPER)
static const DISTRHO::SliderInfo kSliders[] = {
    { "Amount", "amount", 0.0f, 200.0f, 100.0f, "%", 1.0f },
    { "Edits", "edits", 0.0f, 1.0f, 1.0f, "", 1.0f, kOffOn },
    { "Time Base", "time_base", 0.0f, 1.0f, 0.0f, "", 1.0f, kBaseOptions, kBaseHostOptions },
    { "Playrate", "playrate", 0.01f, 100.0f, 1.0f, "", 0.000001f },
    { "Solo Edit", "solo_edit", 0.0f, 256.0f, 0.0f, "", 1.0f },
};
static constexpr uint32_t kNumSliders = sizeof(kSliders) / sizeof(kSliders[0]);

// a parameter's float as the JSFX holds the slider (NullSliders.hpp jsfxValue)
inline double sliderValue(uint32_t i, float v) noexcept
{
    return i < kNumSliders ? DISTRHO::jsfxValue(kSliders[i], v) : 0.0;
}

enum : uint32_t { kAmount, kEdits, kTimeBase, kPlayrate, kSoloEdit };

} // namespace nullspedit
