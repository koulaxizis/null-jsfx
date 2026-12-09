/*
 * NULL JSFX - Master EQ: Studio EQ's DSP with four bands (framework-free)
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * master_eq.jsfx is studio_eq.jsfx with bands 5..8 off and one Cut Slope for every band, so the
 * native plugin runs Studio EQ's processor on the parameters its 24 sliders give.
 */

#pragma once

#include "../studio_eq/StudioEqDSP.hpp"
#include "MasterEqSliders.hpp"

namespace nullmeq {

// Studio EQ's parameters from the 24 slider values (JSFX order): bands 5..8 off
template <typename Values>
inline nullseq::Params params(const Values& value)
{
    nullseq::Params p;
    const double slope = value(kSlope);
    for (int b = 0; b < nullseq::kBands; ++b)
    {
        if (b < kBands)
        {
            p.type[b] = value(uint32_t(b * 5));
            p.freq[b] = value(uint32_t(b * 5 + 1));
            p.gain[b] = value(uint32_t(b * 5 + 2));
            p.q[b] = value(uint32_t(b * 5 + 3));
            p.channels[b] = value(uint32_t(b * 5 + 4));
        }
        else
        {
            p.type[b] = 0.0; // off: no sections, no auto gain, no part of the linear-phase design
            p.freq[b] = 1000.0;
            p.q[b] = 0.71;
        }
        p.slope[b] = slope;
    }
    p.output = value(kOutput);
    p.autoGain = value(kAutoGain) != 0.0;
    p.linear = value(kPhase) != 0.0;
    return p;
}

} // namespace nullmeq
