/*
 * NULL JSFX - Looper as a Rack module: drives nulllooper::Looper as plugins/looper/Plugin.cpp does
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullModule.hpp"
#include "../../looper/LooperDSP.hpp"
#include "../../looper/LooperSliders.hpp"

namespace nullrack {
namespace looper {

class LooperModule final : public nulljsfx::Module {
public:
    LooperModule()
    {
        for (uint32_t i = 0; i < nulllooper::kNumSliders; ++i)
            fV[i] = nulllooper::kSliders[i].def;
    }

    // as Plugin.cpp's onActivate: the Rack resets its modules where REAPER resets the plugin (a
    // transport start); the loop stays unless the sample rate changed
    void setSampleRate(double sr) override
    {
        if (sr != fSr)
        {
            fSr = sr;
            fDsp.setSampleRate(sr);
        }
        else
            fDsp.reset();
        update();
    }

    void setValue(uint32_t index, float v) override
    {
        if (index >= nulllooper::kNumSliders)
            return;
        fV[index] = DISTRHO::jsfxValue(nulllooper::kSliders[index], v);
        update();
    }

    void process(const float* inL, const float* inR, float* outL, float* outR, uint32_t frames,
                 const nulljsfx::ModuleTime& time) override
    {
        // the host tempo when it reports one (the Rack passes no time signature: 4/4), and no
        // MIDI: Mode is the slot's value alone
        if (time.valid && time.tempo > 0.0)
            fDsp.setTime(time.tempo, 4, 4);
        fDsp.process(inL, inR, outL, outR, frames, nullptr, 0);
    }

private:
    void update()
    {
        nulllooper::Params p;
        p.mode = fV[0];
        p.length = fV[1];
        p.feedback = fV[2];
        p.loopDb = fV[3];
        p.dryDb = fV[4];
        p.reverse = fV[5];
        p.speed = fV[6];
        p.fadeMs = fV[7];
        p.midi = fV[8];
        fDsp.setParams(p);
    }

    nulllooper::Looper fDsp;
    double fV[nulllooper::kNumSliders];
    double fSr = 0;
};

inline nulljsfx::Module* create() { return new LooperModule(); }

static const nulljsfx::ModuleDesc kDesc = { "looper", "Looper", "Advanced", nulllooper::kSliders,
                                            nulllooper::kNumSliders, create };

} // namespace looper
} // namespace nullrack
