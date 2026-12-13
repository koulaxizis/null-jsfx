/*
 * NULL JSFX - Assisted Saturation: the JSFX sliders, shared by the plugin and the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullSliders.hpp"

namespace nullassistedsaturation {

static const char* const kLearnOptions[] = { "Off", "On" };
static const char* const kSourceOptions[] = { "Vocal", "Drums", "Bass", "Instrument", "Mix" };
static const char* const kTargetOptions[] = { "Natural", "Warm", "Bright", "Punchy", "Radio", "Podcast", "Lo-Fi" };
static const char* const kListenOptions[] = { "Output", "Harmonics" };
static const char* const kExtraTargetOptions[] = { "Off", "Airy", "Vintage", "Modern", "Dark", "Audiobook", "Broadcast", "Streaming" };
static const char* const kDetailOptions[] = { "General", "Male Vocal", "Female Vocal", "Rap", "Backing Vocal", "Speech", "Acoustic Guitar", "Electric Guitar", "Piano/Keys", "Synth Pad", "Synth Lead", "Strings", "Brass/Wind", "Kick", "Snare", "Overheads", "Full Kit", "Percussion", "Electric Bass", "Synth/808 Bass", "Upright Bass" };
static const char* const kLearnedOptions[] = { "No", "Yes" };

// slider1..slider20 of assisted_saturation.jsfx, in order; 10-13 and 15-18 are hidden in the
// JSFX and hold what Learn measured
static const DISTRHO::SliderInfo kSliders[] = {
    { "Learn", "learn", 0.0f, 1.0f, 0.0f, "", 1.0f, kLearnOptions },
    { "Source", "source", 0.0f, 4.0f, 4.0f, "", 1.0f, kSourceOptions },
    { "Target", "target", 0.0f, 6.0f, 0.0f, "", 1.0f, kTargetOptions },
    { "Amount", "amount", 0.0f, 150.0f, 100.0f, "%", 1.0f },
    { "Drive Trim", "drive_trim", -12.0f, 12.0f, 0.0f, "dB", 0.1f },
    { "Tone Trim", "tone_trim", -6.0f, 6.0f, 0.0f, "dB", 0.1f },
    { "Mix Trim", "mix_trim", -50.0f, 50.0f, 0.0f, "%", 1.0f },
    { "Listen", "listen", 0.0f, 1.0f, 0.0f, "", 1.0f, kListenOptions },
    { "Output", "output", -12.0f, 12.0f, 0.0f, "dB", 0.1f },
    { "Learned", "learned", 0.0f, 1.0f, 0.0f, "", 1.0f, kLearnedOptions },
    { "Learned Level", "learned_level", -60.0f, 0.0f, -18.0f, "dB", 0.1f },
    { "Learned Crest", "learned_crest", 0.0f, 30.0f, 12.0f, "dB", 0.1f },
    { "Learned Brightness", "learned_brightness", -60.0f, 0.0f, -20.0f, "dB", 0.1f },
    { "Auto Source", "auto_source", 0.0f, 1.0f, 0.0f, "", 1.0f, kLearnOptions },
    { "Learned Source", "learned_source", 0.0f, 4.0f, 4.0f, "", 1.0f, kSourceOptions },
    { "Learned Voiced", "learned_voiced", -1.0f, 100.0f, -1.0f, "%", 1.0f },
    { "Learned Pitch", "learned_pitch", 0.0f, 1000.0f, 0.0f, "Hz", 1.0f },
    { "Learned Pitch Low", "learned_pitch_low", 0.0f, 1000.0f, 0.0f, "Hz", 1.0f },
    { "Extra Target", "extra_target", 0.0f, 7.0f, 0.0f, "", 1.0f, kExtraTargetOptions },
    { "Source Detail", "source_detail", 0.0f, 20.0f, 0.0f, "", 1.0f, kDetailOptions },
};
static constexpr uint32_t kNumSliders = sizeof(kSliders) / sizeof(kSliders[0]);

// the JSFX's double for a host float (NullSliders.hpp)
inline double sliderValue(uint32_t i, float v) noexcept { return DISTRHO::jsfxValue(kSliders[i], v); }

} // namespace nullassistedsaturation
