/*
 * NULL JSFX - Violin: the JSFX sliders, shared by the plugin and the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullSliders.hpp"
#include "NullTuning.hpp"

namespace nullviolin {

static const char* const kOnOptions[] = { "Off", "On" };
static const char* const kOnShort[] = { "OFF", "ON" };
static const char* const kGlideOptions[] = { "Fixed", "Velocity", "CC 5" };
static const char* const kGlideShort[] = { "FIXED", "VELOCITY", "CC 5" };
static const char* const kOrnOptions[] = { "Off", "Grace Above", "Grace Below", "Mordent", "Trill", "Turn", "Kick", "Fall" };
static const char* const kOrnShort[] = { "OFF", "GRACE UP", "GRACE DOWN", "MORDENT", "TRILL", "TURN", "KICK", "FALL" };
static const char* const kStepOptions[] = { "Semitone", "Tone", "Minor Third" };
static const char* const kStepShort[] = { "SEMITONE", "TONE", "MIN 3RD" };
static const char* const kSourceOptions[] = { "Velocity", "Mod Wheel", "Breath CC 2", "Aftertouch", "Expression CC 11" };
static const char* const kSourceShort[] = { "VELOCITY", "MOD WHEEL", "BREATH CC", "AFTERTOUCH", "EXPRESSION" };

// slider1..slider23 of violin.jsfx, in order
static const DISTRHO::SliderInfo kSliders[] = {
    { "Bow Source", "bow_source", 0.0f, 4.0f, 0.0f, "", 1.0f, kSourceOptions },
    { "Bow Speed", "bow_speed", 0.0f, 100.0f, 85.0f, "%", 1.0f },
    { "Bow Pressure", "bow_pressure", 0.0f, 100.0f, 50.0f, "%", 1.0f },
    { "Bow Position", "bow_position", 8.0f, 40.0f, 13.0f, "%", 1.0f },
    { "Body", "body", 0.0f, 100.0f, 60.0f, "%", 1.0f },
    { "Tone", "tone", 0.0f, 100.0f, 85.0f, "%", 1.0f },
    { "Vibrato", "vibrato", 0.0f, 100.0f, 35.0f, "%", 1.0f },
    { "Vibrato Rate", "vibrato_rate", 3.0f, 8.0f, 5.5f, "Hz", 0.1f },
    { "Vibrato Delay", "vibrato_delay", 0.0f, 2000.0f, 300.0f, "ms", 1.0f },
    { "Attack", "attack", 1.0f, 1000.0f, 60.0f, "ms", 1.0f },
    { "Release", "release", 5.0f, 2000.0f, 150.0f, "ms", 1.0f },
    { "Glide", "glide", 0.0f, 500.0f, 30.0f, "ms", 1.0f },
    { "Volume", "volume", -24.0f, 12.0f, 0.0f, "dB", 0.1f },
    { "Tuning", "tuning", 0.0f, float(nulltuning::kTables - 1), 0.0f, "", 1.0f, nulltuning::kTuningOptions },
    { "Tuning Root", "tuning_root", 0.0f, 11.0f, 0.0f, "", 1.0f, nulltuning::kRootOptions },
    { "MPE", "mpe", 0.0f, 1.0f, 0.0f, "", 1.0f, kOnOptions },
    { "MPE Bend Range", "mpe_bend_range", 0.0f, 96.0f, 48.0f, "st", 1.0f },
    { "Bend Range", "bend_range", 0.0f, 24.0f, 2.0f, "st", 1.0f },
    { "Glide Source", "glide_source", 0.0f, 2.0f, 0.0f, "", 1.0f, kGlideOptions },
    { "Ornament", "ornament", 0.0f, 7.0f, 0.0f, "", 1.0f, kOrnOptions },
    { "Ornament Keys", "ornament_keys", 0.0f, 1.0f, 0.0f, "", 1.0f, kOnOptions },
    { "Ornament Step", "ornament_step", 0.0f, 2.0f, 1.0f, "", 1.0f, kStepOptions },
    { "Ornament Speed", "ornament_speed", 20.0f, 150.0f, 60.0f, "ms", 1.0f },
};
static constexpr uint32_t kNumParams = sizeof(kSliders) / sizeof(kSliders[0]);

} // namespace nullviolin
