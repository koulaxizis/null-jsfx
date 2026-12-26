/*
 * NULL JSFX - Ambi Rotator (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "AmbiRotatorPlugin.hpp"

START_NAMESPACE_DISTRHO

// the four inputs and the four outputs are each one first-order Ambisonics bus; the patched VST3
// wrapper gives a group with this symbol the ACN speaker arrangement
// (native/third_party/dpf/ambisonic-bus.patch)
static constexpr uint32_t kGroupAmbiX = 0;
static constexpr uint32_t kCentre = 14;

class PluginAmbiRotator : public AmbiRotatorBase
{
public:
    PluginAmbiRotator() { init(getSampleRate()); }

protected:
    const char* getLabel() const override { return "AmbiRotator"; }
    const char* getDescription() const override
    {
        return "Turns, tilts and mirrors a first-order Ambisonics field (yaw, pitch, roll) and converts "
               "between AmbiX and FuMa, with head tracking from MIDI CC.";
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

    void valueChanged(uint32_t index, double) override
    {
        if (index != kCentre)
            update();
    }

    void onActivate() override { init(getSampleRate()); }

    void sampleRateChanged(double newSampleRate) override { init(newSampleRate); }

    void process(const float** inputs, float** outputs, uint32_t frames, const MidiEvent* midi, uint32_t midiCount) override
    {
        // the JSFX's @block: every message passes on, the tracker's CC set the head's pose
        for (uint32_t i = 0; i < midiCount; ++i)
        {
            writeMidiEvent(midi[i]);
            if (midi[i].size == 3)
                fDsp.midi(midi[i].data[0], midi[i].data[1], midi[i].data[2]);
        }
        // Centre, as Feedback Finder's Clear: it acts on the step to Set and goes back to Off
        // after a quarter second of audio (a host that sets it reads it back first)
        bool centre = false;
        if (value(kCentre) >= 0.5)
        {
            if (!fCentreOn)
            {
                centre = true;
                fCentreOn = true;
                fCentreLeft = 0.25 * getSampleRate();
            }
            else if ((fCentreLeft -= frames) <= 0.0)
            {
                setOwnValue(kCentre, 0.0f);
                fCentreOn = false;
            }
        }
        else
            fCentreOn = false;
        fDsp.blockStart(centre);
        fDsp.process(inputs, outputs, frames);
        yaw.store(float(fDsp.builtYaw()), std::memory_order_relaxed);
        pitch.store(float(fDsp.builtPitch()), std::memory_order_relaxed);
        roll.store(float(fDsp.builtRoll()), std::memory_order_relaxed);
    }

private:
    void init(double sr)
    {
        fDsp.setSampleRate(sr);
        update();
    }

    void update()
    {
        fDsp.setTracking(value(7), value(8), value(9), value(10), value(11), value(12), value(13));
        fDsp.setParams(value(0), value(1), value(2), value(3), value(4), value(5), value(6));
    }

    nullar::AmbiRotator fDsp;
    bool fCentreOn = false;   // Centre is on and this step was already done
    double fCentreLeft = 0;   // samples until Centre goes back to Off by itself

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginAmbiRotator)
};

Plugin* createPlugin()
{
    return new PluginAmbiRotator();
}

END_NAMESPACE_DISTRHO
