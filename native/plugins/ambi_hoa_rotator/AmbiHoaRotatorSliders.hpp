/*
 * NULL JSFX - Ambi HOA Rotator: the JSFX sliders, shared by the plugin and the interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullSliders.hpp"

namespace nullhr {

static const char* const kMirrorOptions[] = { "OFF", "L-R", "F-B", "U-D" };
static const char* const kMirrorHostOptions[] = { "Off", "Left-Right", "Front-Back", "Up-Down" };
static const char* const kFormatOptions[] = { "AMBIX", "N3D" };
static const char* const kOffOn[] = { "OFF", "ON" };
static const char* const kChannelOptions[] = { "OMNI", "1", "2", "3", "4", "5", "6", "7", "8",
                                               "9", "10", "11", "12", "13", "14", "15", "16" };
static const char* const kResolutionOptions[] = { "7-BIT", "14-BIT" };
static const char* const kInvertOptions[] = { "NONE", "YAW", "YAW + ROLL", "ALL" };
static const char* const kCentreOptions[] = { "OFF", "SET" };

// slider1..slider16 of ambi_hoa_rotator.jsfx, in order
static const DISTRHO::SliderInfo kSliders[] = {
    { "Order", "order", 1.0f, 3.0f, 3.0f, "", 1.0f },
    { "Yaw", "yaw", -180.0f, 180.0f, 0.0f, "deg", 1.0f },
    { "Pitch", "pitch", -90.0f, 90.0f, 0.0f, "deg", 1.0f },
    { "Roll", "roll", -180.0f, 180.0f, 0.0f, "deg", 1.0f },
    { "Mirror", "mirror", 0.0f, 3.0f, 0.0f, "", 1.0f, kMirrorOptions, kMirrorHostOptions },
    { "Input Format", "input_format", 0.0f, 1.0f, 0.0f, "", 1.0f, kFormatOptions },
    { "Output Format", "output_format", 0.0f, 1.0f, 0.0f, "", 1.0f, kFormatOptions },
    { "Output", "output", -24.0f, 12.0f, 0.0f, "dB", 0.1f },
    { "Tracking", "tracking", 0.0f, 1.0f, 0.0f, "", 1.0f, kOffOn },
    { "Tracking Channel", "tracking_channel", 0.0f, 16.0f, 0.0f, "", 1.0f, kChannelOptions },
    { "Yaw CC", "yaw_cc", 0.0f, 127.0f, 16.0f, "", 1.0f },
    { "Pitch CC", "pitch_cc", 0.0f, 127.0f, 17.0f, "", 1.0f },
    { "Roll CC", "roll_cc", 0.0f, 127.0f, 18.0f, "", 1.0f },
    { "Resolution", "resolution", 0.0f, 1.0f, 1.0f, "", 1.0f, kResolutionOptions },
    { "Invert", "invert", 0.0f, 3.0f, 0.0f, "", 1.0f, kInvertOptions },
    { "Centre", "centre", 0.0f, 1.0f, 0.0f, "", 1.0f, kCentreOptions },
};
static constexpr uint32_t kNumSliders = sizeof(kSliders) / sizeof(kSliders[0]);

// the 16 AmbiX channels (ACN order), as the JSFX names its pins (FuMa letters above degree 1)
static const char* const kHoaNames[16] = { "W", "Y", "Z", "X", "V", "T", "R", "S",
                                           "U", "Q", "O", "M", "K", "L", "N", "P" };

} // namespace nullhr
