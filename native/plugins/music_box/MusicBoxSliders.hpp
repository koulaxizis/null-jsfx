/*
 * NULL JSFX - Music Box: the JSFX sliders, shared by the plugin and the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullSliders.hpp"
#include "NullTuning.hpp"

namespace nullmusicbox {

static const char* const kMpeOptions[] = { "Off", "On" };
static const char* const kMpeShort[] = { "OFF", "ON" };

// slider1..slider13 of music_box.jsfx, in order
static const DISTRHO::SliderInfo kSliders[] = {
    { "Decay", "decay", 25.0f, 400.0f, 100.0f, "%", 1.0f },
    { "Brightness", "brightness", 0.0f, 100.0f, 50.0f, "%", 1.0f },
    { "Body", "body", 0.0f, 100.0f, 50.0f, "%", 1.0f },
    { "Box Size", "box_size", 0.0f, 100.0f, 50.0f, "%", 1.0f },
    { "Mechanism", "mechanism", 0.0f, 100.0f, 30.0f, "%", 1.0f },
    { "Wind Down", "wind_down", 0.0f, 100.0f, 0.0f, "%", 1.0f },
    { "Velocity", "velocity", 0.0f, 100.0f, 60.0f, "%", 1.0f },
    { "Width", "width", 0.0f, 100.0f, 50.0f, "%", 1.0f },
    { "Volume", "volume", -24.0f, 12.0f, 0.0f, "dB", 0.1f },
    { "Tuning", "tuning", 0.0f, float(nulltuning::kTables - 1), 0.0f, "", 1.0f, nulltuning::kTuningOptions },
    { "Tuning Root", "tuning_root", 0.0f, 11.0f, 0.0f, "", 1.0f, nulltuning::kRootOptions },
    // 4.4: MPE (beta), off by default as before
    { "MPE", "mpe", 0.0f, 1.0f, 0.0f, "", 1.0f, kMpeOptions },
    { "MPE Bend Range", "mpe_bend_range", 0.0f, 96.0f, 48.0f, "st", 1.0f },
};
static constexpr uint32_t kNumParams = sizeof(kSliders) / sizeof(kSliders[0]);

} // namespace nullmusicbox
