/*
 * NULL JSFX - Ambi Mic: the plugin base the interface reads (direct access)
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullPlugin.hpp"
#include "AmbiMicDSP.hpp"
#include "AmbiMicSliders.hpp"

#include <atomic>

START_NAMESPACE_DISTRHO

// the plugin with what the interface shows: each output channel's peak since the interface last looked
class AmbiMicBase : public NullMultiPlugin
{
public:
    AmbiMicBase() : NullMultiPlugin(nullam::kSliders, nullam::kNumSliders) {}
    std::atomic<float> peak[4] {};
};

END_NAMESPACE_DISTRHO
