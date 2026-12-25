/*
 * NULL JSFX - Looper (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * MIDI notes C1 D1 E1 F1 G1 set the mode at their frames under MIDI Control, and every MIDI
 * message passes through as the JSFX's midisend does. The loop stays across onActivate() (REAPER
 * resets the plugin at every Play, as the JSFX's null_tr() at a transport start) unless the
 * sample rate changed.
 */

#include "LooperPlugin.hpp"

START_NAMESPACE_DISTRHO

class PluginLooper : public LooperBase
{
public:
    PluginLooper()
    {
        dsp.setSampleRate(getSampleRate());
        fSr = getSampleRate();
        update();
    }

protected:
    const char* getLabel() const override { return "Looper"; }
    const char* getDescription() const override
    {
        return "A phrase looper: record, overdub and play a loop of free length or 1 to 8 bars, reversed or at half or double speed, from the parameter or MIDI notes.";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'L', 'o', 'p'); }

    void valueChanged(uint32_t, double) override { update(); }

    void onActivate() override
    {
        if (getSampleRate() != fSr)
        {
            fSr = getSampleRate();
            dsp.setSampleRate(fSr);
        }
        else
            dsp.reset();
        update();
    }

    void sampleRateChanged(double newSampleRate) override
    {
        fSr = newSampleRate;
        dsp.setSampleRate(newSampleRate);
        update();
    }

    void process(const float** inputs, float** outputs, uint32_t frames, const MidiEvent* midi, uint32_t midiCount) override
    {
        const TimePosition& tp = getTimePosition();
        if (tp.bbt.valid)
            dsp.setTime(tp.bbt.beatsPerMinute, tp.bbt.beatsPerBar, tp.bbt.beatType);
        uint32_t n = 0;
        for (uint32_t i = 0; i < midiCount; ++i)
        {
            const MidiEvent& ev = midi[i];
            writeMidiEvent(ev); // every message passes through
            const uint8_t* d = ev.size > MidiEvent::kDataSize ? ev.dataExt : ev.data;
            if (ev.size >= 3 && n < kMaxMidi)
                fMidi[n++] = { ev.frame, d[0], d[1], d[2] };
        }
        dsp.process(inputs[0], inputs[1], outputs[0], outputs[1], frames, fMidi, n);
        // for the interface: the state, and the loop's position
        taps.gr.store(float(dsp.state()), std::memory_order_relaxed);
        taps.extra.store(float(dsp.position()), std::memory_order_relaxed);
    }

private:
    static constexpr uint32_t kMaxMidi = 256;

    void update()
    {
        nulllooper::Params p;
        p.mode = value(0);
        p.length = value(1);
        p.feedback = value(2);
        p.loopDb = value(3);
        p.dryDb = value(4);
        p.reverse = value(5);
        p.speed = value(6);
        p.fadeMs = value(7);
        p.midi = value(8);
        dsp.setParams(p);
    }

    double fSr = 0;
    nulllooper::MidiMsg fMidi[kMaxMidi];

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginLooper)
};

Plugin* createPlugin()
{
    return new PluginLooper();
}

END_NAMESPACE_DISTRHO
