/*
 * NULL JSFX - Assisted Comp: the JSFX sliders, shared by the plugin and the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullSliders.hpp"

namespace nullassistedcomp {

static const char* const kLearnOptions[] = { "Off", "On" };
static const char* const kSourceOptions[] = { "Vocal", "Drums", "Bass", "Instrument", "Mix" };
static const char* const kTargetOptions[] = { "Natural", "Warm", "Bright", "Punchy", "Radio", "Podcast", "Lo-Fi" };
static const char* const kExtraTargetOptions[] = { "Off", "Airy", "Vintage", "Modern", "Dark", "Audiobook", "Broadcast", "Streaming" };
static const char* const kDetailOptions[] = { "General", "Male Vocal", "Female Vocal", "Rap", "Backing Vocal", "Speech", "Acoustic Guitar", "Electric Guitar", "Piano/Keys", "Synth Pad", "Synth Lead", "Strings", "Brass/Wind", "Kick", "Snare", "Overheads", "Full Kit", "Percussion", "Electric Bass", "Synth/808 Bass", "Upright Bass" };
static const char* const kLearnedOptions[] = { "No", "Yes" };
static const char* const kRefFromOptions[] = { "Input 3/4", "File" };

// slider1..slider26 of assisted_comp.jsfx, in order; 9-14 and 16-19 are hidden in the JSFX and hold
// what Learn measured; 15-19 came in 4.3 (20 Extra Target and 21 Source Detail too; 22-26 the reference)
static const DISTRHO::SliderInfo kSliders[] = {
    { "Learn", "learn", 0.0f, 1.0f, 0.0f, "", 1.0f, kLearnOptions },
    { "Source", "source", 0.0f, 4.0f, 0.0f, "", 1.0f, kSourceOptions },
    { "Target", "target", 0.0f, 6.0f, 0.0f, "", 1.0f, kTargetOptions },
    { "Amount", "amount", 0.0f, 150.0f, 100.0f, "%", 1.0f },
    { "Squash Trim", "squash_trim", -6.0f, 6.0f, 0.0f, "dB", 0.1f },
    { "Speed Trim", "speed_trim", -2.0f, 2.0f, 0.0f, "", 0.1f },
    { "Mix", "mix", 0.0f, 100.0f, 100.0f, "%", 1.0f },
    { "Output", "output", -12.0f, 12.0f, 0.0f, "dB", 0.1f },
    { "Learned", "learned", 0.0f, 1.0f, 0.0f, "", 1.0f, kLearnedOptions },
    { "Learned Loud", "learned_loud", -80.0f, 0.0f, -18.0f, "dB", 0.1f },
    { "Learned Median", "learned_median", -80.0f, 0.0f, -24.0f, "dB", 0.1f },
    { "Learned Crest", "learned_crest", 0.0f, 30.0f, 12.0f, "dB", 0.1f },
    { "Learned Onset", "learned_onset", 0.0f, 2000.0f, 0.0f, "ms", 1.0f },
    { "Learned Loudness", "learned_loudness", -70.0f, 0.0f, -23.0f, "LUFS", 0.1f },
    { "Auto Source", "auto_source", 0.0f, 1.0f, 0.0f, "", 1.0f, kLearnOptions },
    { "Learned Source", "learned_source", 0.0f, 4.0f, 3.0f, "", 1.0f, kSourceOptions },
    { "Learned Voiced", "learned_voiced", -1.0f, 100.0f, -1.0f, "%", 1.0f },
    { "Learned Pitch", "learned_pitch", 0.0f, 1000.0f, 0.0f, "Hz", 1.0f },
    { "Learned Pitch Low", "learned_pitch_low", 0.0f, 1000.0f, 0.0f, "Hz", 1.0f },
    { "Extra Target", "extra_target", 0.0f, 7.0f, 0.0f, "", 1.0f, kExtraTargetOptions },
    { "Source Detail", "source_detail", 0.0f, 20.0f, 0.0f, "", 1.0f, kDetailOptions },
    { "Learn Reference", "learn_reference", 0.0f, 1.0f, 0.0f, "", 1.0f, kLearnOptions },
    { "Use Reference", "use_reference", 0.0f, 1.0f, 0.0f, "", 1.0f, kLearnOptions },
    { "Reference Learned", "reference_learned", 0.0f, 1.0f, 0.0f, "", 1.0f, kLearnedOptions },
    { "Reference Crest", "reference_crest", 0.0f, 30.0f, 12.0f, "dB", 0.1f },
    { "Reference Loudness", "reference_loudness", -70.0f, 0.0f, -23.0f, "LUFS", 0.1f },
    // 4.3, appended: where Learn Reference listens (the Reference File itself is the "referencefile"
    // state, not a parameter, like Noise Reduction's Noise File)
    { "Reference From", "reference_from", 0.0f, 1.0f, 0.0f, "", 1.0f, kRefFromOptions },
};
static constexpr uint32_t kNumSliders = sizeof(kSliders) / sizeof(kSliders[0]);

// the JSFX's double for a host float (NullSliders.hpp)
inline double sliderValue(uint32_t i, float v) noexcept { return DISTRHO::jsfxValue(kSliders[i], v); }

} // namespace nullassistedcomp
