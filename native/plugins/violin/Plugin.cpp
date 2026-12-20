/*
 * NULL JSFX - Violin (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * The parameters are the JSFX sliders. For the display: aux[0] = the note sounding (-1 for
 * none), aux[1] = the bow (0..1).
 */

#include "NullPlugin.hpp"
#include "ViolinDSP.hpp"
#include "ViolinSliders.hpp"

START_NAMESPACE_DISTRHO

class PluginViolin : public NullMultiPlugin
{
public:
    PluginViolin()
        : NullMultiPlugin(nullviolin::kSliders, nullviolin::kNumParams)
    {
        fDsp.setSampleRate(getSampleRate());
        update();
    }

protected:
    const char* getLabel() const override { return "Violin"; }
    const char* getDescription() const override
    {
        return "A solo violin by physical modelling (a bowed waveguide), monophonic with glide, vibrato and ornaments, the bow from velocity, the mod wheel, breath CC, aftertouch or expression.";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'V', 'l', 'n'); }

    void valueChanged(uint32_t, double) override { update(); }

    void onActivate() override
    {
        fDsp.setSampleRate(getSampleRate());
        fDsp.setParams(fLast);
    }

    void sampleRateChanged(double newSampleRate) override
    {
        fDsp.setSampleRate(newSampleRate);
        update();
    }

    void process(const float**, float** outputs, uint32_t frames, const MidiEvent* midi, uint32_t midiCount) override
    {
        // the JSFX sends every message it receives on (midisend in @block); SysEx, which the
        // JSFX never sees, passes through there as well
        for (uint32_t i = 0; i < midiCount; ++i)
            writeMidiEvent(midi[i]);

        uint32_t n = 0;
        for (uint32_t i = 0; i < midiCount && n < uint32_t(nullviolin::kMaxEvents); ++i)
        {
            const MidiEvent& ev = midi[i];
            if (ev.size < 1 || ev.size > 3)
                continue;
            fEvents[n++] = { ev.frame, double(ev.data[0]), ev.size > 1 ? double(ev.data[1]) : 0.0,
                             ev.size > 2 ? double(ev.data[2]) : 0.0 };
        }
        fDsp.beginBlock(fEvents, n);
        fDsp.process(outputs[0], outputs[1], frames);

        taps.aux[0].store(float(fDsp.noteNow()), std::memory_order_relaxed);
        taps.aux[1].store(float(fDsp.bowNow()), std::memory_order_relaxed);
    }

private:
    void update()
    {
        for (uint32_t i = 0; i < nullviolin::kNumParams; ++i)
            fLast[i] = jsfxValue(nullviolin::kSliders[i], value(i));
        fDsp.setParams(fLast);
    }

    nullviolin::Violin fDsp;
    nullviolin::MidiEv fEvents[nullviolin::kMaxEvents];
    double fLast[nullviolin::kNumParams] = {};

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginViolin)
};

Plugin* createPlugin()
{
    return new PluginViolin();
}

END_NAMESPACE_DISTRHO
