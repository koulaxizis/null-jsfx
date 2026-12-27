/*
 * NULL JSFX - Ambi HOA Encoder: the JSFX sliders, shared by the plugin and the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullSliders.hpp"

namespace nullhe {

static const char* const kInputOptions[] = { "MONO", "STEREO" };

// slider1..slider7 of ambi_hoa_encoder.jsfx, in order
static const DISTRHO::SliderInfo kSliders[] = {
    { "Order", "order", 1.0f, 3.0f, 3.0f, "", 1.0f },
    { "Input", "input", 0.0f, 1.0f, 1.0f, "", 1.0f, kInputOptions },
    { "Azimuth", "azimuth", -180.0f, 180.0f, 0.0f, "deg", 1.0f },
    { "Elevation", "elevation", -90.0f, 90.0f, 0.0f, "deg", 1.0f },
    { "Width", "width", 0.0f, 180.0f, 60.0f, "deg", 1.0f },
    { "Spread", "spread", 0.0f, 100.0f, 0.0f, "%", 1.0f },
    { "Output", "output", -24.0f, 12.0f, 0.0f, "dB", 0.1f },
};
static constexpr uint32_t kNumSliders = sizeof(kSliders) / sizeof(kSliders[0]);

// the 16 AmbiX channels (ACN order), as the JSFX names its pins (FuMa letters above degree 1)
static const char* const kHoaNames[16] = { "W", "Y", "Z", "X", "V", "T", "R", "S",
                                           "U", "Q", "O", "M", "K", "L", "N", "P" };

} // namespace nullhe
