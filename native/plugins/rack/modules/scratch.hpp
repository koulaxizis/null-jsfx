/*
 * NULL JSFX - Scratch as a Rack module: drives nullscratch::ScratchProcessor as plugins/scratch/Plugin.cpp does
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * The Rack passes no MIDI to its modules, so MIDI does nothing here; Hold, Position and Action
 * are module values that the Rack's macros and modulators can move.
 */

#pragma once

#include "NullModule.hpp"
#include "../../scratch/ScratchDSP.hpp"
#include "../../scratch/ScratchSliders.hpp"

namespace nullrack {
namespace scratch {

class ScratchModule final : public nulljsfx::Module {
public:
    ScratchModule()
    {
        for (uint32_t i = 0; i < nullscratch::kNumSliders; ++i)
            fV[i] = nullscratch::kSliders[i].def;
    }

    void setSampleRate(double sr) override
    {
        fDsp.setSampleRate(sr);
        update();
    }

    void setValue(uint32_t index, float v) override
    {
        if (index >= nullscratch::kNumSliders)
            return;
        fV[index] = v;
        if (index == 4)
            fDsp.setAction(this->v(4));
        update();
    }

    void process(const float* inL, const float* inR, float* outL, float* outR, uint32_t frames,
                 const nulljsfx::ModuleTime&) override
    {
        for (uint32_t i = 0; i < frames; ++i)
        {
            double l = inL[i], r = inR[i];
            fDsp.processSample(l, r);
            outL[i] = float(l);
            outR[i] = float(r);
        }
    }

private:
    double v(uint32_t i) const { return nullscratch::sliderValue(i, fV[i]); }

    void update()
    {
        fDsp.setParams(nullscratch::paramsFrom([this](uint32_t i) { return v(i); }));
    }

    nullscratch::ScratchProcessor fDsp;
    float fV[nullscratch::kNumSliders];
};

inline nulljsfx::Module* create() { return new ScratchModule(); }

static const nulljsfx::ModuleDesc kDesc = { "scratch", "Scratch", "Advanced", nullscratch::kSliders,
                                            nullscratch::kNumSliders, create };

} // namespace scratch
} // namespace nullrack
