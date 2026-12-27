/*
 * NULL JSFX - Ambi HOA Decoder: the JSFX sliders, shared by the plugin and the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullSliders.hpp"

namespace nullhd {

static const char* const kLayoutOptions[] = { "STEREO", "QUAD", "5.1", "7.1", "7.1.4", "9.1.6" };
static const char* const kDecoderOptions[] = { "BASIC", "MAX-RE" };

// slider1..slider6 of ambi_hoa_decoder.jsfx, in order
static const DISTRHO::SliderInfo kSliders[] = {
    { "Order", "order", 1.0f, 3.0f, 3.0f, "", 1.0f },
    { "Layout", "layout", 0.0f, 5.0f, 4.0f, "", 1.0f, kLayoutOptions },
    { "Decoder", "decoder", 0.0f, 1.0f, 1.0f, "", 1.0f, kDecoderOptions },
    { "Center", "center", 0.0f, 100.0f, 100.0f, "%", 1.0f },
    { "LFE", "lfe", -60.0f, 0.0f, -60.0f, "dB", 0.1f },
    { "Output", "output", -24.0f, 12.0f, 0.0f, "dB", 0.1f },
};
static constexpr uint32_t kNumSliders = sizeof(kSliders) / sizeof(kSliders[0]);

// the 16 AmbiX channels (ACN order) and the 16 bed pins (7.1.4, then the 9.1.6 wides and middle tops)
static const char* const kHoaNames[16] = { "W", "Y", "Z", "X", "V", "T", "R", "S",
                                           "U", "Q", "O", "M", "K", "L", "N", "P" };
static const char* const kBedNames[16] = { "L", "R", "C", "LFE", "Ls", "Rs", "Lrs", "Rrs",
                                           "Ltf", "Rtf", "Ltr", "Rtr", "Ltm", "Rtm", "Lw", "Rw" };
static constexpr uint32_t kPins = 16;

} // namespace nullhd
