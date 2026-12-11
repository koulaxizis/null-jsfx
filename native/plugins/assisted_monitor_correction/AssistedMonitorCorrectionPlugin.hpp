/*
 * NULL JSFX - Assisted Monitor Correction (VST3/CLAP): what the interface reads of the plugin
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullPlugin.hpp"
#include "AssistedMonitorCorrectionDSP.hpp"
#include "AssistedMonitorCorrectionSliders.hpp"

#include <atomic>

START_NAMESPACE_DISTRHO

class AssistedMonitorCorrectionBase : public NullMultiPlugin
{
public:
    AssistedMonitorCorrectionBase()
        : NullMultiPlugin(nullassistedmc::kSliders, nullassistedmc::kNumSliders) {}

    // the averaged response of each speaker at the band centres (dB), and how many passes it holds
    // (0: none while the plugin has been loaded); written when a pass ends
    std::atomic<float> resp[2][nullassistedmc::kMaxBands] {};
    std::atomic<int> positions[2] {};
};

END_NAMESPACE_DISTRHO
