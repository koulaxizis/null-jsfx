/*
 * NULL JSFX - Voice Keys: the JSFX sliders (without the file) and the plugin base the interface
 * reads (direct access)
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullPlugin.hpp"
#include "VoiceKeysDSP.hpp"

#include <atomic>

namespace nullvk {

static const char* const kCharacter[] = { "Natural", "Robot", "Whisper", "Chipmunk", "Giant", "Choir", "Radio", "Vocoder" };
static const char* const kLoop[] = { "Off", "On" };

// slider2..slider12 of voice_keys.jsfx, in order (slider1, the file, is the "sample" state)
static const DISTRHO::SliderInfo kSliders[] = {
    { "Character", "character", 0.0f, 7.0f, 0.0f, "", 1.0f, kCharacter },
    { "Speed", "speed", 25.0f, 200.0f, 100.0f, "%", 1.0f },
    { "Formant", "formant", -12.0f, 12.0f, 0.0f, "st", 0.1f },
    { "Start", "start", 0.0f, 100.0f, 0.0f, "%", 0.1f },
    { "Loop", "loop", 0.0f, 1.0f, 0.0f, "", 1.0f, kLoop },
    { "Attack", "attack", 0.0f, 2000.0f, 5.0f, "ms", 1.0f },
    { "Release", "release", 10.0f, 5000.0f, 200.0f, "ms", 1.0f }, // :log (the interface's knob)
    { "Transpose", "transpose", -24.0f, 24.0f, 0.0f, "st", 1.0f },
    { "Velocity", "velocity", 0.0f, 100.0f, 70.0f, "%", 1.0f },
    { "Bend Range", "bend_range", 0.0f, 24.0f, 2.0f, "st", 1.0f },
    { "Volume", "volume", -24.0f, 12.0f, 0.0f, "dB", 0.1f },
};
static constexpr uint32_t kNumParams = sizeof(kSliders) / sizeof(kSliders[0]);

// the same sliders with the interface's labels for the selectors
static const char* const kUiCharacter[] = { "NATURAL", "ROBOT", "WHISPER", "CHIPMUNK", "GIANT", "CHOIR", "RADIO", "VOCODER" };
static const char* const kUiLoop[] = { "OFF", "ON" };
static const DISTRHO::SliderInfo kUiSliders[] = {
    { "Character", "character", 0.0f, 7.0f, 0.0f, "", 1.0f, kUiCharacter },
    kSliders[1], kSliders[2], kSliders[3],
    { "Loop", "loop", 0.0f, 1.0f, 0.0f, "", 1.0f, kUiLoop },
    kSliders[5], kSliders[6], kSliders[7], kSliders[8], kSliders[9], kSliders[10],
};

} // namespace nullvk

START_NAMESPACE_DISTRHO

// NullMultiPlugin with the "sample" state, plus what the display shows: the word's waveform,
// whether it is a file, its rate, length and period, and where every voice is
class VoiceKeysPluginBase : public NullMultiPlugin
{
public:
    VoiceKeysPluginBase(const SliderInfo* infos, uint32_t count)
        : NullMultiPlugin(infos, count, 1) {}

    float overview[nullvk::kOverview] = {};
    std::atomic<bool> fileOk { false };
    std::atomic<float> fileRate { 48000.0f }, frames { 57600.0f }, period { 320.0f };
    // each voice: its place in the word (frames), -1 when silent, and its envelope
    float voicePos[nullvk::kVoices] = {}, voiceEnv[nullvk::kVoices] = {};
};

END_NAMESPACE_DISTRHO
