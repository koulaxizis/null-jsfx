/*
 * NULL JSFX - Ambi Binaural: the JSFX sliders, shared by the plugin and the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullSliders.hpp"

namespace nullab {

static const char* const kDecoderOptions[] = { "BASIC", "MAX-RE" };

// slider1..slider4 of ambi_binaural.jsfx, in order
static const DISTRHO::SliderInfo kSliders[] = {
    { "Decoder", "decoder", 0.0f, 1.0f, 1.0f, "", 1.0f, kDecoderOptions },
    { "Head Size", "head_size", 14.0f, 20.0f, 17.5f, "cm", 0.1f },
    { "Room", "room", 0.0f, 100.0f, 20.0f, "%", 1.0f },
    { "Output", "output", -24.0f, 12.0f, 0.0f, "dB", 0.1f },
};
static constexpr uint32_t kNumSliders = sizeof(kSliders) / sizeof(kSliders[0]);

// the four AmbiX channels (ACN order), as the JSFX names its pins
static const char* const kFoaNames[4] = { "W", "Y", "Z", "X" };

} // namespace nullab
