/*
 * NULL JSFX - Ambi Encoder: the plugin base the interface reads (direct access)
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullPlugin.hpp"
#include "AmbiEncoderDSP.hpp"
#include "AmbiEncoderSliders.hpp"

#include <atomic>

START_NAMESPACE_DISTRHO

// the plugin with what the interface shows: each input's gain into W Y Z X
class AmbiEncoderBase : public NullMultiPlugin
{
public:
    AmbiEncoderBase() : NullMultiPlugin(nullae::kSliders, nullae::kNumSliders) {}
    std::atomic<float> gainL[4] {}, gainR[4] {};
};

END_NAMESPACE_DISTRHO
