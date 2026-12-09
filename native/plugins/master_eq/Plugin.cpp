/*
 * NULL JSFX - Master EQ (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Reports the linear-phase latency (the JSFX's pdc_delay, 5120 samples, 0 at zero latency). For
 * the display: the mono input and output go into the analyzer ring (EqAnalyzer.hpp).
 */

#include "NullPlugin.hpp"
#include "MasterEqDSP.hpp"
#include "MasterEqPlugin.hpp"

START_NAMESPACE_DISTRHO

class PluginMasterEq : public MasterEqBase
{
public:
    PluginMasterEq()
    {
        fDsp.setSampleRate(getSampleRate());
        update();
    }

protected:
    const char* getLabel() const override { return "MasterEQ"; }
    const char* getDescription() const override
    {
        return "A four-band mastering EQ, linear phase by default: bells, shelves, cuts up to 96 dB/oct, notch and "
               "band pass, each on stereo, mid, side, left or right, with auto gain. Studio EQ's sound in a Rack slot.";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'M', 'E', 'q'); }

    // Every slider change only marks the EQ dirty: process() redesigns once per block, after all
    // of the block's changes (the JSFX runs @slider once for them too). update() reads every
    // slider, so one call gives what the last of several calls gave, bit for bit.
    void valueChanged(uint32_t, double) override { fDirty = true; }

    void onActivate() override
    {
        fDsp.setSampleRate(getSampleRate());
        update();
        analyzer.sampleRate.store(float(getSampleRate()), std::memory_order_relaxed);
    }

    void sampleRateChanged(double newSampleRate) override
    {
        fDsp.setSampleRate(newSampleRate);
        update();
        analyzer.sampleRate.store(float(newSampleRate), std::memory_order_relaxed);
    }

    void process(const float** inputs, float** outputs, uint32_t frames) override
    {
        if (fDirty)
            update();
        for (uint32_t i = 0; i < frames; ++i)
        {
            double l = inputs[0][i], r = inputs[1][i];
            const float pre = float((l + r) * 0.5);
            fDsp.processSample(l, r);
            outputs[0][i] = float(l);
            outputs[1][i] = float(r);
            analyzer.push(pre, float((l + r) * 0.5));
        }
    }

private:
    void update()
    {
        fDirty = false;
        fDsp.setParams(nullmeq::params([this](uint32_t i) { return nullmeq::sliderValue(i, value(i)); }));
        setLatency(fDsp.latency()); // pdc_delay
    }

    nullseq::StudioEqProcessor fDsp;
    bool fDirty = false;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginMasterEq)
};

Plugin* createPlugin()
{
    return new PluginMasterEq();
}

END_NAMESPACE_DISTRHO
