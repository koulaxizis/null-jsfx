/*
 * NULL JSFX - Scratch (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * With MIDI on, notes and the chosen CC reach the DSP at their frames; every MIDI message passes
 * through, as the JSFX's midisend does.
 */

#include "NullPlugin.hpp"
#include "ScratchDSP.hpp"
#include "ScratchSliders.hpp"

START_NAMESPACE_DISTRHO

class PluginScratch : public NullMultiPlugin
{
public:
    PluginScratch()
        : NullMultiPlugin(nullscratch::kSliders, nullscratch::kNumSliders)
    {
        fDsp.setSampleRate(getSampleRate());
        update();
    }

protected:
    const char* getLabel() const override { return "Scratch"; }
    const char* getDescription() const override
    {
        return "A record under your hand: hold it and move it to scratch, throw it back (backspin) or brake it, with platter inertia, the motor's return and MIDI control.";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'S', 'c', 'r'); }

    void valueChanged(uint32_t index, double) override
    {
        if (index == 4)
        {
            fDsp.setAction(v(4));
            taps.gr.store(float(fDsp.action()), std::memory_order_relaxed);
        }
        update();
    }

    void onActivate() override
    {
        fDsp.setSampleRate(getSampleRate());
        update();
    }

    void sampleRateChanged(double newSampleRate) override
    {
        fDsp.setSampleRate(newSampleRate);
        update();
    }

    void process(const float** inputs, float** outputs, uint32_t frames, const MidiEvent* midi, uint32_t midiCount) override
    {
        for (uint32_t i = 0; i < midiCount; ++i)
            writeMidiEvent(midi[i]); // every message passes through
        uint32_t mi = 0;
        for (uint32_t i = 0; i < frames; ++i)
        {
            for (; mi < midiCount && midi[mi].frame <= i; ++mi)
            {
                const uint8_t* d = midi[mi].size > MidiEvent::kDataSize ? midi[mi].dataExt : midi[mi].data;
                if (midi[mi].size >= 3)
                    fDsp.midi(d[0], d[1], d[2]);
            }
            double l = inputs[0][i], r = inputs[1][i];
            fDsp.processSample(l, r);
            outputs[0][i] = float(l);
            outputs[1][i] = float(r);
        }
        // for the interface: the Action latch the JSFX keeps in slider5 (the interface sets the
        // parameter back to Idle when it clears), and what the display draws
        taps.gr.store(float(fDsp.action()), std::memory_order_relaxed);
        taps.extra.store(float(fDsp.speed()), std::memory_order_relaxed);
        taps.aux[0].store(float(fDsp.state()), std::memory_order_relaxed);
        taps.aux[1].store(float(fDsp.phaseNo()), std::memory_order_relaxed);
        taps.aux[2].store(float(fDsp.latch()), std::memory_order_relaxed);
        taps.aux[3].store(float(fDsp.turn()), std::memory_order_relaxed);
        taps.aux[4].store(float(fDsp.handShare()), std::memory_order_relaxed);
        taps.aux[5].store(float(fDsp.playShare()), std::memory_order_relaxed);
        taps.aux[6].store(float(fDsp.behind()), std::memory_order_relaxed);
        taps.aux[7].store(float(fDsp.lengthSeconds()), std::memory_order_relaxed);
    }

private:
    double v(uint32_t i) const { return nullscratch::sliderValue(i, value(i)); }

    void update()
    {
        fDsp.setParams(nullscratch::paramsFrom([this](uint32_t i) { return v(i); }));
    }

    nullscratch::ScratchProcessor fDsp;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginScratch)
};

Plugin* createPlugin()
{
    return new PluginScratch();
}

END_NAMESPACE_DISTRHO
