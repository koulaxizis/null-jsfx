/*
 * NULL JSFX - Saturation as a Rack module: drives nullsaturation::SaturationProcessor as plugins/saturation/Plugin.cpp does
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullModule.hpp"
#include "../../saturation/SaturationDSP.hpp"
#include "../../saturation/SaturationSliders.hpp"

#include <cmath>

namespace nullrack {
namespace saturation {

class SaturationModule final : public nulljsfx::Module {
public:
    SaturationModule()
    {
        for (uint32_t i = 0; i < nullsaturation::kNumSliders; ++i)
            fV[i] = DISTRHO::sliderDecimal(nullsaturation::kSliders[i].def);
    }

    void setSampleRate(double sr) override
    {
        fDsp.setSampleRate(sr);
        update();
    }

    void setValue(uint32_t index, float v) override
    {
        if (index >= nullsaturation::kNumSliders)
            return;
        fV[index] = DISTRHO::jsfxValue(nullsaturation::kSliders[index], v);
        update();
    }

    void process(const float* inL, const float* inR, float* outL, float* outR, uint32_t frames,
                 const nulljsfx::ModuleTime&) override
    {
        fDsp.process(inL, inR, outL, outR, frames);
    }

    uint32_t latency() const override { return uint32_t(fDsp.latency()); } // pdc_delay

private:
    void update()
    {
        nullsaturation::Params p;
        p.drive = nullsaturation::sliderValue(0, fV[0]);
        p.tone = nullsaturation::sliderValue(1, fV[1]);
        p.mix = nullsaturation::sliderValue(2, fV[2]);
        p.mode = int(std::lround(nullsaturation::sliderValue(3, fV[3])));
        p.input = nullsaturation::sliderValue(4, fV[4]);
        p.output = nullsaturation::sliderValue(5, fV[5]);
        p.oversampling = int(std::lround(nullsaturation::sliderValue(6, fV[6])));
        p.emphasis = nullsaturation::sliderValue(7, fV[7]);
        p.channels = int(std::lround(nullsaturation::sliderValue(8, fV[8])));
        p.focus = int(std::lround(nullsaturation::sliderValue(9, fV[9])));
        p.density = nullsaturation::sliderValue(10, fV[10]);
        fDsp.setParams(p);
    }

    nullsaturation::SaturationProcessor fDsp;
    double fV[nullsaturation::kNumSliders];
};

inline nulljsfx::Module* create() { return new SaturationModule(); }

static const nulljsfx::ModuleDesc kDesc = { "saturation", "Saturation", "Essentials", nullsaturation::kSliders,
                                            nullsaturation::kNumSliders, create };

} // namespace saturation
} // namespace nullrack
