/*
 * NULL JSFX - PitchCorrection as a Rack module: drives nullpitchcorrection::PitchCorrectionProcessor as plugins/pitch_correction/Plugin.cpp does
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullModule.hpp"
#include "../../pitch_correction/PitchCorrectionDSP.hpp"
#include "../../pitch_correction/PitchCorrectionSliders.hpp"

#include <cmath>

namespace nullrack {
namespace pitch_correction {

class PitchCorrectionModule final : public nulljsfx::Module {
public:
    PitchCorrectionModule()
    {
        for (uint32_t i = 0; i < nullpitchcorrection::kNumSliders; ++i)
            fV[i] = DISTRHO::sliderDecimal(nullpitchcorrection::kSliders[i].def);
    }

    void setSampleRate(double sr) override
    {
        fDsp.setSampleRate(sr);
        update();
    }

    void setValue(uint32_t index, float v) override
    {
        if (index >= nullpitchcorrection::kNumSliders)
            return;
        fV[index] = DISTRHO::jsfxValue(nullpitchcorrection::kSliders[index], v);
        update();
    }

    void process(const float* inL, const float* inR, float* outL, float* outR, uint32_t frames,
                 const nulljsfx::ModuleTime&) override
    {
        // as Plugin.cpp's run(), without its pitch-history display
        for (uint32_t i = 0; i < frames; ++i)
        {
            double l = inL[i], r = inR[i];
            fDsp.processSample(l, r);
            outL[i] = float(l);
            outR[i] = float(r);
        }
    }

    // as Plugin.cpp's setLatency: pdc_delay = lat
    uint32_t latency() const override { return fDsp.latency(); }

private:
    void update()
    {
        // the Rack has no MIDI: Target MIDI holds no note and tunes to Key + Scale (No Note Dry: dry)
        fDsp.setParams(int(std::lround(fV[0])), nullpitchcorrection::scaleIndex(fV[1], fV[10]), fV[2], fV[3], double(std::lround(fV[4])), fV[5],
                       fV[6], fV[7] >= 0.5f, std::round(double(fV[8]) * 10.0) / 10.0, fV[9], fV[11] >= 0.5f);
    }

    nullpitchcorrection::PitchCorrectionProcessor fDsp;
    double fV[nullpitchcorrection::kNumSliders];
};

inline nulljsfx::Module* create() { return new PitchCorrectionModule(); }

static const nulljsfx::ModuleDesc kDesc = { "pitch_correction", "Pitch Correction", "Advanced", nullpitchcorrection::kSliders,
                                            nullpitchcorrection::kNumSliders, create };

} // namespace pitch_correction
} // namespace nullrack
