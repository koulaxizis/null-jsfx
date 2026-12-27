/*
 * NULL JSFX - Ambi HOA Rotator: the plugin base the interface reads (direct access)
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullPlugin.hpp"
#include "AmbiHoaRotatorDSP.hpp"
#include "AmbiHoaRotatorSliders.hpp"
#include "HoaFieldView.hpp"

#include <atomic>

START_NAMESPACE_DISTRHO

// the plugin with what the interface shows: the turned field and the tracked pose
class AmbiHoaRotatorBase : public NullMultiPlugin
{
public:
    AmbiHoaRotatorBase() : NullMultiPlugin(nullhr::kSliders, nullhr::kNumSliders) {}
    nullfv::Ring field;
    std::atomic<float> yaw { 0.0f }, pitch { 0.0f }, roll { 0.0f };
};

END_NAMESPACE_DISTRHO
