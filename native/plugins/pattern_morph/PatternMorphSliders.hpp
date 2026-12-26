/*
 * NULL JSFX - Pattern Morph: the JSFX sliders, and the plugin base the interface reads (direct
 * access)
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullPlugin.hpp"
#include "PatternMorphDSP.hpp"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace nullpm {

static const char* const kCapture[] = { "Off", "A", "B", "Built-in" };
static const char* const kRate[] = { "1/4", "1/8", "1/16", "1/32", "1/8T", "1/16T" };
static const char* const kThru[] = { "Off", "On" };
static const char* const kRun[] = { "Transport", "Always" };

// slider1..slider8 of pattern_morph.jsfx, in order
static const DISTRHO::SliderInfo kSliders[] = {
    { "Morph", "morph", 0.0f, 100.0f, 0.0f, "%", 1.0f },
    { "Seed", "seed", 1.0f, 999.0f, 1.0f, "", 1.0f },
    { "Capture", "capture", 0.0f, 3.0f, 0.0f, "", 1.0f, kCapture },
    { "Length", "length", 1.0f, 32.0f, 16.0f, "steps", 1.0f },
    { "Rate", "rate", 0.0f, 5.0f, 2.0f, "", 1.0f, kRate },
    { "Gate", "gate", 5.0f, 95.0f, 50.0f, "%", 1.0f },
    { "Thru", "thru", 0.0f, 1.0f, 0.0f, "", 1.0f, kThru },
    { "Run", "run", 0.0f, 1.0f, 0.0f, "", 1.0f, kRun },
};
static constexpr uint32_t kNumSliders = sizeof(kSliders) / sizeof(kSliders[0]);
static constexpr uint32_t kCaptureParam = 2;

// the same sliders with the interface's labels for the selectors
static const char* const kUiCapture[] = { "OFF", "A", "B", "BUILT-IN" };
static const char* const kUiThru[] = { "OFF", "ON" };
static const char* const kUiRun[] = { "TRANSPORT", "ALWAYS" };
static const DISTRHO::SliderInfo kUiSliders[] = {
    kSliders[0],
    kSliders[1],
    { "Capture", "capture", 0.0f, 3.0f, 0.0f, "", 1.0f, kUiCapture },
    kSliders[3],
    kSliders[4],
    kSliders[5],
    { "Thru", "thru", 0.0f, 1.0f, 0.0f, "", 1.0f, kUiThru },
    { "Run", "run", 0.0f, 1.0f, 0.0f, "", 1.0f, kUiRun },
};

inline double sliderValue(uint32_t i, float v) noexcept { return DISTRHO::jsfxValue(kSliders[i], v); }

template <class V>
inline Params paramsFrom(V&& v)
{
    Params p;
    p.morph = v(0);
    p.seed = v(1);
    p.capture = v(2);
    p.steps = v(3);
    p.rate = v(4);
    p.gate = v(5);
    p.thru = v(6);
    p.run = v(7);
    return p;
}

// the "patterns" state: "1" (the version) and the 576 values of A and B, as whole numbers
inline std::string encode(const double* v)
{
    std::string s = "1";
    char buf[24];
    for (int i = 0; i < kStateSize; ++i)
    {
        std::snprintf(buf, sizeof(buf), " %.0f", v[i]);
        s += buf;
    }
    return s;
}

// false (nothing changes) for an empty or damaged string, or one of another version
inline bool decode(const char* s, double* v)
{
    if (!s)
        return false;
    char* end = nullptr;
    const double ver = std::strtod(s, &end);
    if (end == s || ver != 1)
        return false;
    const char* p = end;
    for (int i = 0; i < kStateSize; ++i)
    {
        const double x = std::strtod(p, &end);
        if (end == p || !(x >= 0) || x > 262143)
            return false;
        v[i] = x;
        p = end;
    }
    // every step's count 0..8
    for (int k = 0; k < 2 * kSteps; ++k)
        if (v[k * kStepSize] > 8 || v[k * kStepSize] != std::floor(v[k * kStepSize]))
            return false;
    return true;
}

} // namespace nullpm

START_NAMESPACE_DISTRHO

// NullMultiPlugin plus what the display shows: the notes per step of A, B and the pattern being
// captured, the step that plays, the capture's state; and the count of finished captures
class PatternMorphPluginBase : public NullMultiPlugin
{
public:
    PatternMorphPluginBase()
        : NullMultiPlugin(nullpm::kSliders, nullpm::kNumSliders, 1) {}

    float counts[3][nullpm::kSteps] = {};
    std::atomic<int> curStep { -1 }, capState { 0 }, capTarget { 1 }, capStep { 0 };
    std::atomic<bool> running { false };
    std::atomic<uint32_t> done { 0 };
};

END_NAMESPACE_DISTRHO
