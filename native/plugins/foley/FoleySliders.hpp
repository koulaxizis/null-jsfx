/*
 * NULL JSFX - Foley: the JSFX sliders, shared by the plugin and the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullSliders.hpp"
#include "FoleyDSP.hpp"

namespace nullfoley {

static const char* const kSounds[] = { "Wind", "Rain", "Fire", "Stream", "Whoosh", "Typewriter" };
static const char* const kPlays[] = { "Continuous", "Notes" };
static const char* const kWheels[] = { "Off", "Intensity" };

// slider1..slider12 of foley.jsfx, in order
static const DISTRHO::SliderInfo kSliders[] = {
    { "Sound", "sound", 0.0f, 5.0f, 0.0f, "", 1.0f, kSounds },
    { "Play", "play", 0.0f, 1.0f, 0.0f, "", 1.0f, kPlays },
    { "Intensity", "intensity", 0.0f, 100.0f, 50.0f, "%", 1.0f },
    { "Variation", "variation", 0.0f, 100.0f, 50.0f, "%", 1.0f },
    { "Whoosh Length", "whoosh_length", 100.0f, 4000.0f, 900.0f, "ms", 1.0f },
    { "Distance", "distance", 0.0f, 100.0f, 0.0f, "%", 1.0f },
    { "Width", "width", 0.0f, 100.0f, 70.0f, "%", 1.0f },
    { "Tone", "tone", -100.0f, 100.0f, 0.0f, "%", 1.0f },
    { "Mod Wheel", "mod_wheel", 0.0f, 1.0f, 1.0f, "", 1.0f, kWheels },
    { "Seed", "seed", 1.0f, 999.0f, 1.0f, "", 1.0f },
    { "Velocity", "velocity", 0.0f, 100.0f, 50.0f, "%", 1.0f },
    { "Volume", "volume", -24.0f, 12.0f, -4.0f, "dB", 0.1f },
};
static constexpr uint32_t kNumParams = sizeof(kSliders) / sizeof(kSliders[0]);
static_assert(kNumParams == uint32_t(kNumSliders), "one parameter per slider");

// the same sliders with the interface's labels for the selectors
static const char* const kUiSounds[] = { "WIND", "RAIN", "FIRE", "STREAM", "WHOOSH", "TYPEWRITER" };
static const char* const kUiPlays[] = { "CONTINUOUS", "NOTES" };
static const char* const kUiWheels[] = { "OFF", "INTENSITY" };
static const DISTRHO::SliderInfo kUiSliders[] = {
    { "Sound", "sound", 0.0f, 5.0f, 0.0f, "", 1.0f, kUiSounds },
    { "Play", "play", 0.0f, 1.0f, 0.0f, "", 1.0f, kUiPlays },
    kSliders[2], kSliders[3], kSliders[4], kSliders[5], kSliders[6], kSliders[7],
    { "Mod Wheel", "mod_wheel", 0.0f, 1.0f, 1.0f, "", 1.0f, kUiWheels },
    kSliders[9], kSliders[10], kSliders[11],
};

// the JSFX's double for a host float (NullSliders.hpp)
inline double sliderValue(uint32_t i, float v) noexcept { return DISTRHO::jsfxValue(kSliders[i], v); }

} // namespace nullfoley
