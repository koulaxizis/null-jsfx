/*
 * NULL JSFX - Sample Keys: the plugin base the interface reads (direct access)
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * NullMultiPlugin plus what the display shows: whether the instrument plays (or is being read),
 * its zones, rate and length, its sampled roots, how loud each key sounds, the voices in use and
 * the sustain pedal. A key played from the interface is press (its note + 1), a key let go is
 * release (its note + 1).
 */

#pragma once

#include "NullPlugin.hpp"
#include "SampleKeysDSP.hpp"

#include <atomic>

START_NAMESPACE_DISTRHO

class SampleKeysPluginBase : public NullMultiPlugin
{
public:
    SampleKeysPluginBase(const SliderInfo* infos, uint32_t count)
        : NullMultiPlugin(infos, count) {}

    std::atomic<bool> setOk { false }, loading { false }, sustain { false };
    std::atomic<int> set { -1 }, zones { 0 }, voices { 0 };
    std::atomic<float> setRate { 44100.0f }, seconds { 0.0f };
    std::atomic<uint32_t> roots[4] = {};
    std::atomic<float> level[128] = {};
    std::atomic<int> press { 0 }, release { 0 };
};

END_NAMESPACE_DISTRHO
