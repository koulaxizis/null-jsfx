/*
 * NULL JSFX - Feedback Finder: the JSFX sliders and the View the plugin shares with the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullPlugin.hpp"
#include "FeedbackFinderDSP.hpp"

namespace nullff {

static const char* const kMemoryOptions[] = { "2 S", "5 S", "10 S", "LATCH" };
static const char* const kClearOptions[] = { "OFF", "CLEAR" };
static const char* const kInputOptions[] = { "STEREO", "LEFT", "RIGHT" };
static const char* const kOutputOptions[] = { "THRU", "MUTE", "LISTEN" };

// slider1..slider8 of feedback_finder.jsfx, in order
static const DISTRHO::SliderInfo kSliders[] = {
    { "Low Limit", "low_limit", 20.0f, 1000.0f, 80.0f, "Hz", 1.0f },
    { "High Limit", "high_limit", 2000.0f, 20000.0f, 12000.0f, "Hz", 10.0f },
    { "Threshold", "threshold", 6.0f, 20.0f, 10.0f, "dB", 0.5f },
    { "Range", "range", 10.0f, 60.0f, 30.0f, "dB", 1.0f },
    { "Memory", "memory", 0.0f, 3.0f, 3.0f, "", 1.0f, kMemoryOptions },
    { "Clear", "clear", 0.0f, 1.0f, 0.0f, "", 1.0f, kClearOptions },
    { "Input", "input", 0.0f, 2.0f, 0.0f, "", 1.0f, kInputOptions },
    { "Output", "output", 0.0f, 2.0f, 0.0f, "", 1.0f, kOutputOptions },
};
static constexpr uint32_t kNumSliders = sizeof(kSliders) / sizeof(kSliders[0]);

} // namespace nullff

START_NAMESPACE_DISTRHO

// the plugin with its View, so the interface (direct access) can draw the spectrum and the list
class FeedbackFinderBase : public NullMultiPlugin
{
public:
    FeedbackFinderBase() : NullMultiPlugin(nullff::kSliders, nullff::kNumSliders) {}
    nullff::View view;
};

END_NAMESPACE_DISTRHO
