/*
 * NULL JSFX - Ambi HOA Decoder: the plugin base the interface reads (direct access)
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullPlugin.hpp"
#include "AmbiHoaDecoderDSP.hpp"
#include "AmbiHoaDecoderSliders.hpp"
#include "../ambi_hoa_rotator/HoaFieldView.hpp"

#include <atomic>

START_NAMESPACE_DISTRHO

// the plugin with what the interface shows: the field coming in, each output pin's peak since
// the interface last looked
class AmbiHoaDecoderBase : public NullMultiPlugin
{
public:
    AmbiHoaDecoderBase() : NullMultiPlugin(nullhd::kSliders, nullhd::kNumSliders) {}
    nullfv::Ring field;
    std::atomic<float> peak[nullhd::kPins] {};
};

END_NAMESPACE_DISTRHO
