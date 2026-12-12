/*
 * NULL JSFX - Ambi Decoder: the JSFX sliders, shared by the plugin and the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullSliders.hpp"

namespace nullad {

static const char* const kLayoutOptions[] = { "STEREO", "QUAD", "5.1", "7.1", "7.1.4" };
static const char* const kDecoderOptions[] = { "BASIC", "MAX-RE" };

// slider1..slider5 of ambi_decoder.jsfx, in order
static const DISTRHO::SliderInfo kSliders[] = {
    { "Layout", "layout", 0.0f, 4.0f, 2.0f, "", 1.0f, kLayoutOptions },
    { "Decoder", "decoder", 0.0f, 1.0f, 1.0f, "", 1.0f, kDecoderOptions },
    { "Center", "center", 0.0f, 100.0f, 100.0f, "%", 1.0f },
    { "LFE", "lfe", -60.0f, 0.0f, -60.0f, "dB", 0.1f },
    { "Output", "output", -24.0f, 12.0f, 0.0f, "dB", 0.1f },
};
static constexpr uint32_t kNumSliders = sizeof(kSliders) / sizeof(kSliders[0]);

// the four AmbiX channels (ACN order) and the twelve bed pins, as the JSFX names its pins
static const char* const kFoaNames[4] = { "W", "Y", "Z", "X" };
static constexpr int kPins = 12;
static const char* const kPinNames[kPins] = { "L", "R", "C", "LFE", "Ls", "Rs", "Lrs", "Rrs", "Ltf", "Rtf", "Ltr", "Rtr" };

} // namespace nullad
