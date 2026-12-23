/*
 * NULL JSFX - Visualizer (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "VisualizerSliders.hpp"

START_NAMESPACE_DISTRHO

class PluginVisualizer : public VisualizerBase
{
public:
    PluginVisualizer()
    {
        fDsp.setView(&view);
        fDsp.setSampleRate(getSampleRate());
        fDsp.reset();
    }

protected:
    const char* getLabel() const override { return "Visualizer"; }
    const char* getDescription() const override
    {
        return "A picture drawn from the sound (react, chaos, trails, symmetry, greys); the audio passes through untouched.";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'V', 'i', 's'); }

    // the sliders only change the picture (UI.cpp reads them)
    void valueChanged(uint32_t, double) override {}

    void onActivate() override
    {
        fDsp.setSampleRate(getSampleRate());
        fDsp.reset();
    }

    void sampleRateChanged(double newSampleRate) override { fDsp.setSampleRate(newSampleRate); }

    void process(const float** inputs, float** outputs, uint32_t frames) override
    {
        fDsp.process(inputs[0], inputs[1], outputs[0], outputs[1], frames);
    }

private:
    nullviz::Visualizer fDsp;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginVisualizer)
};

Plugin* createPlugin()
{
    return new PluginVisualizer();
}

END_NAMESPACE_DISTRHO
