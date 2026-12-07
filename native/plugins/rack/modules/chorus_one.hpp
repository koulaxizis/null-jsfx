/*
 * NULL JSFX - ChorusOne as a Rack module: drives nullchorusone::ChorusOneProcessor as plugins/chorus_one/Plugin.cpp does
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullModule.hpp"
#include "../../chorus_one/ChorusOneDSP.hpp"

namespace nullrack {
namespace chorus_one {

static const DISTRHO::SliderInfo kSliders[] = {
    { "Chorus Amount", "chorus_amount", 0.0f, 100.0f, 50.0f, "" },
};

class ChorusOneModule final : public nulljsfx::Module {
public:
    void setSampleRate(double sr) override
    {
        fDsp.setSampleRate(sr);
        fDsp.setAmount(fAmount);
        fDsp.reset();
    }

    void setValue(uint32_t index, float v) override
    {
        if (index != 0)
            return;
        fAmount = DISTRHO::jsfxValue(kSliders[0], v);
        fDsp.setAmount(fAmount);
    }

    void process(const float* inL, const float* inR, float* outL, float* outR, uint32_t frames,
                 const nulljsfx::ModuleTime&) override
    {
        fDsp.process(inL, inR, outL, outR, frames);
    }

private:
    nullchorusone::ChorusOneProcessor fDsp;
    double fAmount = DISTRHO::sliderDecimal(kSliders[0].def);
};

inline nulljsfx::Module* create() { return new ChorusOneModule(); }

static const nulljsfx::ModuleDesc kDesc = { "chorus_one", "Chorus One", "One Slider", kSliders, 1, create };

} // namespace chorus_one
} // namespace nullrack
