/*
 * NULL JSFX - Ambi Mic: the JSFX sliders, shared by the plugin and the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullSliders.hpp"

namespace nullam {

static const char* const kMountOptions[] = { "UPRIGHT", "UPSIDE DOWN", "ENDFIRE" };

// slider1..slider3 of ambi_mic.jsfx, in order
static const DISTRHO::SliderInfo kSliders[] = {
    { "Mount", "mount", 0.0f, 2.0f, 0.0f, "", 1.0f, kMountOptions },
    { "Capsule Pattern", "capsule_pattern", 10.0f, 90.0f, 50.0f, "%", 1.0f },
    { "Output", "output", -24.0f, 12.0f, 0.0f, "dB", 0.1f },
};
static constexpr uint32_t kNumSliders = sizeof(kSliders) / sizeof(kSliders[0]);

// the four capsules (A-format) in and the four AmbiX channels (ACN order) out, as the JSFX names its pins
static const char* const kCapsuleNames[4] = { "FLU", "FRD", "BLD", "BRU" };
static const char* const kFoaNames[4] = { "W", "Y", "Z", "X" };

} // namespace nullam
