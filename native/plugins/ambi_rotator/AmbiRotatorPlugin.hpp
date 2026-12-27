/*
 * NULL JSFX - Ambi Rotator: the plugin base the interface reads (direct access)
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullPlugin.hpp"
#include "AmbiRotatorDSP.hpp"
#include "AmbiRotatorSliders.hpp"

#include <atomic>

START_NAMESPACE_DISTRHO

// the plugin with what the interface shows: the tracked pose
class AmbiRotatorBase : public NullMultiPlugin
{
public:
    AmbiRotatorBase() : NullMultiPlugin(nullar::kSliders, nullar::kNumSliders) {}
    std::atomic<float> yaw { 0.0f }, pitch { 0.0f }, roll { 0.0f };
};

END_NAMESPACE_DISTRHO
