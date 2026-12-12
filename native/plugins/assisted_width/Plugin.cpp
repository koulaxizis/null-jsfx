/*
 * NULL JSFX - Assisted Width (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "NullPlugin.hpp"
#include "AssistedWidthDSP.hpp"
#include "AssistedWidthSliders.hpp"

START_NAMESPACE_DISTRHO

class PluginAssistedWidth : public NullMultiPlugin
{
public:
    PluginAssistedWidth()
        : NullMultiPlugin(nullassistedwidth::kSliders, nullassistedwidth::kNumSliders)
    {
        for (uint32_t i = 0; i < nullassistedwidth::kNumSliders; ++i)
            fDsp.s[i] = nullassistedwidth::sliderValue(i, value(i));
        fDsp.setSampleRate(getSampleRate());
    }

protected:
    const char* getLabel() const override { return "AssistedWidth"; }
    const char* getDescription() const override
    {
        return "A stereo width that sets itself: Learn measures how wide the lows, mids and highs are, then the side of each band moves toward the chosen target while the mono sum stays as it is.";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'A', 'W', 'd'); }

    // inputs 1/2: the track (the main stereo bus, as before), inputs 3/4: the reference (since 4.3),
    // a separate port (JSFX pins 3/4) that Learn Reference listens to
    void initAudioPort(bool input, uint32_t index, AudioPort& port) override
    {
        if (input && index >= 2)
        {
            port.hints = kAudioPortIsSidechain;
            port.name = index == 2 ? "Reference Left" : "Reference Right";
            port.symbol = index == 2 ? "reference_left" : "reference_right";
            return;
        }
        port.groupId = kPortGroupStereo;
        NullMultiPlugin::initAudioPort(input, index, port);
    }

    void valueChanged(uint32_t index, double v) override
    {
        fDsp.s[index] = nullassistedwidth::sliderValue(index, v);
        fDsp.update();
    }

    void onActivate() override { fDsp.setSampleRate(getSampleRate()); }

    void sampleRateChanged(double newSampleRate) override { fDsp.setSampleRate(newSampleRate); }

    void process(const float** inputs, float** outputs, uint32_t frames) override
    {
        bool learned = fDsp.block();
        learned = fDsp.process(inputs[0], inputs[1], outputs[0], outputs[1], frames,
#if DISTRHO_PLUGIN_NUM_INPUTS > 2
                                inputs[2], inputs[3]
#else
                                nullptr, nullptr
#endif
                                ) || learned;
        if (learned)
        {
            // Learn wrote its sliders (and set Learn back to Off), as the JSFX does; the
            // interface sees the count go up and tells the host
            setOwnValue(0, float(fDsp.s[0]));
            setOwnValue(1, float(fDsp.s[1])); // Source, when Auto Source set it
            for (uint32_t i = 8; i < nullassistedwidth::kNumSliders; ++i)
                setOwnValue(i, float(fDsp.s[i]));
            taps.aux[1].store(taps.aux[1].load(std::memory_order_relaxed) + 1.0f, std::memory_order_release);
        }
        // for the interface: listening or not (to the reference), how far, and seconds heard
        taps.aux[2].store(fDsp.learning() ? 1.0f : 0.0f, std::memory_order_relaxed);
        taps.aux[3].store(fDsp.learningReference() ? 1.0f : 0.0f, std::memory_order_relaxed);
        taps.extra.store(float(fDsp.progress()), std::memory_order_relaxed);
        taps.aux[0].store(float(fDsp.heard()), std::memory_order_relaxed);
    }

private:
    nullassistedwidth::AssistedWidthProcessor fDsp;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginAssistedWidth)
};

Plugin* createPlugin()
{
    return new PluginAssistedWidth();
}

END_NAMESPACE_DISTRHO
