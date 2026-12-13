/*
 * NULL JSFX - Assisted EQ: the JSFX sliders, shared by the plugin and the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullSliders.hpp"

namespace nullassistedeq {

static const char* const kLearnOptions[] = { "Off", "On" };
static const char* const kSourceOptions[] = { "Vocal", "Drums", "Bass", "Instrument", "Mix" };
static const char* const kTargetOptions[] = { "Natural", "Warm", "Bright", "Punchy", "Radio", "Podcast", "Lo-Fi" };
static const char* const kExtraTargetOptions[] = { "Off", "Airy", "Vintage", "Modern", "Dark", "Audiobook", "Broadcast", "Streaming" };
static const char* const kDetailOptions[] = { "General", "Male Vocal", "Female Vocal", "Rap", "Backing Vocal", "Speech", "Acoustic Guitar", "Electric Guitar", "Piano/Keys", "Synth Pad", "Synth Lead", "Strings", "Brass/Wind", "Kick", "Snare", "Overheads", "Full Kit", "Percussion", "Electric Bass", "Synth/808 Bass", "Upright Bass" };
static const char* const kLearnedOptions[] = { "No", "Yes" };
static const char* const kRefFromOptions[] = { "Input 3/4", "File" };

// slider1..slider38 of assisted_eq.jsfx, in order; 9-16 and 18-28 are hidden in the JSFX and hold
// what Learn measured; 17-28 came in 4.3 (29 Extra Target and 30 Source Detail too; 31-38 the reference)
static const DISTRHO::SliderInfo kSliders[] = {
    { "Learn", "learn", 0.0f, 1.0f, 0.0f, "", 1.0f, kLearnOptions },
    { "Source", "source", 0.0f, 4.0f, 0.0f, "", 1.0f, kSourceOptions },
    { "Target", "target", 0.0f, 6.0f, 0.0f, "", 1.0f, kTargetOptions },
    { "Amount", "amount", 0.0f, 150.0f, 100.0f, "%", 1.0f },
    { "Low Trim", "low_trim", -6.0f, 6.0f, 0.0f, "dB", 0.1f },
    { "Mid Trim", "mid_trim", -6.0f, 6.0f, 0.0f, "dB", 0.1f },
    { "High Trim", "high_trim", -6.0f, 6.0f, 0.0f, "dB", 0.1f },
    { "Output", "output", -12.0f, 12.0f, 0.0f, "dB", 0.1f },
    { "Learned", "learned", 0.0f, 1.0f, 0.0f, "", 1.0f, kLearnedOptions },
    { "Learned Low", "learned_low", -24.0f, 24.0f, 0.0f, "dB", 0.1f },
    { "Learned Mud", "learned_mud", -24.0f, 24.0f, 0.0f, "dB", 0.1f },
    { "Learned Mud Freq", "learned_mud_freq", 200.0f, 500.0f, 300.0f, "Hz", 1.0f },
    { "Learned Honk", "learned_honk", -24.0f, 24.0f, 0.0f, "dB", 0.1f },
    { "Learned Presence", "learned_presence", -24.0f, 24.0f, 0.0f, "dB", 0.1f },
    { "Learned Air", "learned_air", -24.0f, 24.0f, 0.0f, "dB", 0.1f },
    { "Learned Lowest", "learned_lowest", 20.0f, 500.0f, 20.0f, "Hz", 1.0f },
    { "Auto Source", "auto_source", 0.0f, 1.0f, 0.0f, "", 1.0f, kLearnOptions },
    { "Learned Source", "learned_source", 0.0f, 4.0f, 3.0f, "", 1.0f, kSourceOptions },
    { "Learned Voiced", "learned_voiced", -1.0f, 100.0f, -1.0f, "%", 1.0f },
    { "Learned Pitch", "learned_pitch", 0.0f, 1000.0f, 0.0f, "Hz", 1.0f },
    { "Learned Pitch Low", "learned_pitch_low", 0.0f, 1000.0f, 0.0f, "Hz", 1.0f },
    { "Learned Sibilance", "learned_sibilance", 0.0f, 30.0f, 0.0f, "dB", 0.1f },
    { "Learned Resonance 1", "learned_resonance_1", 0.0f, 20000.0f, 0.0f, "Hz", 1.0f },
    { "Learned Resonance 1 Excess", "learned_resonance_1_excess", 0.0f, 24.0f, 0.0f, "dB", 0.1f },
    { "Learned Resonance 2", "learned_resonance_2", 0.0f, 20000.0f, 0.0f, "Hz", 1.0f },
    { "Learned Resonance 2 Excess", "learned_resonance_2_excess", 0.0f, 24.0f, 0.0f, "dB", 0.1f },
    { "Learned Resonance 3", "learned_resonance_3", 0.0f, 20000.0f, 0.0f, "Hz", 1.0f },
    { "Learned Resonance 3 Excess", "learned_resonance_3_excess", 0.0f, 24.0f, 0.0f, "dB", 0.1f },
    { "Extra Target", "extra_target", 0.0f, 7.0f, 0.0f, "", 1.0f, kExtraTargetOptions },
    { "Source Detail", "source_detail", 0.0f, 20.0f, 0.0f, "", 1.0f, kDetailOptions },
    { "Learn Reference", "learn_reference", 0.0f, 1.0f, 0.0f, "", 1.0f, kLearnOptions },
    { "Use Reference", "use_reference", 0.0f, 1.0f, 0.0f, "", 1.0f, kLearnOptions },
    { "Reference Learned", "reference_learned", 0.0f, 1.0f, 0.0f, "", 1.0f, kLearnedOptions },
    { "Reference Low", "reference_low", -24.0f, 24.0f, 0.0f, "dB", 0.1f },
    { "Reference Mud", "reference_mud", -24.0f, 24.0f, 0.0f, "dB", 0.1f },
    { "Reference Honk", "reference_honk", -24.0f, 24.0f, 0.0f, "dB", 0.1f },
    { "Reference Presence", "reference_presence", -24.0f, 24.0f, 0.0f, "dB", 0.1f },
    { "Reference Air", "reference_air", -24.0f, 24.0f, 0.0f, "dB", 0.1f },
    // 4.3, appended: where Learn Reference listens (the Reference File itself is the "referencefile"
    // state, not a parameter, like Noise Reduction's Noise File)
    { "Reference From", "reference_from", 0.0f, 1.0f, 0.0f, "", 1.0f, kRefFromOptions },
};
static constexpr uint32_t kNumSliders = sizeof(kSliders) / sizeof(kSliders[0]);

// the JSFX's double for a host float (NullSliders.hpp)
inline double sliderValue(uint32_t i, float v) noexcept { return DISTRHO::jsfxValue(kSliders[i], v); }

} // namespace nullassistedeq
