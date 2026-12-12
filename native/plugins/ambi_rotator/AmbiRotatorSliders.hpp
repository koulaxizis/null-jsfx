/*
 * NULL JSFX - Ambi Rotator: the JSFX sliders, shared by the plugin and the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullSliders.hpp"

namespace nullar {

static const char* const kMirrorOptions[] = { "OFF", "L-R", "F-B", "U-D" };
static const char* const kFormatOptions[] = { "AMBIX", "FUMA" };

// slider1..slider7 of ambi_rotator.jsfx, in order
static const DISTRHO::SliderInfo kSliders[] = {
    { "Yaw", "yaw", -180.0f, 180.0f, 0.0f, "deg", 1.0f },
    { "Pitch", "pitch", -90.0f, 90.0f, 0.0f, "deg", 1.0f },
    { "Roll", "roll", -180.0f, 180.0f, 0.0f, "deg", 1.0f },
    { "Mirror", "mirror", 0.0f, 3.0f, 0.0f, "", 1.0f, kMirrorOptions },
    { "Input Format", "input_format", 0.0f, 1.0f, 0.0f, "", 1.0f, kFormatOptions },
    { "Output Format", "output_format", 0.0f, 1.0f, 0.0f, "", 1.0f, kFormatOptions },
    { "Output", "output", -24.0f, 12.0f, 0.0f, "dB", 0.1f },
};
static constexpr uint32_t kNumSliders = sizeof(kSliders) / sizeof(kSliders[0]);

// the four channels, as the JSFX names its pins (AmbiX order; FuMa when a format says so)
static const char* const kFoaNames[4] = { "W", "Y", "Z", "X" };

} // namespace nullar
