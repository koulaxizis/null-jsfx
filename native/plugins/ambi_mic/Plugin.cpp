/*
 * NULL JSFX - Ambi Mic (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "AmbiMicPlugin.hpp"

START_NAMESPACE_DISTRHO

// the four outputs are one first-order Ambisonics bus; the patched VST3 wrapper gives a group
// with this symbol the ACN speaker arrangement (native/third_party/dpf/ambisonic-bus.patch)
static constexpr uint32_t kGroupAmbiX = 1;

class PluginAmbiMic : public AmbiMicBase
{
public:
    PluginAmbiMic()
    {
        init(getSampleRate());
    }

protected:
    const char* getLabel() const override { return "AmbiMic"; }
    const char* getDescription() const override
    {
        return "Turns the four capsules of a tetrahedral microphone (A-format) into first-order Ambisonics "
               "(AmbiX): upright, upside down or endfire.";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'A', 'M', 'i'); }

    // the four capsules in, named as the JSFX pins (A-format is not an AmbiX bus); the four
    // outputs W Y Z X are one AmbiX bus
    void initAudioPort(bool input, uint32_t index, AudioPort& port) override
    {
        if (input)
        {
            port.name = nullam::kCapsuleNames[index];
            port.symbol = String("in_") + String(nullam::kCapsuleNames[index]).toLower();
            return;
        }
        port.groupId = kGroupAmbiX;
        port.name = nullam::kFoaNames[index];
        port.symbol = String("out_") + String(nullam::kFoaNames[index]).toLower();
    }

    void initPortGroup(uint32_t groupId, PortGroup& group) override
    {
        if (groupId == kGroupAmbiX)
        {
            group.name = "Ambisonics (AmbiX)";
            group.symbol = "ambix_foa";
            return;
        }
        NullMultiPlugin::initPortGroup(groupId, group);
    }

    void valueChanged(uint32_t, double) override { update(); }

    void onActivate() override { init(getSampleRate()); }

    void sampleRateChanged(double newSampleRate) override { init(newSampleRate); }

    void process(const float** inputs, float** outputs, uint32_t frames) override
    {
        fDsp.process(inputs, outputs, frames);
        for (int k = 0; k < 4; ++k)
        {
            float pk = 0.0f;
            for (uint32_t i = 0; i < frames; ++i)
                pk = std::max(pk, std::fabs(outputs[k][i]));
            if (pk > peak[k].load(std::memory_order_relaxed))
                peak[k].store(pk, std::memory_order_relaxed);
        }
    }

private:
    void init(double sr)
    {
        fDsp.setSampleRate(sr);
        update();
    }

    void update() { fDsp.setParams(value(0), value(1), value(2)); }

    nullam::AmbiMic fDsp;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginAmbiMic)
};

Plugin* createPlugin()
{
    return new PluginAmbiMic();
}

END_NAMESPACE_DISTRHO
