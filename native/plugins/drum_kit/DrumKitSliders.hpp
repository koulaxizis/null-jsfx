/*
 * NULL JSFX - Drum Kit: the JSFX sliders, shared by the plugin and the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * slider1..slider56 of drum_kit.jsfx, in order: Kit (an enum of 32 fixed slots, so a preset can
 * choose a kit), Volume, Velocity, Tune, Decay, Humanize, Seed, Outputs, then Level, Pan and
 * Tune of each of the 16 pads (keys 36..51); then slider58, Use Kit File (4.8). slider57, the Kit
 * File (a file slider), is not a parameter: the plugin's "kitfile" state is its path.
 */

#pragma once

#include "NullSliders.hpp"

namespace nulldk {

static const char* const kKitOptions[] = {
    "Unruly Sticks", "Swirly", "Big Rusty", "Virtuosity Jazz", "Deep Boom", "Punch Box", "Vintage Box", "Lo-Fi Dust",
    "Pocket Lo-Fi", "Pocket Trap", "Pocket House", "Pocket Laiko", "Pocket Epirus", "Pocket Ambient", "Found Objects", "Kit 16",
    "User 1", "User 2", "User 3", "User 4", "User 5", "User 6", "User 7", "User 8",
    "User 9", "User 10", "User 11", "User 12", "User 13", "User 14", "User 15", "User 16" };
static const char* const kKitShort[] = {
    "UNRULY STICKS", "SWIRLY", "BIG RUSTY", "VIRTUOSITY JAZZ", "DEEP BOOM", "PUNCH BOX", "VINTAGE BOX", "LO-FI DUST",
    "POCKET LO-FI", "POCKET TRAP", "POCKET HOUSE", "POCKET LAIKO", "POCKET EPIRUS", "POCKET AMBIENT", "FOUND OBJECTS", "KIT 16",
    "USER 1", "USER 2", "USER 3", "USER 4", "USER 5", "USER 6", "USER 7", "USER 8",
    "USER 9", "USER 10", "USER 11", "USER 12", "USER 13", "USER 14", "USER 15", "USER 16" };
// the kit files in the null_jsfx_kits folder: <name>.flac (the hits) and <name>.txt (the map),
// the same names as the JSFX's filename: lines
static const char* const kKitFiles[] = {
    "unruly-sticks", "swirly", "big-rusty", "virtuosity-jazz", "deep-boom", "punch-box", "vintage-box", "lofi-dust",
    "pocket-lofi", "pocket-trap", "pocket-house", "pocket-laiko", "pocket-epirus", "pocket-ambient", "found-objects", "kit-16",
    "user-01", "user-02", "user-03", "user-04", "user-05", "user-06", "user-07", "user-08",
    "user-09", "user-10", "user-11", "user-12", "user-13", "user-14", "user-15", "user-16" };
static constexpr int kKits = 32;

static const char* const kOutputsOptions[] = { "Main", "Groups" };
static const char* const kOutputsShort[] = { "MAIN", "GROUPS" };
static const char* const kOffOn[] = { "Off", "On" };
static const char* const kOffOnShort[] = { "OFF", "ON" };

// the pads' names, keys 36..51 (the General MIDI drum map)
static const char* const kPadNames[] = {
    "KICK", "SIDE STICK", "SNARE", "RIM", "SNARE 2", "LOW TOM", "CLOSED HAT", "PERC 1",
    "PEDAL HAT", "MID TOM", "OPEN HAT", "PERC 2", "HIGH TOM", "CRASH", "PERC 3", "RIDE" };

static const DISTRHO::SliderInfo kSliders[] = {
    { "Kit", "kit", 0.0f, 31.0f, 0.0f, "", 1.0f, kKitOptions },
    { "Volume", "volume", -24.0f, 12.0f, 0.0f, "dB", 0.1f },
    { "Velocity", "velocity", 0.0f, 100.0f, 50.0f, "%", 1.0f },
    { "Tune", "tune", -12.0f, 12.0f, 0.0f, "st", 0.1f },
    { "Decay", "decay", 0.0f, 100.0f, 100.0f, "%", 1.0f },
    { "Humanize", "humanize", 0.0f, 100.0f, 0.0f, "%", 1.0f },
    { "Seed", "seed", 1.0f, 999.0f, 1.0f, "", 1.0f },
    { "Outputs", "outputs", 0.0f, 1.0f, 0.0f, "", 1.0f, kOutputsOptions },
    { "Kick Level", "kick_level", -40.0f, 6.0f, 0.0f, "dB", 0.1f },
    { "Kick Pan", "kick_pan", -100.0f, 100.0f, 0.0f, "%", 1.0f },
    { "Kick Tune", "kick_tune", -12.0f, 12.0f, 0.0f, "st", 0.1f },
    { "Side Stick Level", "side_stick_level", -40.0f, 6.0f, 0.0f, "dB", 0.1f },
    { "Side Stick Pan", "side_stick_pan", -100.0f, 100.0f, 0.0f, "%", 1.0f },
    { "Side Stick Tune", "side_stick_tune", -12.0f, 12.0f, 0.0f, "st", 0.1f },
    { "Snare Level", "snare_level", -40.0f, 6.0f, 0.0f, "dB", 0.1f },
    { "Snare Pan", "snare_pan", -100.0f, 100.0f, 0.0f, "%", 1.0f },
    { "Snare Tune", "snare_tune", -12.0f, 12.0f, 0.0f, "st", 0.1f },
    { "Rim Level", "rim_level", -40.0f, 6.0f, 0.0f, "dB", 0.1f },
    { "Rim Pan", "rim_pan", -100.0f, 100.0f, 0.0f, "%", 1.0f },
    { "Rim Tune", "rim_tune", -12.0f, 12.0f, 0.0f, "st", 0.1f },
    { "Snare 2 Level", "snare_2_level", -40.0f, 6.0f, 0.0f, "dB", 0.1f },
    { "Snare 2 Pan", "snare_2_pan", -100.0f, 100.0f, 0.0f, "%", 1.0f },
    { "Snare 2 Tune", "snare_2_tune", -12.0f, 12.0f, 0.0f, "st", 0.1f },
    { "Low Tom Level", "low_tom_level", -40.0f, 6.0f, 0.0f, "dB", 0.1f },
    { "Low Tom Pan", "low_tom_pan", -100.0f, 100.0f, 0.0f, "%", 1.0f },
    { "Low Tom Tune", "low_tom_tune", -12.0f, 12.0f, 0.0f, "st", 0.1f },
    { "Closed Hat Level", "closed_hat_level", -40.0f, 6.0f, 0.0f, "dB", 0.1f },
    { "Closed Hat Pan", "closed_hat_pan", -100.0f, 100.0f, 0.0f, "%", 1.0f },
    { "Closed Hat Tune", "closed_hat_tune", -12.0f, 12.0f, 0.0f, "st", 0.1f },
    { "Perc 1 Level", "perc_1_level", -40.0f, 6.0f, 0.0f, "dB", 0.1f },
    { "Perc 1 Pan", "perc_1_pan", -100.0f, 100.0f, 0.0f, "%", 1.0f },
    { "Perc 1 Tune", "perc_1_tune", -12.0f, 12.0f, 0.0f, "st", 0.1f },
    { "Pedal Hat Level", "pedal_hat_level", -40.0f, 6.0f, 0.0f, "dB", 0.1f },
    { "Pedal Hat Pan", "pedal_hat_pan", -100.0f, 100.0f, 0.0f, "%", 1.0f },
    { "Pedal Hat Tune", "pedal_hat_tune", -12.0f, 12.0f, 0.0f, "st", 0.1f },
    { "Mid Tom Level", "mid_tom_level", -40.0f, 6.0f, 0.0f, "dB", 0.1f },
    { "Mid Tom Pan", "mid_tom_pan", -100.0f, 100.0f, 0.0f, "%", 1.0f },
    { "Mid Tom Tune", "mid_tom_tune", -12.0f, 12.0f, 0.0f, "st", 0.1f },
    { "Open Hat Level", "open_hat_level", -40.0f, 6.0f, 0.0f, "dB", 0.1f },
    { "Open Hat Pan", "open_hat_pan", -100.0f, 100.0f, 0.0f, "%", 1.0f },
    { "Open Hat Tune", "open_hat_tune", -12.0f, 12.0f, 0.0f, "st", 0.1f },
    { "Perc 2 Level", "perc_2_level", -40.0f, 6.0f, 0.0f, "dB", 0.1f },
    { "Perc 2 Pan", "perc_2_pan", -100.0f, 100.0f, 0.0f, "%", 1.0f },
    { "Perc 2 Tune", "perc_2_tune", -12.0f, 12.0f, 0.0f, "st", 0.1f },
    { "High Tom Level", "high_tom_level", -40.0f, 6.0f, 0.0f, "dB", 0.1f },
    { "High Tom Pan", "high_tom_pan", -100.0f, 100.0f, 0.0f, "%", 1.0f },
    { "High Tom Tune", "high_tom_tune", -12.0f, 12.0f, 0.0f, "st", 0.1f },
    { "Crash Level", "crash_level", -40.0f, 6.0f, 0.0f, "dB", 0.1f },
    { "Crash Pan", "crash_pan", -100.0f, 100.0f, 0.0f, "%", 1.0f },
    { "Crash Tune", "crash_tune", -12.0f, 12.0f, 0.0f, "st", 0.1f },
    { "Perc 3 Level", "perc_3_level", -40.0f, 6.0f, 0.0f, "dB", 0.1f },
    { "Perc 3 Pan", "perc_3_pan", -100.0f, 100.0f, 0.0f, "%", 1.0f },
    { "Perc 3 Tune", "perc_3_tune", -12.0f, 12.0f, 0.0f, "st", 0.1f },
    { "Ride Level", "ride_level", -40.0f, 6.0f, 0.0f, "dB", 0.1f },
    { "Ride Pan", "ride_pan", -100.0f, 100.0f, 0.0f, "%", 1.0f },
    { "Ride Tune", "ride_tune", -12.0f, 12.0f, 0.0f, "st", 0.1f },
    { "Use Kit File", "use_kit_file", 0.0f, 1.0f, 0.0f, "", 1.0f, kOffOn }, // 4.8, appended
};
static constexpr uint32_t kNumParams = sizeof(kSliders) / sizeof(kSliders[0]);
static_assert(kNumParams == 57, "slider1..slider56, slider58");
// the parameter of Use Kit File (slider58), and the kit number of the Kit File (the JSFX's
// kit_src is 100 and up there)
static constexpr uint32_t kUseKitFile = 56;
static constexpr int kKitFileSrc = 100;

} // namespace nulldk
