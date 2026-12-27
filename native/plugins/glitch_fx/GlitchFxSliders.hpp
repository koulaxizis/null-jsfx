/*
 * NULL JSFX - Glitch FX: the JSFX sliders, shared by the plugin and the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullSliders.hpp"
#include "GlitchFxDSP.hpp"

#include <cmath>

namespace nullglitch {

static const char* const kOnOff[] = { "OFF", "ON" };
static const char* const kTriggerOptions[] = { "AUTO", "MIDI" };

// slider1..slider21 of glitch_fx.jsfx, in order
static const DISTRHO::SliderInfo kSliders[] = {
    { "Rate", "rate", 0.1f, 20.0f, 4.0f, "Hz", 0.1f },
    { "Stutter Length", "length", 1.0f, 64.0f, 8.0f, "", 1.0f, nullptr, nullptr, "1/x notes" },
    { "Stutter", "stutter", 0.0f, 1.0f, 1.0f, "", 1.0f, kOnOff },
    { "Gate Depth", "gate_depth", 0.0f, 100.0f, 30.0f, "%", 1.0f },
    { "Gate", "gate", 0.0f, 1.0f, 0.0f, "", 1.0f, kOnOff },
    { "Pitch Shift", "pitch_shift", -24.0f, 24.0f, 0.0f, "semitones", 0.1f },
    { "Pitch Shift On", "pitch", 0.0f, 1.0f, 0.0f, "", 1.0f, kOnOff },
    { "Reverse Chance", "reverse_chance", 0.0f, 100.0f, 0.0f, "%", 1.0f },
    { "Reverse", "reverse", 0.0f, 1.0f, 0.0f, "", 1.0f, kOnOff },
    { "Tape Stop Time", "tape_time", 10.0f, 1000.0f, 300.0f, "ms", 10.0f },
    { "Tape Stop", "tape_stop", 0.0f, 1.0f, 0.0f, "", 1.0f, kOnOff },
    { "Grain Size", "grain_size", 10.0f, 500.0f, 200.0f, "ms", 10.0f },
    { "Granular", "granular", 0.0f, 1.0f, 0.0f, "", 1.0f, kOnOff },
    { "Mix", "mix", 0.0f, 100.0f, 50.0f, "%", 1.0f },
    { "Trigger", "trigger", 0.0f, 1.0f, 0.0f, "", 1.0f, kTriggerOptions },
    { "Auto Pattern", "auto_pattern", 0.0f, 1.0f, 0.0f, "", 1.0f, kOnOff },
    { "Pattern Bars", "pattern_bars", 1.0f, 8.0f, 2.0f, "", 1.0f },
    { "Pattern Density", "pattern_density", 0.0f, 100.0f, 50.0f, "%", 1.0f },
    { "Pattern Seed", "pattern_seed", 1.0f, 999.0f, 1.0f, "", 1.0f },
    { "Sweep Time", "sweep_time", 50.0f, 4000.0f, 800.0f, "ms", 10.0f },
    { "Crush Bits", "crush_bits", 1.0f, 16.0f, 6.0f, "", 1.0f },
};
static constexpr uint32_t kNumSliders = sizeof(kSliders) / sizeof(kSliders[0]);

// a 0.1-step slider value as the JSFX sees it (the double nearest the decimal), not the float
inline double tenths(float v) { return std::round(double(v) * 10.0) / 10.0; }

// the parameter values as DSP settings
template <typename V>
inline Params paramsFrom(V value)
{
    Params p;
    p.rate = tenths(value(0));
    p.lengthDiv = std::round(value(1));
    p.stutter = value(2) >= 0.5f;
    p.gateDepth = std::round(value(3));
    p.gate = value(4) >= 0.5f;
    p.pitchSt = tenths(value(5));
    p.pitch = value(6) >= 0.5f;
    p.revChance = std::round(value(7));
    p.reverse = value(8) >= 0.5f;
    p.tapeMs = std::round(value(9));
    p.tape = value(10) >= 0.5f;
    p.grainMs = std::round(value(11));
    p.granular = value(12) >= 0.5f;
    p.mixPct = std::round(value(13));
    p.midi = value(14) >= 0.5f;
    p.autoPattern = value(15) >= 0.5f;
    p.patBars = std::round(value(16));
    p.patDensity = std::round(value(17));
    p.patSeed = std::round(value(18));
    p.sweepMs = std::round(value(19));
    p.crushBits = std::round(value(20));
    return p;
}

} // namespace nullglitch
