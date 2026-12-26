/*
 * NULL JSFX - Riff (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * A MIDI effect: the audio passes through, the MIDI goes through RiffProcessor (riff.jsfx's
 * @block). SysEx, which the JSFX never sees, passes through at its frame. For the display:
 * extra = 1 + the step playing (0 = no riff), aux[0] = 1 + the leading key, aux[1] = 1 + the
 * note sounding (0 = none), aux[2] = the mutations made since the pattern was generated.
 * The edited pattern (Edit, 4.5; the JSFX's @serialize) is the state "pattern" (encodeEdits in
 * RiffDSP.hpp), which the interface sets with each edit.
 */

#include "NullPlugin.hpp"
#include "RiffDSP.hpp"
#include "RiffSliders.hpp"
#include "NullMidiTaps.hpp"

#include <atomic>
#include <cstring>

START_NAMESPACE_DISTRHO

class PluginRiff : public NullMultiPlugin
{
public:
    PluginRiff()
        : NullMultiPlugin(nullriff::kSliders, nullriff::kNumSliders, 1)
    {
        reset(getSampleRate());
    }

protected:
    void initState(uint32_t index, State& state) override
    {
        if (index != 0)
            return;
        state.hints = kStateIsOnlyForDSP;
        state.key = "pattern";
        state.label = "Edited pattern";
        state.description = "The edited pattern (Edit), saved with the project";
        state.defaultValue = "";
    }

    void setState(const char* key, const char* value) override
    {
        if (std::strcmp(key, "pattern") != 0)
            return;
        nullriff::Edits e;
        if (value[0] != '\0' && !nullriff::decodeEdits(value, e))
            return;
        fPending = e;
        fPendingReady.store(true, std::memory_order_release);
    }

    const char* getLabel() const override { return "Riff"; }
    const char* getDescription() const override
    {
        return "MIDI effect: holding a key plays a tempo-synced riff generated from a seed, in the chosen key and scale and starting from the key held, with density, steps, rate, octave range, note length, accents, velocity range, variation, a rhythm lock, Mutate, Legato and a Held Chord pitch source.";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'R', 'i', 'f'); }

    void valueChanged(uint32_t, double) override { update(); }

    void onActivate() override { reset(getSampleRate()); }

    void sampleRateChanged(double newSampleRate) override { reset(newSampleRate); }

    void process(const float** inputs, float** outputs, uint32_t frames, const MidiEvent* midi, uint32_t midiCount) override
    {
        for (int c = 0; c < 2; ++c)
            if (outputs[c] != inputs[c])
                std::memmove(outputs[c], inputs[c], sizeof(float) * frames);

        const TimePosition& tp = getTimePosition();
        const double tempo = tp.bbt.valid && tp.bbt.beatsPerMinute > 0.0 ? tp.bbt.beatsPerMinute : 120.0;
        double beatPos = 0.0;
        if (tp.playing)
        {
            if (tp.bbt.valid && tp.bbt.ticksPerBeat > 0.0)
                beatPos = nullQuarterPosition(tp.bbt);
            else
                beatPos = double(tp.frame) / getSampleRate() * tempo / 60.0;
        }
        if (fPendingReady.exchange(false, std::memory_order_acquire))
            fDsp.setEdits(fPending);
        fDsp.begin(tempo, tp.playing, beatPos);
        for (uint32_t i = 0; i < midiCount; ++i)
            if (midi[i].size >= 1 && midi[i].size <= 3)
                fDsp.input(midi[i].frame, midi[i].data[0], midi[i].size > 1 ? midi[i].data[1] : 0,
                           midi[i].size > 2 ? midi[i].data[2] : 0);
        nullmidi::sendMidi(*this, fDsp, frames, midi, midiCount);
        taps.extra.store(float(fDsp.step() + 1), std::memory_order_relaxed);
        taps.aux[0].store(float(fDsp.root() + 1), std::memory_order_relaxed);
        taps.aux[1].store(float(fDsp.sounding() + 1), std::memory_order_relaxed);
        taps.aux[2].store(float(fDsp.mutations()), std::memory_order_relaxed);
    }

private:
    // @init then @slider
    void reset(double sr)
    {
        fDsp.setSampleRate(sr);
        fDsp.reset();
        update();
    }

    int iv(uint32_t i) const { return int(std::lround(value(i))); }

    void update()
    {
        nullriff::Params p;
        p.key = iv(0);
        // Dromos, when not Off, stands in for Scale (as riff.jsfx)
        p.scale = value(16) >= 0.5f ? 11 + iv(16) : iv(1);
        p.seed = iv(2);
        p.dens = double(iv(3)) / 100.0;
        p.steps = iv(4);
        p.rate = iv(5);
        p.octs = iv(6);
        p.nlen = double(iv(7)) / 100.0;
        p.lock = iv(8);
        p.vrng = double(iv(9)) / 100.0;
        p.acc = double(iv(10)) / 100.0;
        p.vari = double(iv(11)) / 100.0;
        p.mut = double(iv(12)) / 100.0;
        p.mevery = nullriff::everyCycles(iv(13));
        p.leg = iv(14) != 0;
        p.chord = iv(15) != 0;
        p.edit = iv(17) != 0;
        p.rot = int(std::floor(double(value(18)) + 0.5)); // floor(slider19 + 0.5)
        p.fol = int(std::floor(double(value(19)) + 0.5));
        p.fsplit = iv(20);
        p.fch = iv(21) - 1;
        fDsp.setParams(p);
    }

    nullriff::RiffProcessor fDsp;
    nullriff::Edits fPending;
    std::atomic<bool> fPendingReady { false };

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginRiff)
};

Plugin* createPlugin()
{
    return new PluginRiff();
}

END_NAMESPACE_DISTRHO
