/*
 * NULL JSFX - Ambi HOA Encoder (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "AmbiHoaEncoderPlugin.hpp"

START_NAMESPACE_DISTRHO

// the 16 outputs are one third-order Ambisonics bus; the patched VST3 wrapper gives a group with
// this symbol the third-order ACN speaker arrangement (native/third_party/dpf/ambisonic-bus.patch)
static constexpr uint32_t kGroupAmbiX = 1;

class PluginAmbiHoaEncoder : public AmbiHoaEncoderBase
{
public:
    PluginAmbiHoaEncoder()
    {
        fDsp.setSampleRate(getSampleRate());
        update();
    }

protected:
    const char* getLabel() const override { return "AmbiHoaEncoder"; }
    const char* getDescription() const override
    {
        return "Encodes a mono or stereo track into Ambisonics of order 1 to 3 (AmbiX, ACN/SN3D, 16 "
               "channels): azimuth, elevation, stereo width and spread.";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'H', '3', 'E'); }

    // a stereo input; the 16 outputs are one AmbiX bus
    void initAudioPort(bool input, uint32_t index, AudioPort& port) override
    {
        if (input)
        {
            port.groupId = kPortGroupStereo;
            NullMultiPlugin::initAudioPort(input, index, port);
            return;
        }
        port.groupId = kGroupAmbiX;
        port.name = nullhe::kHoaNames[index];
        port.symbol = String("out_acn") + String(int(index));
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
        double out[16];
        for (uint32_t i = 0; i < frames; ++i)
        {
            fDsp.processSample(inputs[0][i], inputs[1][i], out);
            for (int k = 0; k < 16; ++k)
                outputs[k][i] = float(out[k]);
        }
    }

private:
    void update()
    {
        double s[nullhe::kNumSliders];
        for (uint32_t i = 0; i < nullhe::kNumSliders; ++i)
            s[i] = value(i);
        fDsp.setParams(s);
        for (int k = 0; k < 16; ++k)
        {
            gainL[k].store(float(fDsp.gainL(k)), std::memory_order_relaxed);
            gainR[k].store(float(fDsp.gainR(k)), std::memory_order_relaxed);
        }
    }

    nullhe::AmbiHoaEncoder fDsp;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginAmbiHoaEncoder)
};

Plugin* createPlugin()
{
    return new PluginAmbiHoaEncoder();
}

END_NAMESPACE_DISTRHO
