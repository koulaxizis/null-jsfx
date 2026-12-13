/*
 * NULL JSFX - Ambi Decoder (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "AmbiDecoderPlugin.hpp"

START_NAMESPACE_DISTRHO

// the four inputs are one first-order Ambisonics bus; the patched VST3 wrapper gives a group
// with this symbol the ACN speaker arrangement (native/third_party/dpf/ambisonic-bus.patch)
static constexpr uint32_t kGroupAmbiX = 1;

class PluginAmbiDecoder : public AmbiDecoderBase
{
public:
    PluginAmbiDecoder()
    {
        init(getSampleRate());
    }

protected:
    const char* getLabel() const override { return "AmbiDecoder"; }
    const char* getDescription() const override
    {
        return "Decodes first-order Ambisonics (AmbiX) to speakers: Stereo, Quad, 5.1, 7.1 or 7.1.4 by "
               "AllRAD, with a Basic or max-rE decoder, a centre that can turn phantom and an LFE.";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'A', 'D', 'c'); }

    // the four inputs W Y Z X are one AmbiX bus; the twelve outputs are one bed, named as the JSFX pins
    void initAudioPort(bool input, uint32_t index, AudioPort& port) override
    {
        if (input)
        {
            port.groupId = kGroupAmbiX;
            port.name = nullad::kFoaNames[index];
            port.symbol = String("in_") + String(nullad::kFoaNames[index]).toLower();
            return;
        }
        port.name = nullad::kPinNames[index];
        port.symbol = String("out_") + String(nullad::kPinNames[index]).toLower();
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
        for (int k = 0; k < nullad::kPins; ++k)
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

    void update() { fDsp.setParams(value(0), value(1), value(2), value(3), value(4)); }

    nullad::AmbiDecoder fDsp;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginAmbiDecoder)
};

Plugin* createPlugin()
{
    return new PluginAmbiDecoder();
}

END_NAMESPACE_DISTRHO
