/*
 * NULL JSFX - Loop Mix: the JSFX sliders, shared by the plugin and the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * slider1..slider4 of the JSFX (Loop A..D, file sliders) are not parameters here: the files are
 * the "loop_a".."loop_d" states (paths). The parameters are slider5..slider17, in order.
 */

#pragma once

#include "NullSliders.hpp"
#include "LoopMixDSP.hpp"

namespace nullloopmix {

static const char* const kLengths[] = { "1 Bar", "2 Bars", "4 Bars", "8 Bars" };
static const char* const kSlices[] = { "8", "16", "32" };
static const char* const kRerolls[] = { "Off", "Every Loop", "Every 2 Loops", "Every 4 Loops" };
static const char* const kInputs[] = { "Through", "Muted" };

static const DISTRHO::SliderInfo kSliders[] = {
    { "Loop Length", "loop_length", 0.0f, 3.0f, 0.0f, "", 1.0f, kLengths },
    { "Slices", "slices", 0.0f, 2.0f, 1.0f, "", 1.0f, kSlices },
    { "Variation", "variation", 0.0f, 100.0f, 30.0f, "%", 1.0f },
    { "Shuffle", "shuffle", 0.0f, 100.0f, 20.0f, "%", 1.0f },
    { "Density", "density", 0.0f, 100.0f, 100.0f, "%", 1.0f },
    { "Reverse Chance", "reverse_chance", 0.0f, 100.0f, 0.0f, "%", 1.0f },
    { "Repeat Chance", "repeat_chance", 0.0f, 100.0f, 10.0f, "%", 1.0f },
    { "Pitch Chance", "pitch_chance", 0.0f, 100.0f, 0.0f, "%", 1.0f },
    { "Seed", "seed", 1.0f, 999.0f, 1.0f, "", 1.0f },
    { "Reroll", "reroll", 0.0f, 3.0f, 0.0f, "", 1.0f, kRerolls },
    { "Gate", "gate", 0.0f, 100.0f, 100.0f, "%", 1.0f },
    { "Input", "input", 0.0f, 1.0f, 0.0f, "", 1.0f, kInputs },
    { "Volume", "volume", -24.0f, 12.0f, 0.0f, "dB", 0.1f },
};
static constexpr uint32_t kNumSliders = sizeof(kSliders) / sizeof(kSliders[0]);
static_assert(kNumSliders == uint32_t(kNumParams), "one parameter per slider");

// the same sliders with the interface's labels for the selectors
static const char* const kUiLengths[] = { "1 BAR", "2 BARS", "4 BARS", "8 BARS" };
static const char* const kUiRerolls[] = { "OFF", "EVERY LOOP", "EVERY 2", "EVERY 4" };
static const char* const kUiInputs[] = { "THROUGH", "MUTED" };
static const DISTRHO::SliderInfo kUiSliders[] = {
    { "Loop Length", "loop_length", 0.0f, 3.0f, 0.0f, "", 1.0f, kUiLengths },
    kSliders[1], kSliders[2], kSliders[3], kSliders[4], kSliders[5], kSliders[6], kSliders[7], kSliders[8],
    { "Reroll", "reroll", 0.0f, 3.0f, 0.0f, "", 1.0f, kUiRerolls },
    kSliders[10],
    { "Input", "input", 0.0f, 1.0f, 0.0f, "", 1.0f, kUiInputs },
    kSliders[12],
};

// the JSFX's double for a host float (NullSliders.hpp)
inline double sliderValue(uint32_t i, float v) noexcept { return DISTRHO::jsfxValue(kSliders[i], v); }

// the states, one per loop (slider1..slider4)
static const char* const kStateKeys[4] = { "loop_a", "loop_b", "loop_c", "loop_d" };

} // namespace nullloopmix
