/*
 * NULL JSFX - Changes (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * A MIDI effect: the audio passes through, the MIDI goes through ChangesProcessor (changes.jsfx's
 * @block). SysEx, which the JSFX never sees, passes through at its frame. For the display:
 * extra = the current step, aux[0..7] = the notes sounding on Lead Channel (16 notes per value,
 * as bits).
 */

#include "NullPlugin.hpp"
#include "ChangesDSP.hpp"
#include "ChangesSliders.hpp"
#include "NullMidiTaps.hpp"

START_NAMESPACE_DISTRHO

class PluginChanges : public NullMultiPlugin
{
public:
    PluginChanges()
        : NullMultiPlugin(nullchanges::kSliders, nullchanges::kNumSliders)
    {
        reset(getSampleRate());
    }

protected:
    const char* getLabel() const override { return "Changes"; }
    const char* getDescription() const override
    {
        return "MIDI effect: one octave of keys plays the steps of a chord progression, generated from a seed or picked from a list, with its bass; three octaves of lead zones play only notes that fit the current chord (chord tones, guide tones, pentatonic, blues, the mode, bebop, tensions, Greek dromoi), each on its own channel.";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'C', 'h', 'g'); }

    void valueChanged(uint32_t, double) override { update(); }

    void onActivate() override { reset(getSampleRate()); }

    void sampleRateChanged(double newSampleRate) override { reset(newSampleRate); }

    void process(const float** inputs, float** outputs, uint32_t frames, const MidiEvent* midi, uint32_t midiCount) override
    {
        for (int c = 0; c < 2; ++c)
            if (outputs[c] != inputs[c])
                std::memmove(outputs[c], inputs[c], sizeof(float) * frames);
        fDsp.begin();
        for (uint32_t i = 0; i < midiCount; ++i)
            if (midi[i].size >= 1 && midi[i].size <= 3)
                fDsp.input(midi[i].frame, midi[i].data[0], midi[i].size > 1 ? midi[i].data[1] : 0,
                           midi[i].size > 2 ? midi[i].data[2] : 0);
        nullmidi::sendMidi(*this, fDsp, frames, midi, midiCount);
        const int lch = fDsp.leadChannel();
        for (int g = 0; g < 8; ++g)
        {
            uint32_t on = 0;
            for (int i = 0; i < 16; ++i)
                if (fDsp.sounding(lch * 128 + g * 16 + i))
                    on |= 1u << i;
            taps.aux[g].store(float(on), std::memory_order_relaxed);
        }
        taps.extra.store(float(fDsp.current()), std::memory_order_relaxed);
    }

private:
    // @init then @slider
    void reset(double sr)
    {
        fDsp.setSampleRate(sr);
        fDsp.reset();
        update();
    }

    void update()
    {
        nullchanges::Params p;
        p.key = iv(0);
        p.mood = iv(1);
        p.prog = iv(2);
        p.seed = iv(3);
        p.len = iv(4);
        p.cplx = iv(5);
        p.modal = iv(6);
        p.ext = iv(7);
        p.voicing = iv(8);
        p.coct = iv(9);
        p.strumMs = std::round(value(10));
        p.sdir = iv(11);
        p.bass = iv(12);
        p.rule[0] = iv(13);
        p.rule[1] = iv(14);
        p.rule[2] = iv(15);
        p.dromos = iv(16);
        p.loct = iv(17);
        p.land = iv(18);
        p.follow = iv(19);
        p.bright = iv(20);
        p.ckeys = iv(21);
        p.lkeys = iv(22);
        p.cch = iv(23) - 1;
        p.bch = iv(24) - 1;
        p.lch = iv(25) - 1;
        fDsp.setParams(p);
    }

    int iv(uint32_t i) const { return int(std::lround(value(i))); }

    nullchanges::ChangesProcessor fDsp;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginChanges)
};

Plugin* createPlugin()
{
    return new PluginChanges();
}

END_NAMESPACE_DISTRHO
