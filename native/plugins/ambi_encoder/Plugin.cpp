/*
 * NULL JSFX - Ambi Encoder (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "AmbiEncoderPlugin.hpp"

START_NAMESPACE_DISTRHO

// the four outputs are one first-order Ambisonics bus; the patched VST3 wrapper gives a group
// with this symbol the ACN speaker arrangement (native/third_party/dpf/ambisonic-bus.patch)
static constexpr uint32_t kGroupAmbiX = 1;

class PluginAmbiEncoder : public AmbiEncoderBase
{
public:
    PluginAmbiEncoder()
    {
        fDsp.setSampleRate(getSampleRate());
        update();
    }

protected:
    const char* getLabel() const override { return "AmbiEncoder"; }
    const char* getDescription() const override
    {
        return "Encodes a mono or stereo track into first-order Ambisonics (AmbiX, ACN/SN3D): azimuth, "
               "elevation, stereo width and spread.";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'A', 'E', 'n'); }

    // a stereo input; the four outputs W Y Z X are one AmbiX bus
    void initAudioPort(bool input, uint32_t index, AudioPort& port) override
    {
        if (input)
        {
            port.groupId = kPortGroupStereo;
            NullMultiPlugin::initAudioPort(input, index, port);
            return;
        }
        port.groupId = kGroupAmbiX;
        port.name = nullae::kFoaNames[index];
        port.symbol = String("out_") + String(nullae::kFoaNames[index]).toLower();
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

    void onActivate() override
    {
        fDsp.setSampleRate(getSampleRate());
        update();
    }

    void sampleRateChanged(double newSampleRate) override
    {
        fDsp.setSampleRate(newSampleRate);
        update();
    }

    void process(const float** inputs, float** outputs, uint32_t frames) override
    {
        double out[4];
        for (uint32_t i = 0; i < frames; ++i)
        {
            fDsp.processSample(inputs[0][i], inputs[1][i], out);
            for (int k = 0; k < 4; ++k)
                outputs[k][i] = float(out[k]);
        }
    }

private:
    void update()
    {
        fDsp.setParams(value(0), value(1), value(2), value(3), value(4), value(5));
        for (int k = 0; k < 4; ++k)
        {
            gainL[k].store(float(fDsp.gainL(k)), std::memory_order_relaxed);
            gainR[k].store(float(fDsp.gainR(k)), std::memory_order_relaxed);
        }
    }

    nullae::AmbiEncoder fDsp;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginAmbiEncoder)
};

Plugin* createPlugin()
{
    return new PluginAmbiEncoder();
}

END_NAMESPACE_DISTRHO
