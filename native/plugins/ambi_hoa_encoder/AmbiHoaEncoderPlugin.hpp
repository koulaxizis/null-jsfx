/*
 * NULL JSFX - Ambi HOA Encoder: the plugin base the interface reads (direct access)
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullPlugin.hpp"
#include "AmbiHoaEncoderDSP.hpp"
#include "AmbiHoaEncoderSliders.hpp"

#include <atomic>

START_NAMESPACE_DISTRHO

// the plugin with what the interface shows: each input's gain into the 16 channels
class AmbiHoaEncoderBase : public NullMultiPlugin
{
public:
    AmbiHoaEncoderBase() : NullMultiPlugin(nullhe::kSliders, nullhe::kNumSliders) {}
    std::atomic<float> gainL[16] {}, gainR[16] {};
};

END_NAMESPACE_DISTRHO
