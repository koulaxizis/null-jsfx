/*
 * NULL JSFX - Sample Keys: the JSFX sliders, shared by the plugin and the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * slider1..slider12 of sample_keys.jsfx, in order: Instrument (an enum of 32 fixed slots, so a
 * preset can choose an instrument), Volume, Velocity, Transpose, Fine, Attack, Release,
 * Sustain Pedal, Width, Expression, Mod Wheel, Source. slider13, Set File (a file slider), is
 * not a parameter: the plugin's "setfile" state is the set's map (a path).
 * slider14..slider15 (Tuning, Tuning Root, 4.4) follow as parameters 12 and 13.
 */

#pragma once

#include "NullSliders.hpp"
#include "NullTuning.hpp"

namespace nullsk {

static const char* const kMpeOptions[] = { "Off", "On" };
static const char* const kMpeShort[] = { "OFF", "ON" };

static const char* const kSetOptions[] = {
    "Concert Grand", "Salamander Grand", "Upright Piano", "Scary Piano", "Green Guitar", "Pizz Bass", "Vibraphone", "Marimba",
    "Strings", "French Horn", "Flute", "Sax", "Electric Bass", "Electric Guitar", "Organ", "Voice Ah",
    "User 1", "User 2", "User 3", "User 4", "User 5", "User 6", "User 7", "User 8",
    "User 9", "User 10", "User 11", "User 12", "User 13", "User 14", "User 15", "User 16" };
static const char* const kSetShort[] = {
    "CONCERT GRAND", "SALAMANDER GRAND", "UPRIGHT PIANO", "SCARY PIANO", "GREEN GUITAR", "PIZZ BASS", "VIBRAPHONE", "MARIMBA",
    "STRINGS", "FRENCH HORN", "FLUTE", "SAX", "ELECTRIC BASS", "ELECTRIC GUITAR", "ORGAN", "VOICE AH",
    "USER 1", "USER 2", "USER 3", "USER 4", "USER 5", "USER 6", "USER 7", "USER 8",
    "USER 9", "USER 10", "USER 11", "USER 12", "USER 13", "USER 14", "USER 15", "USER 16" };
// the instrument files in the null_jsfx_keys folder: <name>.flac (the notes) and <name>.txt (the
// map), the same names as the JSFX's filename: lines
static const char* const kSetFiles[] = {
    "concert-grand", "salamander-grand", "upright-piano", "scary-piano", "green-guitar", "pizz-bass", "vibraphone", "marimba",
    "strings", "french-horn", "flute", "sax", "electric-bass", "electric-guitar", "organ", "voice-ah",
    "user-01", "user-02", "user-03", "user-04", "user-05", "user-06", "user-07", "user-08",
    "user-09", "user-10", "user-11", "user-12", "user-13", "user-14", "user-15", "user-16" };
static constexpr int kSets = 32;

static const char* const kPedalOptions[] = { "On", "Off" };
static const char* const kPedalShort[] = { "ON", "OFF" };
static const char* const kExprOptions[] = { "Off", "CC 11" };
static const char* const kExprShort[] = { "OFF", "CC 11" };
static const char* const kWheelOptions[] = { "Off", "Dynamics" };
static const char* const kWheelShort[] = { "OFF", "DYNAMICS" };
static const char* const kSourceOptions[] = { "Instrument", "Set File" };
static const char* const kSourceShort[] = { "INSTRUMENT", "SET FILE" };

static const DISTRHO::SliderInfo kSliders[] = {
    { "Instrument", "instrument", 0.0f, 31.0f, 0.0f, "", 1.0f, kSetOptions },
    { "Volume", "volume", -24.0f, 12.0f, -6.0f, "dB", 0.1f },
    { "Velocity", "velocity", 0.0f, 100.0f, 70.0f, "%", 1.0f },
    { "Transpose", "transpose", -24.0f, 24.0f, 0.0f, "st", 1.0f },
    { "Fine", "fine", -100.0f, 100.0f, 0.0f, "cents", 1.0f },
    { "Attack", "attack", 0.0f, 500.0f, 0.0f, "ms", 1.0f },
    { "Release", "release", 10.0f, 5000.0f, 300.0f, "ms", 1.0f },
    { "Sustain Pedal", "sustain_pedal", 0.0f, 1.0f, 0.0f, "", 1.0f, kPedalOptions },
    { "Width", "width", 0.0f, 150.0f, 100.0f, "%", 1.0f },
    { "Expression", "expression", 0.0f, 1.0f, 1.0f, "", 1.0f, kExprOptions },
    { "Mod Wheel", "mod_wheel", 0.0f, 1.0f, 0.0f, "", 1.0f, kWheelOptions },
    // 4.3: appended (R11), Instrument by default as before
    { "Source", "source", 0.0f, 1.0f, 0.0f, "", 1.0f, kSourceOptions },
    { "Tuning", "tuning", 0.0f, float(nulltuning::kTables - 1), 0.0f, "", 1.0f, nulltuning::kTuningOptions },
    { "Tuning Root", "tuning_root", 0.0f, 11.0f, 0.0f, "", 1.0f, nulltuning::kRootOptions },
    // 4.4: MPE (beta), off by default as before
    { "MPE", "mpe", 0.0f, 1.0f, 0.0f, "", 1.0f, kMpeOptions },
    { "MPE Bend Range", "mpe_bend_range", 0.0f, 96.0f, 48.0f, "st", 1.0f },
};
static constexpr uint32_t kNumParams = sizeof(kSliders) / sizeof(kSliders[0]);
static_assert(kNumParams == 16, "slider1..slider12, slider14..slider17");
// the set chosen on Set File, as the DSP's set number (the JSFX's k 32)
static constexpr int kSetFile = 32;

} // namespace nullsk
