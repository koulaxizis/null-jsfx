/*
 * NULL JSFX - Ambi Decoder: the plugin base the interface reads (direct access)
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullPlugin.hpp"
#include "AmbiDecoderDSP.hpp"
#include "AmbiDecoderSliders.hpp"

#include <atomic>

START_NAMESPACE_DISTRHO

// the plugin with what the interface shows: each output pin's peak since the interface last looked
class AmbiDecoderBase : public NullMultiPlugin
{
public:
    AmbiDecoderBase() : NullMultiPlugin(nullad::kSliders, nullad::kNumSliders) {}
    std::atomic<float> peak[nullad::kPins] {};
};

END_NAMESPACE_DISTRHO
