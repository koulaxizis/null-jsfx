/*
 * NULL JSFX - Looper: the JSFX sliders, shared by the plugin, the interface and the Rack module
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullSliders.hpp"

namespace nulllooper {

static const char* const kModeOptions[] = { "Stop", "Record", "Overdub", "Play", "Clear" };
static const char* const kLengthOptions[] = { "Free", "1 Bar", "2 Bars", "4 Bars", "8 Bars" };
static const char* const kOnOff[] = { "Off", "On" };
static const char* const kSpeedOptions[] = { "Half", "Normal", "Double" };

// slider1..slider9 of looper.jsfx, in order
static const DISTRHO::SliderInfo kSliders[] = {
    { "Mode", "mode", 0.0f, 4.0f, 0.0f, "", 1.0f, kModeOptions },
    { "Length", "length", 0.0f, 4.0f, 0.0f, "", 1.0f, kLengthOptions },
    { "Feedback", "feedback", 0.0f, 100.0f, 100.0f, "%", 1.0f },
    { "Loop Level", "loop_level", -40.0f, 6.0f, 0.0f, "dB", 0.1f },
    { "Dry Level", "dry_level", -60.0f, 0.0f, 0.0f, "dB", 0.1f },
    { "Reverse", "reverse", 0.0f, 1.0f, 0.0f, "", 1.0f, kOnOff },
    { "Speed", "speed", 0.0f, 2.0f, 1.0f, "", 1.0f, kSpeedOptions },
    { "Fade", "fade", 0.0f, 50.0f, 5.0f, "ms", 1.0f },
    { "MIDI Control", "midi_control", 0.0f, 1.0f, 0.0f, "", 1.0f, kOnOff },
};
static constexpr uint32_t kNumSliders = sizeof(kSliders) / sizeof(kSliders[0]);

// the same sliders with the interface's labels for the selectors
static const char* const kUiMode[] = { "STOP", "RECORD", "OVERDUB", "PLAY", "CLEAR" };
static const char* const kUiLength[] = { "FREE", "1 BAR", "2 BARS", "4 BARS", "8 BARS" };
static const char* const kUiOnOff[] = { "OFF", "ON" };
static const char* const kUiSpeed[] = { "HALF", "NORMAL", "DOUBLE" };
static const DISTRHO::SliderInfo kUiSliders[] = {
    { "Mode", "mode", 0.0f, 4.0f, 0.0f, "", 1.0f, kUiMode },
    { "Length", "length", 0.0f, 4.0f, 0.0f, "", 1.0f, kUiLength },
    kSliders[2],
    kSliders[3],
    kSliders[4],
    { "Reverse", "reverse", 0.0f, 1.0f, 0.0f, "", 1.0f, kUiOnOff },
    { "Speed", "speed", 0.0f, 2.0f, 1.0f, "", 1.0f, kUiSpeed },
    kSliders[7],
    { "MIDI Control", "midi_control", 0.0f, 1.0f, 0.0f, "", 1.0f, kUiOnOff },
};

} // namespace nulllooper
