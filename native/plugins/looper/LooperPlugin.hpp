/*
 * NULL JSFX - Looper: the plugin with its DSP, which the interface reads (direct access)
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "LooperDSP.hpp"
#include "LooperSliders.hpp"
#include "NullPlugin.hpp"

START_NAMESPACE_DISTRHO

// the plugin with its looper, so the interface (direct access) can draw the loop
class LooperBase : public NullMultiPlugin
{
public:
    LooperBase() : NullMultiPlugin(nulllooper::kSliders, nulllooper::kNumSliders) {}
    nulllooper::Looper dsp;
};

END_NAMESPACE_DISTRHO
