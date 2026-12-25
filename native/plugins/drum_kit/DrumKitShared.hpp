/*
 * NULL JSFX - Drum Kit: the plugin base the interface reads (direct access)
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * NullMultiPlugin plus what the display shows: whether the kit plays (or is being read), its
 * zones, rate and length; for a Kit File (kit 100) the lines whose file did not play. The pads' lights are taps.aux (the strongest voice of each key) and
 * a pad clicked in the interface is taps.request (its key).
 */

#pragma once

#include "NullPlugin.hpp"
#include "DrumKitDSP.hpp"

#include <atomic>

START_NAMESPACE_DISTRHO

class DrumKitPluginBase : public NullMultiPlugin
{
public:
    DrumKitPluginBase(const SliderInfo* infos, uint32_t count, uint32_t states = 0)
        : NullMultiPlugin(infos, count, states) {}

    std::atomic<bool> kitOk { false }, loading { false };
    std::atomic<int> kit { -1 }, zones { 0 }, missing { 0 };
    std::atomic<float> kitRate { 44100.0f }, seconds { 0.0f };
};

END_NAMESPACE_DISTRHO
