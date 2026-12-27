/*
 * NULL JSFX - Pitch Correction: the JSFX sliders, shared by the plugin and the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullSliders.hpp"

#include <cmath>

namespace nullpitchcorrection {

static const char* const kKeyOptions[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
static const char* const kScaleOptions[] = { "CHROM", "MAJOR", "MINOR", "HARM MIN", "PENTA MAJ",
                                             "PENTA MIN", "BLUES", "DORIAN", "MIXOLYD" };
static const char* const kScaleHostOptions[] = { "Chromatic", "Major", "Minor", "Harmonic Minor", "Pentatonic Major", "Pentatonic Minor", "Blues", "Dorian", "Mixolydian" };
static const char* const kTargetOptions[] = { "SCALE", "MIDI" };
static const char* const kNoNoteOptions[] = { "SCALE", "DRY" };
static const char* const kDromosOptions[] = { "OFF", "USAK", "HIJAZ", "HIJAZKIAR", "SABAH", "RAST", "NIKRIZ", "PIREOTIKOS", "KIOURDI", "NIAVENT", "HOUZAM", "SEGIAH" };

// slider1..slider12 of pitch_correction.jsfx, in order
static const DISTRHO::SliderInfo kSliders[] = {
    { "Key", "key", 0.0f, 11.0f, 0.0f, "", 1.0f, kKeyOptions },
    { "Scale", "scale", 0.0f, 8.0f, 0.0f, "", 1.0f, kScaleOptions, kScaleHostOptions },
    { "Retune Speed", "retune", 0.0f, 400.0f, 20.0f, "ms", 1.0f },
    { "Humanize", "humanize", 0.0f, 100.0f, 20.0f, "%", 1.0f },
    { "Transpose", "transpose", -12.0f, 12.0f, 0.0f, "st", 1.0f, nullptr, nullptr, "semitones" },
    { "Sensitivity", "sensitivity", 0.0f, 100.0f, 50.0f, "%", 1.0f },
    { "Mix", "mix", 0.0f, 100.0f, 100.0f, "%", 1.0f },
    { "Target", "target", 0.0f, 1.0f, 0.0f, "", 1.0f, kTargetOptions },
    { "Vibrato Rate", "vibrato_rate", 0.0f, 10.0f, 5.0f, "Hz", 0.1f },
    { "Vibrato Depth", "vibrato_depth", 0.0f, 100.0f, 0.0f, "ct", 1.0f, nullptr, nullptr, "cents" },
    { "Dromos", "dromos", 0.0f, 11.0f, 0.0f, "", 1.0f, kDromosOptions },
    { "No Note", "no_note", 0.0f, 1.0f, 0.0f, "", 1.0f, kNoNoteOptions },
};
static constexpr uint32_t kNumSliders = sizeof(kSliders) / sizeof(kSliders[0]);

// pitch classes of each Scale above the Key, bit n = n semitones (the JSFX's smask)
// then the eleven dromoi (4.5): Dromos, when not Off, stands in for Scale as index 8 + Dromos
static constexpr int kScaleMasks[] = { 4095, 2741, 1453, 2477, 661, 1193, 1257, 1709, 1717,
                                       1451, 1459, 2483, 1437, 1717, 1741, 2515, 1707, 2509, 2745, 2489 };

// the scale index setParams takes: Scale (0..8), or 8 + Dromos (9..19) when Dromos is not Off
inline int scaleIndex(double scale, double dromos)
{
    const int d = int(std::floor(dromos + 0.5));
    return d >= 1 ? 8 + d : int(std::lround(scale));
}

} // namespace nullpitchcorrection
