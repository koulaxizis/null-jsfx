/*
 * NULL JSFX - Ambi HOA Decoder (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "AmbiHoaDecoderPlugin.hpp"

#include <cmath>

START_NAMESPACE_DISTRHO

// the 16 inputs are one third-order Ambisonics bus; the patched VST3 wrapper gives a group
// with this symbol the third-order ACN speaker arrangement (native/third_party/dpf/ambisonic-bus.patch)
static constexpr uint32_t kGroupAmbiX = 0;  // the only group: its id must be 0 (CMakeLists.txt, ambisonic-bus.patch)

class PluginAmbiHoaDecoder : public AmbiHoaDecoderBase
{
public:
    PluginAmbiHoaDecoder() { init(getSampleRate()); }

protected:
    const char* getLabel() const override { return "AmbiHoaDecoder"; }
    const char* getDescription() const override
    {
        return "Decodes Ambisonics of order 1 to 3 (AmbiX, 16 channels) to speakers: Stereo, Quad, 5.1, "
               "7.1, 7.1.4 or 9.1.6 by AllRAD with max-rE, and an LFE send.";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'H', '3', 'D'); }

    // the 16 inputs are one AmbiX bus; the 16 outputs are the bed, named as the JSFX pins
    void initAudioPort(bool input, uint32_t index, AudioPort& port) override
    {
        if (input)
        {
            port.groupId = kGroupAmbiX;
            port.name = nullhd::kHoaNames[index];
            port.symbol = String("in_acn") + String(int(index));
            return;
        }
        port.name = nullhd::kBedNames[index];
        port.symbol = String("out_") + String(nullhd::kBedNames[index]).toLower();
    }

    void initPortGroup(uint32_t groupId, PortGroup& group) override
    {
        if (groupId == kGroupAmbiX)
        {
            group.name = "Ambisonics (AmbiX, 3rd order)";
            group.symbol = "ambix_hoa3";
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
        double x[16];
        for (uint32_t n = 0; n < frames; ++n)
        {
            for (int c = 0; c < 16; ++c)
                x[c] = inputs[c][n];
            field.write(x);
        }
        for (uint32_t k = 0; k < nullhd::kPins; ++k)
        {
            float pk = 0.0f;
            for (uint32_t n = 0; n < frames; ++n)
                pk = std::max(pk, std::fabs(outputs[k][n]));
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

    void update()
    {
        double s[nullhd::kNumSliders];
        for (uint32_t i = 0; i < nullhd::kNumSliders; ++i)
            s[i] = value(i);
        fDsp.setParams(s);
    }

    nullhd::AmbiHoaDecoder fDsp;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginAmbiHoaDecoder)
};

Plugin* createPlugin()
{
    return new PluginAmbiHoaDecoder();
}

END_NAMESPACE_DISTRHO
