/*
 * NULL JSFX - Ambi Binaural (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "NullPlugin.hpp"
#include "AmbiBinauralDSP.hpp"
#include "AmbiBinauralSliders.hpp"

START_NAMESPACE_DISTRHO

// the four inputs are one first-order Ambisonics bus; the patched VST3 wrapper gives a group
// with this symbol the ACN speaker arrangement (native/third_party/dpf/ambisonic-bus.patch)
static constexpr uint32_t kGroupAmbiX = 1;

class PluginAmbiBinaural : public NullMultiPlugin
{
public:
    PluginAmbiBinaural()
        : NullMultiPlugin(nullab::kSliders, nullab::kNumSliders)
    {
        init(getSampleRate());
    }

protected:
    const char* getLabel() const override { return "AmbiBinaural"; }
    const char* getDescription() const override
    {
        return "Plays first-order Ambisonics (AmbiX) on headphones: eight virtual speakers placed by a "
               "spherical-head model, with a Basic or max-rE decoder and a room.";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'A', 'B', 'i'); }

    // the four inputs W Y Z X are one AmbiX bus; a stereo output
    void initAudioPort(bool input, uint32_t index, AudioPort& port) override
    {
        if (!input)
        {
            port.groupId = kPortGroupStereo;
            NullMultiPlugin::initAudioPort(input, index, port);
            return;
        }
        port.groupId = kGroupAmbiX;
        port.name = nullab::kFoaNames[index];
        port.symbol = String("in_") + String(nullab::kFoaNames[index]).toLower();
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
        fDsp.process(inputs, outputs[0], outputs[1], frames);
    }

private:
    void init(double sr)
    {
        fDsp.setSampleRate(sr);
        update();
    }

    void update() { fDsp.setParams(value(0), value(1), value(2), value(3)); }

    nullab::AmbiBinaural fDsp;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginAmbiBinaural)
};

Plugin* createPlugin()
{
    return new PluginAmbiBinaural();
}

END_NAMESPACE_DISTRHO
