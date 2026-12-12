/*
 * NULL JSFX - Ambi Rotator (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "NullPlugin.hpp"
#include "AmbiRotatorDSP.hpp"
#include "AmbiRotatorSliders.hpp"

START_NAMESPACE_DISTRHO

// the four inputs and the four outputs are each one first-order Ambisonics bus; the patched VST3
// wrapper gives a group with this symbol the ACN speaker arrangement
// (native/third_party/dpf/ambisonic-bus.patch)
static constexpr uint32_t kGroupAmbiX = 1;

class PluginAmbiRotator : public NullMultiPlugin
{
public:
    PluginAmbiRotator()
        : NullMultiPlugin(nullar::kSliders, nullar::kNumSliders)
    {
        init(getSampleRate());
    }

protected:
    const char* getLabel() const override { return "AmbiRotator"; }
    const char* getDescription() const override
    {
        return "Turns, tilts and mirrors a first-order Ambisonics field (yaw, pitch, roll) and converts "
               "between AmbiX and FuMa.";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'A', 'R', 'o'); }

    // the four inputs and the four outputs W Y Z X are each one AmbiX bus
    void initAudioPort(bool input, uint32_t index, AudioPort& port) override
    {
        port.groupId = kGroupAmbiX;
        port.name = nullar::kFoaNames[index];
        port.symbol = String(input ? "in_" : "out_") + String(nullar::kFoaNames[index]).toLower();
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
    }

private:
    void init(double sr)
    {
        fDsp.setSampleRate(sr);
        update();
    }

    void update()
    {
        fDsp.setParams(value(0), value(1), value(2), value(3), value(4), value(5), value(6));
    }

    nullar::AmbiRotator fDsp;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginAmbiRotator)
};

Plugin* createPlugin()
{
    return new PluginAmbiRotator();
}

END_NAMESPACE_DISTRHO
