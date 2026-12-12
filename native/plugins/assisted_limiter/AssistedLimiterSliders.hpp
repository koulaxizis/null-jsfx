/*
 * NULL JSFX - Assisted Limiter: the JSFX sliders, shared by the plugin and the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullSliders.hpp"

namespace nullassistedlimiter {

static const char* const kLearnOptions[] = { "Off", "On" };
static const char* const kSourceOptions[] = { "Vocal", "Drums", "Bass", "Instrument", "Mix" };
static const char* const kTargetOptions[] = { "Streaming", "Apple", "Podcast", "Broadcast", "Club", "CD", "ACX" };
static const char* const kListenOptions[] = { "Output", "Delta" };
static const char* const kDetailOptions[] = { "General", "Male Vocal", "Female Vocal", "Rap", "Backing Vocal", "Speech", "Acoustic Guitar", "Electric Guitar", "Piano/Keys", "Synth Pad", "Synth Lead", "Strings", "Brass/Wind", "Kick", "Snare", "Overheads", "Full Kit", "Percussion", "Electric Bass", "Synth/808 Bass", "Upright Bass" };
static const char* const kLearnedOptions[] = { "No", "Yes" };
static const char* const kRefFromOptions[] = { "Input 3/4", "File" };

// slider1..slider21 of assisted_limiter.jsfx, in order; 9-11, 13-16, 20 and 21 are hidden in the
// JSFX and hold what Learn and Learn Reference measured
static const DISTRHO::SliderInfo kSliders[] = {
    { "Learn", "learn", 0.0f, 1.0f, 0.0f, "", 1.0f, kLearnOptions },
    { "Source", "source", 0.0f, 4.0f, 4.0f, "", 1.0f, kSourceOptions },
    { "Target", "target", 0.0f, 6.0f, 0.0f, "", 1.0f, kTargetOptions },
    { "Amount", "amount", 0.0f, 100.0f, 100.0f, "%", 1.0f },
    { "Loudness Trim", "loudness_trim", -6.0f, 6.0f, 0.0f, "dB", 0.1f },
    { "Ceiling Trim", "ceiling_trim", -6.0f, 0.0f, 0.0f, "dB", 0.1f },
    { "Release Trim", "release_trim", -2.0f, 2.0f, 0.0f, "", 0.1f },
    { "Listen", "listen", 0.0f, 1.0f, 0.0f, "", 1.0f, kListenOptions },
    { "Learned", "learned", 0.0f, 1.0f, 0.0f, "", 1.0f, kLearnedOptions },
    { "Learned Loudness", "learned_loudness", -70.0f, 0.0f, -23.0f, "LUFS", 0.1f },
    { "Learned True Peak", "learned_true_peak", -70.0f, 12.0f, -6.0f, "dBTP", 0.1f },
    { "Auto Source", "auto_source", 0.0f, 1.0f, 0.0f, "", 1.0f, kLearnOptions },
    { "Learned Source", "learned_source", 0.0f, 4.0f, 4.0f, "", 1.0f, kSourceOptions },
    { "Learned Voiced", "learned_voiced", -1.0f, 100.0f, -1.0f, "%", 1.0f },
    { "Learned Pitch", "learned_pitch", 0.0f, 1000.0f, 0.0f, "Hz", 1.0f },
    { "Learned Pitch Low", "learned_pitch_low", 0.0f, 1000.0f, 0.0f, "Hz", 1.0f },
    { "Source Detail", "source_detail", 0.0f, 20.0f, 0.0f, "", 1.0f, kDetailOptions },
    { "Learn Reference", "learn_reference", 0.0f, 1.0f, 0.0f, "", 1.0f, kLearnOptions },
    { "Use Reference", "use_reference", 0.0f, 1.0f, 0.0f, "", 1.0f, kLearnOptions },
    { "Reference Learned", "reference_learned", 0.0f, 1.0f, 0.0f, "", 1.0f, kLearnedOptions },
    { "Reference Loudness", "reference_loudness", -70.0f, 0.0f, -14.0f, "LUFS", 0.1f },
    // 4.3, appended: where Learn Reference listens (the Reference File itself is the "referencefile"
    // state, not a parameter, like Noise Reduction's Noise File)
    { "Reference From", "reference_from", 0.0f, 1.0f, 0.0f, "", 1.0f, kRefFromOptions },
};
static constexpr uint32_t kNumSliders = sizeof(kSliders) / sizeof(kSliders[0]);

// the JSFX's double for a host float (NullSliders.hpp)
inline double sliderValue(uint32_t i, float v) noexcept { return DISTRHO::jsfxValue(kSliders[i], v); }

} // namespace nullassistedlimiter
