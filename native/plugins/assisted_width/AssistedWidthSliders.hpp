/*
 * NULL JSFX - Assisted Width: the JSFX sliders, shared by the plugin and the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullSliders.hpp"

namespace nullassistedwidth {

static const char* const kLearnOptions[] = { "Off", "On" };
static const char* const kSourceOptions[] = { "Vocal", "Drums", "Bass", "Instrument", "Mix" };
static const char* const kTargetOptions[] = { "Natural", "Warm", "Bright", "Punchy", "Radio", "Podcast", "Lo-Fi" };
static const char* const kListenOptions[] = { "Off", "Side" };
static const char* const kExtraTargetOptions[] = { "Off", "Airy", "Vintage", "Modern", "Dark", "Audiobook", "Broadcast", "Streaming" };
static const char* const kDetailOptions[] = { "General", "Male Vocal", "Female Vocal", "Rap", "Backing Vocal", "Speech", "Acoustic Guitar", "Electric Guitar", "Piano/Keys", "Synth Pad", "Synth Lead", "Strings", "Brass/Wind", "Kick", "Snare", "Overheads", "Full Kit", "Percussion", "Electric Bass", "Synth/808 Bass", "Upright Bass" };
static const char* const kLearnedOptions[] = { "No", "Yes" };
static const char* const kRefFromOptions[] = { "Input 3/4", "File" };

// slider1..slider25 of assisted_width.jsfx, in order; 9-13, 15-18, 23-25 are hidden in the JSFX
// and hold what Learn and Learn Reference measured
static const DISTRHO::SliderInfo kSliders[] = {
    { "Learn", "learn", 0.0f, 1.0f, 0.0f, "", 1.0f, kLearnOptions },
    { "Source", "source", 0.0f, 4.0f, 4.0f, "", 1.0f, kSourceOptions },
    { "Target", "target", 0.0f, 6.0f, 0.0f, "", 1.0f, kTargetOptions },
    { "Amount", "amount", 0.0f, 150.0f, 100.0f, "%", 1.0f },
    { "Width Trim", "width_trim", -6.0f, 6.0f, 0.0f, "dB", 0.1f },
    { "Mono Trim", "mono_trim", -2.0f, 2.0f, 0.0f, "oct", 0.1f },
    { "Listen", "listen", 0.0f, 1.0f, 0.0f, "", 1.0f, kListenOptions },
    { "Output", "output", -12.0f, 12.0f, 0.0f, "dB", 0.1f },
    { "Learned", "learned", 0.0f, 1.0f, 0.0f, "", 1.0f, kLearnedOptions },
    { "Learned Low", "learned_low", -60.0f, 12.0f, -20.0f, "dB", 0.1f },
    { "Learned Mid", "learned_mid", -60.0f, 12.0f, -12.0f, "dB", 0.1f },
    { "Learned High", "learned_high", -60.0f, 12.0f, -9.0f, "dB", 0.1f },
    { "Learned Correlation", "learned_correlation", -1.0f, 1.0f, 0.7f, "", 0.01f },
    { "Auto Source", "auto_source", 0.0f, 1.0f, 0.0f, "", 1.0f, kLearnOptions },
    { "Learned Source", "learned_source", 0.0f, 4.0f, 4.0f, "", 1.0f, kSourceOptions },
    { "Learned Voiced", "learned_voiced", -1.0f, 100.0f, -1.0f, "%", 1.0f },
    { "Learned Pitch", "learned_pitch", 0.0f, 1000.0f, 0.0f, "Hz", 1.0f },
    { "Learned Pitch Low", "learned_pitch_low", 0.0f, 1000.0f, 0.0f, "Hz", 1.0f },
    { "Extra Target", "extra_target", 0.0f, 7.0f, 0.0f, "", 1.0f, kExtraTargetOptions },
    { "Source Detail", "source_detail", 0.0f, 20.0f, 0.0f, "", 1.0f, kDetailOptions },
    { "Learn Reference", "learn_reference", 0.0f, 1.0f, 0.0f, "", 1.0f, kLearnOptions },
    { "Use Reference", "use_reference", 0.0f, 1.0f, 0.0f, "", 1.0f, kLearnOptions },
    { "Reference Learned", "reference_learned", 0.0f, 1.0f, 0.0f, "", 1.0f, kLearnedOptions },
    { "Reference Mid", "reference_mid", -60.0f, 12.0f, -9.0f, "dB", 0.1f },
    { "Reference High", "reference_high", -60.0f, 12.0f, -6.0f, "dB", 0.1f },
    // 4.3, appended: where Learn Reference listens (the Reference File itself is the "referencefile"
    // state, not a parameter, like Noise Reduction's Noise File)
    { "Reference From", "reference_from", 0.0f, 1.0f, 0.0f, "", 1.0f, kRefFromOptions },
};
static constexpr uint32_t kNumSliders = sizeof(kSliders) / sizeof(kSliders[0]);

// the JSFX's double for a host float (NullSliders.hpp)
inline double sliderValue(uint32_t i, float v) noexcept { return DISTRHO::jsfxValue(kSliders[i], v); }

} // namespace nullassistedwidth
