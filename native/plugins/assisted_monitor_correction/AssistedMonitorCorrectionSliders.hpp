/*
 * NULL JSFX - Assisted Monitor Correction: the JSFX sliders, shared by the plugin and the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullSliders.hpp"

namespace nullassistedmc {

static const char* const kLearnOptions[] = { "Off", "Left", "Right", "Both", "Clear" };
static const char* const kTargetOptions[] = { "Flat", "Gentle Tilt", "Warm" };
static const char* const kRangeOptions[] = { "Low", "Full" };
static const char* const kModeOptions[] = { "Correct", "Bypass", "Mute" };

// slider1..slider60 of assisted_monitor_correction.jsfx, in order; 9-60 are hidden in the JSFX and
// hold what Learn measured: the positions averaged per speaker, eight bells per speaker (left
// 11-34, right 35-58: frequency, gain, Q) and each speaker's low end
static const DISTRHO::SliderInfo kSliders[] = {
    { "Learn", "learn", 0.0f, 4.0f, 0.0f, "", 1.0f, kLearnOptions },
    { "Target", "target", 0.0f, 2.0f, 0.0f, "", 1.0f, kTargetOptions },
    { "Range", "range", 0.0f, 1.0f, 0.0f, "", 1.0f, kRangeOptions },
    { "Max Boost", "max_boost", 0.0f, 6.0f, 3.0f, "dB", 0.5f },
    { "Amount", "amount", 0.0f, 100.0f, 100.0f, "%", 1.0f },
    { "Sweep Level", "sweep_level", -40.0f, -6.0f, -20.0f, "dBFS", 0.5f },
    { "Mode", "mode", 0.0f, 2.0f, 0.0f, "", 1.0f, kModeOptions },
    { "Output", "output", -12.0f, 12.0f, 0.0f, "dB", 0.1f },
    { "Learned Positions L", "learned_positions_l", 0.0f, 99.0f, 0.0f, "", 1.0f },
    { "Learned Positions R", "learned_positions_r", 0.0f, 99.0f, 0.0f, "", 1.0f },
    { "Learned L1 Freq", "learned_l1_freq", 20.0f, 20000.0f, 100.0f, "Hz", 0.1f },
    { "Learned L1 Gain", "learned_l1_gain", -12.0f, 6.0f, 0.0f, "dB", 0.01f },
    { "Learned L1 Q", "learned_l1_q", 0.5f, 12.0f, 1.0f, "", 0.01f },
    { "Learned L2 Freq", "learned_l2_freq", 20.0f, 20000.0f, 100.0f, "Hz", 0.1f },
    { "Learned L2 Gain", "learned_l2_gain", -12.0f, 6.0f, 0.0f, "dB", 0.01f },
    { "Learned L2 Q", "learned_l2_q", 0.5f, 12.0f, 1.0f, "", 0.01f },
    { "Learned L3 Freq", "learned_l3_freq", 20.0f, 20000.0f, 100.0f, "Hz", 0.1f },
    { "Learned L3 Gain", "learned_l3_gain", -12.0f, 6.0f, 0.0f, "dB", 0.01f },
    { "Learned L3 Q", "learned_l3_q", 0.5f, 12.0f, 1.0f, "", 0.01f },
    { "Learned L4 Freq", "learned_l4_freq", 20.0f, 20000.0f, 100.0f, "Hz", 0.1f },
    { "Learned L4 Gain", "learned_l4_gain", -12.0f, 6.0f, 0.0f, "dB", 0.01f },
    { "Learned L4 Q", "learned_l4_q", 0.5f, 12.0f, 1.0f, "", 0.01f },
    { "Learned L5 Freq", "learned_l5_freq", 20.0f, 20000.0f, 100.0f, "Hz", 0.1f },
    { "Learned L5 Gain", "learned_l5_gain", -12.0f, 6.0f, 0.0f, "dB", 0.01f },
    { "Learned L5 Q", "learned_l5_q", 0.5f, 12.0f, 1.0f, "", 0.01f },
    { "Learned L6 Freq", "learned_l6_freq", 20.0f, 20000.0f, 100.0f, "Hz", 0.1f },
    { "Learned L6 Gain", "learned_l6_gain", -12.0f, 6.0f, 0.0f, "dB", 0.01f },
    { "Learned L6 Q", "learned_l6_q", 0.5f, 12.0f, 1.0f, "", 0.01f },
    { "Learned L7 Freq", "learned_l7_freq", 20.0f, 20000.0f, 100.0f, "Hz", 0.1f },
    { "Learned L7 Gain", "learned_l7_gain", -12.0f, 6.0f, 0.0f, "dB", 0.01f },
    { "Learned L7 Q", "learned_l7_q", 0.5f, 12.0f, 1.0f, "", 0.01f },
    { "Learned L8 Freq", "learned_l8_freq", 20.0f, 20000.0f, 100.0f, "Hz", 0.1f },
    { "Learned L8 Gain", "learned_l8_gain", -12.0f, 6.0f, 0.0f, "dB", 0.01f },
    { "Learned L8 Q", "learned_l8_q", 0.5f, 12.0f, 1.0f, "", 0.01f },
    { "Learned R1 Freq", "learned_r1_freq", 20.0f, 20000.0f, 100.0f, "Hz", 0.1f },
    { "Learned R1 Gain", "learned_r1_gain", -12.0f, 6.0f, 0.0f, "dB", 0.01f },
    { "Learned R1 Q", "learned_r1_q", 0.5f, 12.0f, 1.0f, "", 0.01f },
    { "Learned R2 Freq", "learned_r2_freq", 20.0f, 20000.0f, 100.0f, "Hz", 0.1f },
    { "Learned R2 Gain", "learned_r2_gain", -12.0f, 6.0f, 0.0f, "dB", 0.01f },
    { "Learned R2 Q", "learned_r2_q", 0.5f, 12.0f, 1.0f, "", 0.01f },
    { "Learned R3 Freq", "learned_r3_freq", 20.0f, 20000.0f, 100.0f, "Hz", 0.1f },
    { "Learned R3 Gain", "learned_r3_gain", -12.0f, 6.0f, 0.0f, "dB", 0.01f },
    { "Learned R3 Q", "learned_r3_q", 0.5f, 12.0f, 1.0f, "", 0.01f },
    { "Learned R4 Freq", "learned_r4_freq", 20.0f, 20000.0f, 100.0f, "Hz", 0.1f },
    { "Learned R4 Gain", "learned_r4_gain", -12.0f, 6.0f, 0.0f, "dB", 0.01f },
    { "Learned R4 Q", "learned_r4_q", 0.5f, 12.0f, 1.0f, "", 0.01f },
    { "Learned R5 Freq", "learned_r5_freq", 20.0f, 20000.0f, 100.0f, "Hz", 0.1f },
    { "Learned R5 Gain", "learned_r5_gain", -12.0f, 6.0f, 0.0f, "dB", 0.01f },
    { "Learned R5 Q", "learned_r5_q", 0.5f, 12.0f, 1.0f, "", 0.01f },
    { "Learned R6 Freq", "learned_r6_freq", 20.0f, 20000.0f, 100.0f, "Hz", 0.1f },
    { "Learned R6 Gain", "learned_r6_gain", -12.0f, 6.0f, 0.0f, "dB", 0.01f },
    { "Learned R6 Q", "learned_r6_q", 0.5f, 12.0f, 1.0f, "", 0.01f },
    { "Learned R7 Freq", "learned_r7_freq", 20.0f, 20000.0f, 100.0f, "Hz", 0.1f },
    { "Learned R7 Gain", "learned_r7_gain", -12.0f, 6.0f, 0.0f, "dB", 0.01f },
    { "Learned R7 Q", "learned_r7_q", 0.5f, 12.0f, 1.0f, "", 0.01f },
    { "Learned R8 Freq", "learned_r8_freq", 20.0f, 20000.0f, 100.0f, "Hz", 0.1f },
    { "Learned R8 Gain", "learned_r8_gain", -12.0f, 6.0f, 0.0f, "dB", 0.01f },
    { "Learned R8 Q", "learned_r8_q", 0.5f, 12.0f, 1.0f, "", 0.01f },
    { "Learned Low End L", "learned_low_end_l", 0.0f, 1000.0f, 0.0f, "Hz", 1.0f },
    { "Learned Low End R", "learned_low_end_r", 0.0f, 1000.0f, 0.0f, "Hz", 1.0f },
};
static constexpr uint32_t kNumSliders = sizeof(kSliders) / sizeof(kSliders[0]);

// the JSFX's double for a host float (NullSliders.hpp)
inline double sliderValue(uint32_t i, float v) noexcept { return DISTRHO::jsfxValue(kSliders[i], v); }

} // namespace nullassistedmc
