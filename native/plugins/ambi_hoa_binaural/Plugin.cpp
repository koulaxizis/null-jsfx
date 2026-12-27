/*
 * NULL JSFX - Ambi HOA Binaural (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "AmbiHoaBinauralPlugin.hpp"

START_NAMESPACE_DISTRHO

// the 16 inputs are one third-order Ambisonics bus; the patched VST3 wrapper gives a group with
// this symbol the third-order ACN speaker arrangement (native/third_party/dpf/ambisonic-bus.patch)
static constexpr uint32_t kGroupAmbiX = 1;
static constexpr uint32_t kCentre = 12;

class PluginAmbiHoaBinaural : public AmbiHoaBinauralBase
{
public:
    PluginAmbiHoaBinaural() { init(getSampleRate()); }

protected:
    const char* getLabel() const override { return "AmbiHoaBinaural"; }
    const char* getDescription() const override
    {
        return "Plays Ambisonics of order 1 to 3 (AmbiX, 16 channels) on headphones: virtual speakers "
               "placed by a spherical-head model, with head tracking from MIDI CC.";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'H', '3', 'B'); }

    // the 16 inputs are one AmbiX bus; a stereo output
    void initAudioPort(bool input, uint32_t index, AudioPort& port) override
    {
        if (!input)
        {
            port.groupId = kPortGroupStereo;
            NullMultiPlugin::initAudioPort(input, index, port);
            return;
        }
        port.groupId = kGroupAmbiX;
        port.name = nullhb::kHoaNames[index];
        port.symbol = String("in_acn") + String(int(index));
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
        fDsp.process(inputs, outputs[0], outputs[1], frames);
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
        double s[nullhb::kNumSliders];
        for (uint32_t i = 0; i < nullhb::kNumSliders; ++i)
            s[i] = value(i);
        fDsp.setParams(s);
        const int n = fDsp.speakers();
        for (int i = 0; i < n; ++i)
        {
            az[i].store(float(fDsp.speakerAz(i)), std::memory_order_relaxed);
            el[i].store(float(fDsp.speakerEl(i)), std::memory_order_relaxed);
        }
        speakers.store(n, std::memory_order_release);
    }

    nullhb::AmbiHoaBinaural fDsp;
    bool fCentreOn = false;   // Centre is on and this step was already done
    double fCentreLeft = 0;   // samples until Centre goes back to Off by itself

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginAmbiHoaBinaural)
};

Plugin* createPlugin()
{
    return new PluginAmbiHoaBinaural();
}

END_NAMESPACE_DISTRHO
