/*
 * NULL JSFX - Assisted Feedback Suppressor: the JSFX sliders and the View the plugin shares with
 * the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullPlugin.hpp"
#include "AssistedFeedbackSuppressorDSP.hpp"

#include <atomic>

namespace nullafs {

static const char* const kOffOn[] = { "OFF", "ON" };
static const char* const kLiveOptions[] = { "OFF", "ON", "FREEZE" };
static const char* const kModeOptions[] = { "SPEECH", "MUSIC" };
static const char* const kWidthOptions[] = { "1/5 OCT", "1/10 OCT", "1/20 OCT", "1/40 OCT" };
static const char* const kLiftOptions[] = { "NEVER", "10 S", "30 S", "1 MIN", "5 MIN" };
static const char* const kClearOptions[] = { "OFF", "LIVE", "ALL" };
static const char* const kLinkOptions[] = { "LINKED", "DUAL MONO" };
static const char* const kNoYes[] = { "NO", "YES" };

// slider1..slider37 of assisted_feedback_suppressor.jsfx, in order; 13-37 are hidden in the JSFX
// and hold what Learn found: whether it found anything, then the twelve fixed notches'
// frequencies and depths
static const DISTRHO::SliderInfo kSliders[] = {
    { "Learn", "learn", 0.0f, 1.0f, 0.0f, "", 1.0f, kOffOn },
    { "Live", "live", 0.0f, 2.0f, 1.0f, "", 1.0f, kLiveOptions },
    { "Mode", "mode", 0.0f, 1.0f, 0.0f, "", 1.0f, kModeOptions },
    { "Sensitivity", "sensitivity", 6.0f, 20.0f, 12.0f, "dB", 0.5f },
    { "Max Depth", "max_depth", -24.0f, -3.0f, -12.0f, "dB", 0.5f },
    { "Width", "width", 0.0f, 3.0f, 1.0f, "", 1.0f, kWidthOptions },
    { "Lift", "lift", 0.0f, 4.0f, 3.0f, "", 1.0f, kLiftOptions },
    { "Low Limit", "low_limit", 20.0f, 1000.0f, 80.0f, "Hz", 1.0f },
    { "High Limit", "high_limit", 2000.0f, 20000.0f, 12000.0f, "Hz", 10.0f },
    { "Clear", "clear", 0.0f, 2.0f, 0.0f, "", 1.0f, kClearOptions },
    { "Link", "link", 0.0f, 1.0f, 0.0f, "", 1.0f, kLinkOptions },
    { "Output", "output", -24.0f, 12.0f, 0.0f, "dB", 0.1f },
    { "Learned Notches", "learned_notches", 0.0f, 1.0f, 0.0f, "", 1.0f, kNoYes },
    { "Learned 1 Freq", "learned_1_freq", 0.0f, 20000.0f, 0.0f, "Hz", 0.1f },
    { "Learned 2 Freq", "learned_2_freq", 0.0f, 20000.0f, 0.0f, "Hz", 0.1f },
    { "Learned 3 Freq", "learned_3_freq", 0.0f, 20000.0f, 0.0f, "Hz", 0.1f },
    { "Learned 4 Freq", "learned_4_freq", 0.0f, 20000.0f, 0.0f, "Hz", 0.1f },
    { "Learned 5 Freq", "learned_5_freq", 0.0f, 20000.0f, 0.0f, "Hz", 0.1f },
    { "Learned 6 Freq", "learned_6_freq", 0.0f, 20000.0f, 0.0f, "Hz", 0.1f },
    { "Learned 7 Freq", "learned_7_freq", 0.0f, 20000.0f, 0.0f, "Hz", 0.1f },
    { "Learned 8 Freq", "learned_8_freq", 0.0f, 20000.0f, 0.0f, "Hz", 0.1f },
    { "Learned 9 Freq", "learned_9_freq", 0.0f, 20000.0f, 0.0f, "Hz", 0.1f },
    { "Learned 10 Freq", "learned_10_freq", 0.0f, 20000.0f, 0.0f, "Hz", 0.1f },
    { "Learned 11 Freq", "learned_11_freq", 0.0f, 20000.0f, 0.0f, "Hz", 0.1f },
    { "Learned 12 Freq", "learned_12_freq", 0.0f, 20000.0f, 0.0f, "Hz", 0.1f },
    { "Learned 1 Depth", "learned_1_depth", -24.0f, 0.0f, 0.0f, "dB", 0.1f },
    { "Learned 2 Depth", "learned_2_depth", -24.0f, 0.0f, 0.0f, "dB", 0.1f },
    { "Learned 3 Depth", "learned_3_depth", -24.0f, 0.0f, 0.0f, "dB", 0.1f },
    { "Learned 4 Depth", "learned_4_depth", -24.0f, 0.0f, 0.0f, "dB", 0.1f },
    { "Learned 5 Depth", "learned_5_depth", -24.0f, 0.0f, 0.0f, "dB", 0.1f },
    { "Learned 6 Depth", "learned_6_depth", -24.0f, 0.0f, 0.0f, "dB", 0.1f },
    { "Learned 7 Depth", "learned_7_depth", -24.0f, 0.0f, 0.0f, "dB", 0.1f },
    { "Learned 8 Depth", "learned_8_depth", -24.0f, 0.0f, 0.0f, "dB", 0.1f },
    { "Learned 9 Depth", "learned_9_depth", -24.0f, 0.0f, 0.0f, "dB", 0.1f },
    { "Learned 10 Depth", "learned_10_depth", -24.0f, 0.0f, 0.0f, "dB", 0.1f },
    { "Learned 11 Depth", "learned_11_depth", -24.0f, 0.0f, 0.0f, "dB", 0.1f },
    { "Learned 12 Depth", "learned_12_depth", -24.0f, 0.0f, 0.0f, "dB", 0.1f },
};
static constexpr uint32_t kNumSliders = sizeof(kSliders) / sizeof(kSliders[0]);
static_assert(kNumSliders == kNumValues, "one slider per value of the DSP");

inline double sliderValue(uint32_t i, float v) noexcept { return DISTRHO::jsfxValue(kSliders[i], v); }

} // namespace nullafs

START_NAMESPACE_DISTRHO

// the plugin with its View, so the interface (direct access) can draw the spectrum, the notches
// and the list
class AssistedFeedbackSuppressorBase : public NullMultiPlugin
{
public:
    AssistedFeedbackSuppressorBase() : NullMultiPlugin(nullafs::kSliders, nullafs::kNumSliders) {}
    nullafs::View view;
};

END_NAMESPACE_DISTRHO
