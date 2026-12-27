/*
 * NULL JSFX - the factory presets for the host's own preset list (VST3/CLAP)
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Built into every single plugin with DISTRHO_NULL_PRESETS=1 (native/CMakeLists.txt). The DPF patch
 * wrapper-presets.patch lists these presets to the host: the VST3 as a program list (IUnitInfo) with a
 * program-change parameter after every other parameter, so no parameter id moves (Bible R3, R10, R27);
 * the CLAP through preset discovery and preset-load. A load sets the parameters exactly as the preset bar
 * of the interface does (NullUI.hpp presetLoad), leaving the kept parameters (kKeep, a file slider's
 * switch) alone. The Rack has DPF's own programs instead (RackPresets.hpp).
 */

#include "DistrhoPlugin.hpp"
#include "FactoryPresets.hpp"

START_NAMESPACE_DISTRHO

uint32_t nullPresetCount() noexcept
{
    return nullpresets::kNumPresets;
}

const char* nullPresetName(const uint32_t preset) noexcept
{
    return preset < nullpresets::kNumPresets ? nullpresets::kPresets[preset].name : "";
}

bool nullPresetValue(const uint32_t preset, const uint32_t index, float& value) noexcept
{
    if (preset >= nullpresets::kNumPresets || index >= nullpresets::kNumValues)
        return false;
#ifdef NULL_UI_KEEP
    for (uint32_t k = 0; k < nullpresets::kNumKeep; ++k)
        if (nullpresets::kKeep[k] == index)
            return false;
#endif
    value = nullpresets::kPresets[preset].values[index];
    return true;
}

END_NAMESPACE_DISTRHO
