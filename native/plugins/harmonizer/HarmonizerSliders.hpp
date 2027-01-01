/*
 * NULL JSFX - Harmonizer: the JSFX sliders, shared by the plugin and the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullSliders.hpp"

namespace nullharmonizer {

static const char* const kModeOptions[] = { "SEMI", "SCALE", "MIDI" };
static const char* const kModeHostOptions[] = { "Semitones", "Scale", "MIDI" };
static const char* const kKeyOptions[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
static const char* const kScaleOptions[] = { "MAJOR", "MINOR", "DORIAN", "MIXOLYD", "HARM MIN", "PENT MAJ", "PENT MIN" };
static const char* const kScaleHostOptions[] = { "Major", "Minor", "Dorian", "Mixolydian", "Harmonic Minor", "Pentatonic Major", "Pentatonic Minor" };
static const char* const kOffOn[] = { "OFF", "ON" };
static const char* const kVoicesOptions[] = { "2", "3", "4" };
static const char* const kLatencyOptions[] = { "TINY", "LOW", "NORMAL", "HIGH" };
static const char* const kLatencyHostOptions[] = { "Tiny (350 Hz+)", "Low (200 Hz+)", "Normal (120 Hz+)", "High (70 Hz+)" };
static const char* const kDromosOptions[] = { "OFF", "USAK", "HIJAZ", "HIJAZKIAR", "SABAH", "RAST", "NIKRIZ", "PIREOTIKOS", "KIOURDI", "NIAVENT", "HOUZAM", "SEGIAH" };

// slider1..slider21 of harmonizer.jsfx, in order
static const DISTRHO::SliderInfo kSliders[] = {
    { "Voice 1 Interval", "interval1", -12.0f, 12.0f, 4.0f, "st", 1.0f, nullptr, nullptr, "semitones" },
    { "Voice 2 Interval", "interval2", -12.0f, 12.0f, 7.0f, "st", 1.0f, nullptr, nullptr, "semitones" },
    { "Voice 1 Level", "level1", -48.0f, 0.0f, -6.0f, "dB", 0.5f },
    { "Voice 2 Level", "level2", -48.0f, 0.0f, -6.0f, "dB", 0.5f },
    { "Detune", "detune", 0.0f, 30.0f, 8.0f, "ct", 0.5f, nullptr, nullptr, "cents" },
    { "Delay", "delay", 0.0f, 80.0f, 15.0f, "ms", 1.0f },
    { "Spread", "spread", 0.0f, 100.0f, 70.0f, "%", 1.0f },
    { "Mix", "mix", 0.0f, 100.0f, 50.0f, "%", 1.0f },
    { "Mode", "mode", 0.0f, 2.0f, 0.0f, "", 1.0f, kModeOptions, kModeHostOptions },
    { "Key", "key", 0.0f, 11.0f, 0.0f, "", 1.0f, kKeyOptions },
    { "Scale", "scale", 0.0f, 6.0f, 0.0f, "", 1.0f, kScaleOptions, kScaleHostOptions },
    { "Formant Preserve", "formant", 0.0f, 1.0f, 0.0f, "", 1.0f, kOffOn },
    { "Voices", "voices", 0.0f, 2.0f, 0.0f, "", 1.0f, kVoicesOptions },
    { "Voice 3 Interval", "interval3", -12.0f, 12.0f, 12.0f, "st", 1.0f, nullptr, nullptr, "semitones" },
    { "Voice 4 Interval", "interval4", -12.0f, 12.0f, -12.0f, "st", 1.0f, nullptr, nullptr, "semitones" },
    { "Voice 3 Level", "level3", -48.0f, 0.0f, -6.0f, "dB", 0.5f },
    { "Voice 4 Level", "level4", -48.0f, 0.0f, -6.0f, "dB", 0.5f },
    { "Sustain Pedal", "sustain", 0.0f, 1.0f, 0.0f, "", 1.0f, kOffOn },
    { "Dromos", "dromos", 0.0f, 11.0f, 0.0f, "", 1.0f, kDromosOptions },
    { "Latency", "latency", 0.0f, 3.0f, 3.0f, "", 1.0f, kLatencyOptions, kLatencyHostOptions },
    { "Stabilizer", "stabilizer", 0.0f, 100.0f, 0.0f, "%", 1.0f },
};
static constexpr uint32_t kNumSliders = sizeof(kSliders) / sizeof(kSliders[0]);

} // namespace nullharmonizer
