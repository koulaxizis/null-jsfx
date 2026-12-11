/*
 * NULL JSFX - MasterEQ as a Rack module: drives Studio EQ's processor as plugins/master_eq/Plugin.cpp does
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullModule.hpp"
#include "../../master_eq/MasterEqDSP.hpp"

namespace nullrack {
namespace master_eq {

class MasterEqModule final : public nulljsfx::Module {
public:
    MasterEqModule()
    {
        for (uint32_t i = 0; i < nullmeq::kNumSliders; ++i)
            fV[i] = DISTRHO::sliderDecimal(nullmeq::kSliders[i].def);
    }

    void setSampleRate(double sr) override
    {
        fDsp.setSampleRate(sr);
        update();
    }

    // as the plugin: a change only marks the EQ dirty, process() redesigns once per call
    void setValue(uint32_t index, float v) override
    {
        if (index >= nullmeq::kNumSliders)
            return;
        fV[index] = DISTRHO::jsfxValue(nullmeq::kSliders[index], v);
        fDirty = true;
    }

    void process(const float* inL, const float* inR, float* outL, float* outR, uint32_t frames,
                 const nulljsfx::ModuleTime&) override
    {
        if (fDirty)
            update();
        for (uint32_t i = 0; i < frames; ++i)
        {
            double l = inL[i], r = inR[i];
            fDsp.processSample(l, r);
            outL[i] = float(l);
            outR[i] = float(r);
        }
    }

    // Linear Phase: 5120 samples (pdc_delay), Zero Latency: none
    uint32_t latency() const override { return uint32_t(fDsp.latency()); }

private:
    void update()
    {
        fDirty = false;
        fDsp.setParams(nullmeq::params([this](uint32_t i) { return fV[i]; }));
    }

    nullseq::StudioEqProcessor fDsp;
    double fV[nullmeq::kNumSliders];
    bool fDirty = false;
};

inline nulljsfx::Module* create() { return new MasterEqModule(); }

static const nulljsfx::ModuleDesc kDesc = { "master_eq", "Master EQ", "Essentials", nullmeq::kSliders,
                                            nullmeq::kNumSliders, create };

} // namespace master_eq
} // namespace nullrack
