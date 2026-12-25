/*
 * NULL JSFX - Visualizer: the JSFX sliders and the View the plugin shares with the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullPlugin.hpp"
#include "VisualizerDSP.hpp"

namespace nullviz {

static const char* const kSymmetryOptions[] = { "1", "2", "4", "6", "8" };
static const char* const kShapeOptions[] = { "Bloom", "Orbit", "Rings" };
static const char* const kColorOptions[] = { "Silver", "Graphite", "White", "Level" };
static const char* const kMotionOptions[] = { "Full", "Calm" };

// slider1..slider7 of visualizer.jsfx, in order
static const DISTRHO::SliderInfo kSliders[] = {
    { "React", "react", 0.0f, 100.0f, 60.0f, "%", 1.0f },
    { "Chaos", "chaos", 0.0f, 100.0f, 15.0f, "%", 1.0f },
    { "Trails", "trails", 0.0f, 100.0f, 50.0f, "%", 1.0f },
    { "Symmetry", "symmetry", 0.0f, 4.0f, 2.0f, "", 1.0f, kSymmetryOptions },
    { "Shape", "shape", 0.0f, 2.0f, 0.0f, "", 1.0f, kShapeOptions },
    { "Color", "color", 0.0f, 3.0f, 0.0f, "", 1.0f, kColorOptions },
    { "Motion", "motion", 0.0f, 1.0f, 0.0f, "", 1.0f, kMotionOptions },
};
static constexpr uint32_t kNumSliders = sizeof(kSliders) / sizeof(kSliders[0]);

// the same sliders with the interface's labels for the selectors
static const char* const kUiShape[] = { "BLOOM", "ORBIT", "RINGS" };
static const char* const kUiColor[] = { "SILVER", "GRAPHITE", "WHITE", "LEVEL" };
static const char* const kUiMotion[] = { "FULL", "CALM" };
static const DISTRHO::SliderInfo kUiSliders[] = {
    kSliders[0],
    kSliders[1],
    kSliders[2],
    kSliders[3],
    { "Shape", "shape", 0.0f, 2.0f, 0.0f, "", 1.0f, kUiShape },
    { "Color", "color", 0.0f, 3.0f, 0.0f, "", 1.0f, kUiColor },
    { "Motion", "motion", 0.0f, 1.0f, 0.0f, "", 1.0f, kUiMotion },
};

// the JSFX's double for a host float (NullSliders.hpp)
inline double sliderValue(uint32_t i, float v) noexcept { return DISTRHO::jsfxValue(kSliders[i], v); }

} // namespace nullviz

START_NAMESPACE_DISTRHO

// the plugin with its View, so the interface (direct access) can draw from the sound
class VisualizerBase : public NullMultiPlugin
{
public:
    VisualizerBase() : NullMultiPlugin(nullviz::kSliders, nullviz::kNumSliders) {}
    nullviz::View view;
};

END_NAMESPACE_DISTRHO
