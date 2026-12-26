/*
 * NULL JSFX - Ambi HOA Binaural: the plugin base the interface reads (direct access)
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullPlugin.hpp"
#include "AmbiHoaBinauralDSP.hpp"
#include "AmbiHoaBinauralSliders.hpp"

#include <atomic>

START_NAMESPACE_DISTRHO

// the plugin with what the interface shows: the virtual speakers and the tracked pose
class AmbiHoaBinauralBase : public NullMultiPlugin
{
public:
    AmbiHoaBinauralBase() : NullMultiPlugin(nullhb::kSliders, nullhb::kNumSliders) {}
    std::atomic<int> speakers { 0 };
    std::atomic<float> az[nullhb::kMaxSpeakers] {}, el[nullhb::kMaxSpeakers] {};
    std::atomic<float> yaw { 0.0f }, pitch { 0.0f }, roll { 0.0f };
};

END_NAMESPACE_DISTRHO
