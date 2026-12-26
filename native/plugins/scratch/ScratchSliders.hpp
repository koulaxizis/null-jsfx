/*
 * NULL JSFX - Scratch: the JSFX sliders, shared by the plugin and the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullSliders.hpp"
#include "ScratchDSP.hpp"

namespace nullscratch {

static const char* const kHold[] = { "Off", "On" };
static const char* const kAction[] = { "Idle", "Backspin", "Brake" };
static const char* const kMidi[] = { "Off", "CC 1", "CC 11", "CC 74" };

// slider1..slider9 of scratch.jsfx, in order
static const DISTRHO::SliderInfo kSliders[] = {
    { "Hold", "hold", 0.0f, 1.0f, 0.0f, "", 1.0f, kHold },
    { "Position", "position", 0.0f, 100.0f, 100.0f, "%", 0.1f },
    { "Length", "length", 0.25f, 4.0f, 1.0f, "s", 0.01f },
    { "Inertia", "inertia", 1.0f, 500.0f, 40.0f, "ms", 1.0f },
    { "Action", "action", 0.0f, 2.0f, 0.0f, "", 1.0f, kAction },
    { "Spin Speed", "spin_speed", 1.0f, 8.0f, 3.0f, "x", 0.1f },
    { "Spin Time", "spin_time", 50.0f, 4000.0f, 600.0f, "ms", 10.0f },
    { "Return", "return", 10.0f, 4000.0f, 300.0f, "ms", 10.0f },
    { "MIDI", "midi", 0.0f, 3.0f, 0.0f, "", 1.0f, kMidi },
};
static constexpr uint32_t kNumSliders = sizeof(kSliders) / sizeof(kSliders[0]);

// the same sliders with the interface's labels for the selectors
static const char* const kUiHold[] = { "OFF", "ON" };
static const char* const kUiAction[] = { "IDLE", "BACKSPIN", "BRAKE" };
static const char* const kUiMidi[] = { "OFF", "CC 1", "CC 11", "CC 74" };
static const DISTRHO::SliderInfo kUiSliders[] = {
    { "Hold", "hold", 0.0f, 1.0f, 0.0f, "", 1.0f, kUiHold },
    kSliders[1],
    kSliders[2],
    kSliders[3],
    { "Action", "action", 0.0f, 2.0f, 0.0f, "", 1.0f, kUiAction },
    kSliders[5],
    kSliders[6],
    kSliders[7],
    { "MIDI", "midi", 0.0f, 3.0f, 0.0f, "", 1.0f, kUiMidi },
};

// the JSFX's double for a host float (NullSliders.hpp)
inline double sliderValue(uint32_t i, float v) noexcept { return DISTRHO::jsfxValue(kSliders[i], v); }

template <class V>
inline Params paramsFrom(V&& v)
{
    Params p;
    p.hold = v(0);
    p.position = v(1);
    p.length = v(2);
    p.inertia = v(3);
    p.spinSpeed = v(5);
    p.spinTime = v(6);
    p.ret = v(7);
    p.midi = v(8);
    return p;
}

} // namespace nullscratch
