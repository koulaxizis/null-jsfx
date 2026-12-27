/*
 * NULL JSFX - Master EQ: the JSFX sliders, shared by the plugin and the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullSliders.hpp"

namespace nullmeq {

static const char* const kTypeOptions[] = { "OFF", "BELL", "LO SHELF", "HI SHELF", "LOW CUT", "HIGH CUT", "NOTCH", "BAND" };
static const char* const kTypeHostOptions[] = { "Off", "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch", "Band Pass" };
static const char* const kSlopeOptions[] = { "6 dB", "12 dB", "18 dB", "24 dB", "36 dB", "48 dB", "72 dB", "96 dB" };
static const char* const kSlopeHostOptions[] = { "6 dB/oct", "12 dB/oct", "18 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct", "72 dB/oct", "96 dB/oct" };
static const char* const kChannelOptions[] = { "STEREO", "MID", "SIDE", "LEFT", "RIGHT" };
static const char* const kOffOnOptions[] = { "OFF", "ON" };
static const char* const kPhaseOptions[] = { "ZERO LAT", "LINEAR" };
static const char* const kPhaseHostOptions[] = { "Zero Latency", "Linear Phase" };

#define NULL_MEQ_BAND(n, type, freq)                                                       \
    { "Band " n " Type", "band" n "_type", 0.0f, 7.0f, type, "", 1.0f, kTypeOptions, kTypeHostOptions },        \
    { "Band " n " Freq", "band" n "_freq", 10.0f, 30000.0f, freq, "Hz", 1.0f },               \
    { "Band " n " Gain", "band" n "_gain", -30.0f, 30.0f, 0.0f, "dB", 0.1f },                 \
    { "Band " n " Q", "band" n "_q", 0.1f, 18.0f, 0.71f, "", 0.01f },                         \
    { "Band " n " Channels", "band" n "_channels", 0.0f, 4.0f, 0.0f, "", 1.0f, kChannelOptions }

// slider1..slider24 of master_eq.jsfx, in order: five per band, then Cut Slope, Output, Auto
// Gain, Phase (Freq and Q are log-shaped in the JSFX)
static const DISTRHO::SliderInfo kSliders[] = {
    NULL_MEQ_BAND("1", 4.0f, 25.0f),
    NULL_MEQ_BAND("2", 2.0f, 100.0f),
    NULL_MEQ_BAND("3", 1.0f, 2500.0f),
    NULL_MEQ_BAND("4", 3.0f, 10000.0f),
    { "Cut Slope", "cut_slope", 0.0f, 7.0f, 3.0f, "", 1.0f, kSlopeOptions, kSlopeHostOptions },
    { "Output", "output", -24.0f, 24.0f, 0.0f, "dB", 0.1f },
    { "Auto Gain", "auto_gain", 0.0f, 1.0f, 0.0f, "", 1.0f, kOffOnOptions },
    { "Phase", "phase", 0.0f, 1.0f, 1.0f, "", 1.0f, kPhaseOptions, kPhaseHostOptions },
};
static constexpr uint32_t kNumSliders = sizeof(kSliders) / sizeof(kSliders[0]);
static_assert(kNumSliders == 24, "24 sliders");

#undef NULL_MEQ_BAND

static constexpr int kBands = 4;
static constexpr uint32_t kSlope = 20, kOutput = 21, kAutoGain = 22, kPhase = 23;

// the JSFX's double for a host float (NullSliders.hpp)
inline double sliderValue(uint32_t i, float v) noexcept { return DISTRHO::jsfxValue(kSliders[i], v); }

} // namespace nullmeq
