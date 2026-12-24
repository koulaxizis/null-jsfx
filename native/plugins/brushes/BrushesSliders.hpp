/*
 * NULL JSFX - Brushes: the JSFX sliders, shared by the plugin and the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullSliders.hpp"
#include "BrushesDSP.hpp"

namespace nullbrushes {

static const char* const kDrums[] = { "Snare", "Floor Tom", "Ride", "Hi-Hat", "Frame Drum" };
static const char* const kGrooveNames[] = { "Off", "Custom", "Ballad", "Jazz Swing", "Bossa", "Waltz", "Shuffle", "Train", "Brush Pop", "Laiko Slow" };
static const char* const kGrids[] = { "1/16", "1/8 Triplets" };
static const char* const kCircles[] = { "1 Beat", "2 Beats", "1 Bar" };

// slider1..slider21 of brushes.jsfx, in order (18..21 hidden: the Custom pattern)
static const DISTRHO::SliderInfo kSliders[] = {
    { "Drum", "drum", 0.0f, 4.0f, 0.0f, "", 1.0f, kDrums },
    { "Groove", "groove", 0.0f, 9.0f, 2.0f, "", 1.0f, kGrooveNames },
    { "Grid", "grid", 0.0f, 1.0f, 0.0f, "", 1.0f, kGrids },
    { "Steps", "steps", 1.0f, 16.0f, 16.0f, "", 1.0f },
    { "Swing", "swing", 0.0f, 100.0f, 0.0f, "%", 1.0f },
    { "Humanize", "humanize", 0.0f, 100.0f, 25.0f, "%", 1.0f },
    { "Seed", "seed", 1.0f, 999.0f, 1.0f, "", 1.0f },
    { "Tap Level", "tap_level", 0.0f, 100.0f, 80.0f, "%", 1.0f },
    { "Swirl Level", "swirl_level", 0.0f, 100.0f, 70.0f, "%", 1.0f },
    { "Circle", "circle", 0.0f, 2.0f, 1.0f, "", 1.0f, kCircles },
    { "Tone", "tone", 0.0f, 100.0f, 50.0f, "%", 1.0f },
    { "Tune", "tune", -12.0f, 12.0f, 0.0f, "st", 0.1f },
    { "Decay", "decay", 0.0f, 100.0f, 50.0f, "%", 1.0f },
    { "Width", "width", 0.0f, 100.0f, 50.0f, "%", 1.0f },
    { "Room", "room", 0.0f, 100.0f, 20.0f, "%", 1.0f },
    { "Velocity", "velocity", 0.0f, 100.0f, 60.0f, "%", 1.0f },
    { "Volume", "volume", -24.0f, 12.0f, -6.0f, "dB", 0.1f },
    { "Taps A", "taps_a", 0.0f, 65535.0f, 768.0f, "", 1.0f },
    { "Taps B", "taps_b", 0.0f, 65535.0f, 4864.0f, "", 1.0f },
    { "Swirl A", "swirl_a", 0.0f, 65535.0f, 43947.0f, "", 1.0f },
    { "Swirl B", "swirl_b", 0.0f, 65535.0f, 43947.0f, "", 1.0f },
};
static constexpr uint32_t kNumParams = sizeof(kSliders) / sizeof(kSliders[0]);
static_assert(kNumParams == uint32_t(kNumSliders), "one parameter per slider");

// the same sliders with the interface's labels for the selectors
static const char* const kUiDrums[] = { "SNARE", "FLOOR TOM", "RIDE", "HI-HAT", "FRAME DRUM" };
static const char* const kUiGrooves[] = { "OFF", "CUSTOM", "BALLAD", "JAZZ SWING", "BOSSA", "WALTZ", "SHUFFLE", "TRAIN", "BRUSH POP", "LAIKO SLOW" };
static const char* const kUiGrids[] = { "1/16", "1/8 TRIPLETS" };
static const char* const kUiCircles[] = { "1 BEAT", "2 BEATS", "1 BAR" };
static const DISTRHO::SliderInfo kUiSliders[] = {
    { "Drum", "drum", 0.0f, 4.0f, 0.0f, "", 1.0f, kUiDrums },
    { "Groove", "groove", 0.0f, 9.0f, 2.0f, "", 1.0f, kUiGrooves },
    { "Grid", "grid", 0.0f, 1.0f, 0.0f, "", 1.0f, kUiGrids },
    kSliders[3], kSliders[4], kSliders[5], kSliders[6], kSliders[7], kSliders[8],
    { "Circle", "circle", 0.0f, 2.0f, 1.0f, "", 1.0f, kUiCircles },
    kSliders[10], kSliders[11], kSliders[12], kSliders[13], kSliders[14], kSliders[15], kSliders[16],
    kSliders[17], kSliders[18], kSliders[19], kSliders[20],
};

// the JSFX's double for a host float (NullSliders.hpp)
inline double sliderValue(uint32_t i, float v) noexcept { return DISTRHO::jsfxValue(kSliders[i], v); }

} // namespace nullbrushes
