/*
 * NULL JSFX - Assisted Gate (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "NullPlugin.hpp"
#include "AssistedGateDSP.hpp"
#include "AssistedGateSliders.hpp"

START_NAMESPACE_DISTRHO

class PluginAssistedGate : public NullMultiPlugin
{
public:
    PluginAssistedGate()
        : NullMultiPlugin(nullassistedgate::kSliders, nullassistedgate::kNumSliders)
    {
        for (uint32_t i = 0; i < nullassistedgate::kNumSliders; ++i)
            fDsp.s[i] = nullassistedgate::sliderValue(i, value(i));
        fDsp.setSampleRate(getSampleRate());
    }

protected:
    const char* getLabel() const override { return "AssistedGate"; }
    const char* getDescription() const override
    {
        return "A gate that sets itself: Learn measures the noise floor, the hits and how often they come, then threshold, depth, hold and release follow the chosen target.";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'A', 'G', 't'); }

    void initAudioPort(bool input, uint32_t index, AudioPort& port) override
    {
        port.groupId = kPortGroupStereo;
        NullMultiPlugin::initAudioPort(input, index, port);
    }

    void valueChanged(uint32_t index, double v) override
    {
        fDsp.s[index] = nullassistedgate::sliderValue(index, v);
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
            for (uint32_t i = 8; i < nullassistedgate::kNumSliders; ++i)
                setOwnValue(i, float(fDsp.s[i]));
            taps.aux[1].store(taps.aux[1].load(std::memory_order_relaxed) + 1.0f, std::memory_order_release);
        }
        // for the interface: gain reduction, listening or not, how far, seconds heard, key level
        taps.gr.store(float(fDsp.reduction()), std::memory_order_relaxed);
        taps.aux[3].store(float(fDsp.keyLevel()), std::memory_order_relaxed);
        taps.aux[2].store(fDsp.learning() ? 1.0f : 0.0f, std::memory_order_relaxed);
        taps.extra.store(float(fDsp.progress()), std::memory_order_relaxed);
        taps.aux[0].store(float(fDsp.heard()), std::memory_order_relaxed);
    }

private:
    nullassistedgate::AssistedGateProcessor fDsp;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginAssistedGate)
};

Plugin* createPlugin()
{
    return new PluginAssistedGate();
}

END_NAMESPACE_DISTRHO
