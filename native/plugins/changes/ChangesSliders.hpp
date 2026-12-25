/*
 * NULL JSFX - Changes: the JSFX sliders, shared by the plugin and the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullSliders.hpp"

namespace nullchanges {

static const char* const kKeyOptions[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
static const char* const kMoodOptions[] = { "Major", "Minor" };
static const char* const kProgOptions[] = { "Generate", "Pop", "Neo-Soul", "ii-V-I", "Turnaround", "Minor", "Andalusian",
                                            "Epic", "Hijaz", "Usak" };
static const char* const kModalOptions[] = { "Functional", "Open", "Planing" };
static const char* const kExtOptions[] = { "Triad", "7th", "9th", "Rich" };
static const char* const kVoicingOptions[] = { "Close", "Drop 2", "Shell", "Rootless", "Spread" };
static const char* const kDirOptions[] = { "Up", "Down" };
static const char* const kBassOptions[] = { "Off", "Root", "Low" };
static const char* const kRuleOptions[] = { "Chord Tones", "Guide Tones", "Penta", "Blues", "Mode", "Upper Triad", "Bebop",
                                            "Next Chord", "Tension", "Diminished", "Whole Tone", "Dromos" };
static const char* const kDromosOptions[] = { "Usak", "Hijaz", "Hijazkiar", "Sabah", "Rast", "Nikriz", "Pireotikos", "Kiourdi",
                                              "Niavent", "Houzam", "Segiah" };
static const char* const kOffOnOptions[] = { "Off", "On" };
static const char* const kBrightOptions[] = { "Off", "Key Position", "Mod Wheel" };

// slider1..slider26 of changes.jsfx, in order
static const DISTRHO::SliderInfo kSliders[] = {
    { "Key", "key", 0.0f, 11.0f, 0.0f, "", 1.0f, kKeyOptions },
    { "Mood", "mood", 0.0f, 1.0f, 0.0f, "", 1.0f, kMoodOptions },
    { "Progression", "progression", 0.0f, 9.0f, 0.0f, "", 1.0f, kProgOptions },
    { "Seed", "seed", 1.0f, 999.0f, 1.0f, "", 1.0f },
    { "Length", "length", 2.0f, 8.0f, 4.0f, "", 1.0f },
    { "Complexity", "complexity", 1.0f, 5.0f, 2.0f, "", 1.0f },
    { "Modal", "modal", 0.0f, 2.0f, 0.0f, "", 1.0f, kModalOptions },
    { "Extensions", "extensions", 0.0f, 3.0f, 2.0f, "", 1.0f, kExtOptions },
    { "Voicing", "voicing", 0.0f, 4.0f, 0.0f, "", 1.0f, kVoicingOptions },
    { "Chord Octave", "chord_octave", 1.0f, 5.0f, 3.0f, "", 1.0f },
    { "Strum", "strum", 0.0f, 200.0f, 0.0f, "ms", 1.0f },
    { "Strum Direction", "direction", 0.0f, 1.0f, 0.0f, "", 1.0f, kDirOptions },
    { "Bass", "bass", 0.0f, 2.0f, 1.0f, "", 1.0f, kBassOptions },
    { "Inside", "inside", 0.0f, 11.0f, 2.0f, "", 1.0f, kRuleOptions },
    { "Colour", "colour", 0.0f, 11.0f, 4.0f, "", 1.0f, kRuleOptions },
    { "Outside", "outside", 0.0f, 11.0f, 8.0f, "", 1.0f, kRuleOptions },
    { "Dromos", "dromos", 0.0f, 10.0f, 0.0f, "", 1.0f, kDromosOptions },
    { "Lead Octave", "lead_octave", 2.0f, 6.0f, 4.0f, "", 1.0f },
    { "Landing", "landing", 0.0f, 1.0f, 1.0f, "", 1.0f, kOffOnOptions },
    { "Follow", "follow", 0.0f, 1.0f, 1.0f, "", 1.0f, kOffOnOptions },
    { "Bright", "bright", 0.0f, 2.0f, 0.0f, "", 1.0f, kBrightOptions },
    { "Chord Keys", "chord_keys", 0.0f, 6.0f, 2.0f, "", 1.0f },
    { "Lead Keys", "lead_keys", 0.0f, 7.0f, 4.0f, "", 1.0f },
    { "Chord Channel", "chord_channel", 1.0f, 16.0f, 1.0f, "", 1.0f },
    { "Bass Channel", "bass_channel", 1.0f, 16.0f, 2.0f, "", 1.0f },
    { "Lead Channel", "lead_channel", 1.0f, 16.0f, 3.0f, "", 1.0f },
};
static constexpr uint32_t kNumSliders = sizeof(kSliders) / sizeof(kSliders[0]);

// the selectors' short upper-case names, for the interface (as changes_gfx.jsfx)
static const char* const kKeyShort[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
static const char* const kMoodShort[] = { "MAJOR", "MINOR" };
static const char* const kProgShort[] = { "GENERATE", "POP", "NEO-SOUL", "II-V-I", "TURNAROUND", "MINOR", "ANDALUSIAN",
                                          "EPIC", "HIJAZ", "USAK" };
static const char* const kModalShort[] = { "FUNC.", "OPEN", "PLANING" };
static const char* const kExtShort[] = { "TRIAD", "7TH", "9TH", "RICH" };
static const char* const kVoicingShort[] = { "CLOSE", "DROP 2", "SHELL", "ROOTLESS", "SPREAD" };
static const char* const kDirShort[] = { "UP", "DOWN" };
static const char* const kBassShort[] = { "OFF", "ROOT", "LOW" };
static const char* const kRuleShort[] = { "CHORD", "GUIDE", "PENTA", "BLUES", "MODE", "UPPER", "BEBOP", "NEXT", "TENSION",
                                          "DIM", "WHOLE", "DROMOS" };
static const char* const kDromosShort[] = { "USAK", "HIJAZ", "HIJAZKIAR", "SABAH", "RAST", "NIKRIZ", "PIREOTIKOS", "KIOURDI",
                                            "NIAVENT", "HOUZAM", "SEGIAH" };
static const char* const kOffOnShort[] = { "OFF", "ON" };
static const char* const kBrightShort[] = { "OFF", "KEY", "MOD WHEEL" };

static const DISTRHO::SliderInfo kUiSliders[] = {
    { "Key", "key", 0.0f, 11.0f, 0.0f, "", 1.0f, kKeyShort },
    { "Mood", "mood", 0.0f, 1.0f, 0.0f, "", 1.0f, kMoodShort },
    { "Progression", "progression", 0.0f, 9.0f, 0.0f, "", 1.0f, kProgShort },
    kSliders[3], kSliders[4], kSliders[5],
    { "Modal", "modal", 0.0f, 2.0f, 0.0f, "", 1.0f, kModalShort },
    { "Extensions", "extensions", 0.0f, 3.0f, 2.0f, "", 1.0f, kExtShort },
    { "Voicing", "voicing", 0.0f, 4.0f, 0.0f, "", 1.0f, kVoicingShort },
    kSliders[9], kSliders[10],
    { "Strum Direction", "direction", 0.0f, 1.0f, 0.0f, "", 1.0f, kDirShort },
    { "Bass", "bass", 0.0f, 2.0f, 1.0f, "", 1.0f, kBassShort },
    { "Inside", "inside", 0.0f, 11.0f, 2.0f, "", 1.0f, kRuleShort },
    { "Colour", "colour", 0.0f, 11.0f, 4.0f, "", 1.0f, kRuleShort },
    { "Outside", "outside", 0.0f, 11.0f, 8.0f, "", 1.0f, kRuleShort },
    { "Dromos", "dromos", 0.0f, 10.0f, 0.0f, "", 1.0f, kDromosShort },
    kSliders[17],
    { "Landing", "landing", 0.0f, 1.0f, 1.0f, "", 1.0f, kOffOnShort },
    { "Follow", "follow", 0.0f, 1.0f, 1.0f, "", 1.0f, kOffOnShort },
    { "Bright", "bright", 0.0f, 2.0f, 0.0f, "", 1.0f, kBrightShort },
    kSliders[21], kSliders[22], kSliders[23], kSliders[24], kSliders[25],
};

} // namespace nullchanges
