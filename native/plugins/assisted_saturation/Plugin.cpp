/*
 * NULL JSFX - Assisted Saturation (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "NullPlugin.hpp"
#include "AssistedSaturationDSP.hpp"
#include "AssistedSaturationSliders.hpp"

START_NAMESPACE_DISTRHO

class PluginAssistedSaturation : public NullMultiPlugin
{
public:
    PluginAssistedSaturation()
        : NullMultiPlugin(nullassistedsaturation::kSliders, nullassistedsaturation::kNumSliders)
    {
        for (uint32_t i = 0; i < nullassistedsaturation::kNumSliders; ++i)
            fDsp.s[i] = nullassistedsaturation::sliderValue(i, value(i));
        fDsp.setSampleRate(getSampleRate());
    }

protected:
    const char* getLabel() const override { return "AssistedSaturation"; }
    const char* getDescription() const override
    {
        return "A saturation that sets itself: Learn measures how loud, how peaky and how bright the track is, then the drive, the colour, the tone and the mix follow the chosen target.";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'A', 'S', 't'); }

    void initAudioPort(bool input, uint32_t index, AudioPort& port) override
    {
        port.groupId = kPortGroupStereo;
        NullMultiPlugin::initAudioPort(input, index, port);
    }

    void valueChanged(uint32_t index, double v) override
    {
        fDsp.s[index] = nullassistedsaturation::sliderValue(index, v);
        fDsp.update();
    }

    void onActivate() override { fDsp.setSampleRate(getSampleRate()); }

    void sampleRateChanged(double newSampleRate) override { fDsp.setSampleRate(newSampleRate); }

    void process(const float** inputs, float** outputs, uint32_t frames) override
    {
        bool learned = fDsp.block();
        learned = fDsp.process(inputs[0], inputs[1], outputs[0], outputs[1], frames) || learned;
        if (learned)
        {
            // Learn wrote its sliders (and set Learn back to Off), as the JSFX does; the
            // interface sees the count go up and tells the host
            setOwnValue(0, float(fDsp.s[0]));
            setOwnValue(1, float(fDsp.s[1])); // Source, when Auto Source set it
            for (uint32_t i = 9; i < nullassistedsaturation::kNumSliders; ++i)
                setOwnValue(i, float(fDsp.s[i]));
            taps.aux[1].store(taps.aux[1].load(std::memory_order_relaxed) + 1.0f, std::memory_order_release);
        }
        // for the interface: how far the peaks come down, listening or not, how far, seconds heard
        taps.gr.store(float(fDsp.reduction()), std::memory_order_relaxed);
        taps.aux[2].store(fDsp.learning() ? 1.0f : 0.0f, std::memory_order_relaxed);
        taps.extra.store(float(fDsp.progress()), std::memory_order_relaxed);
        taps.aux[0].store(float(fDsp.heard()), std::memory_order_relaxed);
    }

private:
    nullassistedsaturation::AssistedSaturationProcessor fDsp;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginAssistedSaturation)
};

Plugin* createPlugin()
{
    return new PluginAssistedSaturation();
}

END_NAMESPACE_DISTRHO
