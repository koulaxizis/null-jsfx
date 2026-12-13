/*
 * NULL JSFX - Assisted Monitor Correction (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "AssistedMonitorCorrectionPlugin.hpp"

START_NAMESPACE_DISTRHO

class PluginAssistedMonitorCorrection : public AssistedMonitorCorrectionBase
{
public:
    PluginAssistedMonitorCorrection()
    {
        for (uint32_t i = 0; i < nullassistedmc::kNumSliders; ++i)
            fDsp.s[i] = nullassistedmc::sliderValue(i, value(i));
        fDsp.setSampleRate(getSampleRate());
    }

protected:
    const char* getLabel() const override { return "AssistedMonitorCorrection"; }
    const char* getDescription() const override
    {
        return "Measures the speakers with a sweep and a microphone at the listening position, then corrects them with an EQ by fixed rules (beta).";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'A', 'M', 'c'); }

    void initAudioPort(bool input, uint32_t index, AudioPort& port) override
    {
        port.groupId = kPortGroupStereo;
        NullMultiPlugin::initAudioPort(input, index, port);
    }

    void valueChanged(uint32_t index, double v) override
    {
        fDsp.s[index] = nullassistedmc::sliderValue(index, v);
        fDsp.update();
    }

    void onActivate() override { setRate(getSampleRate()); }

    void sampleRateChanged(double newSampleRate) override { setRate(newSampleRate); }

    void process(const float** inputs, float** outputs, uint32_t frames) override
    {
        bool changed = fDsp.block();
        bool passEnded = fDsp.process(inputs[0], inputs[1], outputs[0], outputs[1], frames);
        if (changed || passEnded)
        {
            // Learn wrote its sliders (and set Learn back to Off, Mode to Mute), as the JSFX does;
            // the interface sees the count go up and tells the host
            setOwnValue(0, float(fDsp.s[0]));
            setOwnValue(6, float(fDsp.s[6]));
            for (uint32_t i = 8; i < nullassistedmc::kNumSliders; ++i)
                setOwnValue(i, float(fDsp.s[i]));
            publish();
            taps.aux[1].store(taps.aux[1].load(std::memory_order_relaxed) + 1.0f, std::memory_order_release);
        }
        // for the interface: measuring or not, which speaker, how far, the last result, the level
        taps.aux[2].store(fDsp.learning() ? 1.0f : 0.0f, std::memory_order_relaxed);
        taps.aux[3].store(float(fDsp.channel()), std::memory_order_relaxed);
        taps.aux[4].store(float(fDsp.status()), std::memory_order_relaxed);
        taps.aux[5].store(fDsp.both() ? 1.0f : 0.0f, std::memory_order_relaxed);
        taps.extra.store(float(fDsp.progress()), std::memory_order_relaxed);
        taps.aux[0].store(float(fDsp.preamp()), std::memory_order_relaxed);
    }

private:
    void setRate(double sr)
    {
        fDsp.setSampleRate(sr);
        publish();
    }

    void publish()
    {
        for (int c = 0; c < 2; ++c)
        {
            for (int k = 0; k < nullassistedmc::kMaxBands; ++k)
                resp[c][k].store(k < fDsp.bands() ? float(fDsp.response(c, k)) : 0.0f, std::memory_order_relaxed);
            positions[c].store(fDsp.positions(c), std::memory_order_release);
        }
    }

    nullassistedmc::AssistedMonitorCorrectionProcessor fDsp;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginAssistedMonitorCorrection)
};

Plugin* createPlugin()
{
    return new PluginAssistedMonitorCorrection();
}

END_NAMESPACE_DISTRHO
