/*
 * NULL JSFX - Foley (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * The parameters are the JSFX sliders. The MIDI of a block goes to the DSP at its frames, like
 * the JSFX's @block queue. Taps for the display: the output's peak every 10 ms into the scope
 * ring (as ng_tap in foley_gfx.jsfx), extra = the Intensity playing, aux[0] = 1 while the mod
 * wheel leads, outLevel the block's peak.
 */

#include "NullPlugin.hpp"
#include "FoleyDSP.hpp"
#include "FoleySliders.hpp"

START_NAMESPACE_DISTRHO

class PluginFoley : public NullMultiPlugin
{
public:
    PluginFoley()
        : NullMultiPlugin(nullfoley::kSliders, nullfoley::kNumParams)
    {
        init(getSampleRate());
    }

protected:
    const char* getLabel() const override { return "Foley"; }
    const char* getDescription() const override
    {
        return "Sound effects played live, synthesized: wind, rain, fire, a stream, whooshes and a "
               "typewriter, with Intensity on the mod wheel and notes that trigger them.";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'F', 'o', 'l'); }

    void valueChanged(uint32_t, double) override { update(); }

    void onActivate() override { init(getSampleRate()); }

    void sampleRateChanged(double newSampleRate) override { init(newSampleRate); }

    void process(const float**, float** outputs, uint32_t frames, const MidiEvent* midi, uint32_t midiCount) override
    {
        // the JSFX sends every message it receives on (midisend in @block); SysEx, which the
        // JSFX never sees, passes through there as well
        for (uint32_t i = 0; i < midiCount; ++i)
            writeMidiEvent(midi[i]);

        // a transport start resets the sound, as the JSFX's null_tr() does (REAPER also resets the
        // CLAP itself there, Bible II.1)
        const TimePosition& tp = getTimePosition();
        if (tp.playing && !fWasPlaying)
        {
            fDsp.reset();
            update();
        }
        fWasPlaying = tp.playing;

        uint32_t n = 0;
        for (uint32_t i = 0; i < midiCount && n < uint32_t(nullfoley::kMaxEvents); ++i)
        {
            const MidiEvent& ev = midi[i];
            const uint8_t* d = ev.size > MidiEvent::kDataSize ? ev.dataExt : ev.data;
            if (ev.size >= 1 && ev.size <= 3 && d[0] >= 0x80 && d[0] < 0xF0)
                fEvents[n++] = { ev.frame, d[0], uint8_t(ev.size > 1 ? d[1] : 0), uint8_t(ev.size > 2 ? d[2] : 0) };
        }
        fDsp.beginBlock(fEvents, n);
        fDsp.process(outputs, frames);

        // the display: the level every 10 ms (fo_pl, fo_pr, fo_n in foley_gfx.jsfx)
        const uint32_t len = uint32_t(std::max(1.0, std::floor(getSampleRate() / 100)));
        float pk = 0.0f;
        for (uint32_t i = 0; i < frames; ++i)
        {
            const float l = std::fabs(outputs[0][i]), r = std::fabs(outputs[1][i]);
            pk = std::max(pk, std::max(l, r));
            fPl = std::max(fPl, l);
            fPr = std::max(fPr, r);
            if (++fPn >= len)
            {
                taps.push(fPl, fPr);
                fPl = fPr = 0.0f;
                fPn = 0;
            }
        }
        taps.outLevel.store(pk, std::memory_order_relaxed);
        taps.extra.store(float(fDsp.intensity), std::memory_order_relaxed);
        taps.aux[0].store(fDsp.modWheel ? 1.0f : 0.0f, std::memory_order_relaxed);
    }

private:
    void init(double sr)
    {
        fDsp.setSampleRate(sr);
        params();
        fDsp.reset();
        fDsp.update();
    }

    void params()
    {
        double v[nullfoley::kNumParams];
        for (uint32_t i = 0; i < nullfoley::kNumParams; ++i)
            v[i] = nullfoley::sliderValue(i, value(i));
        fDsp.setParams(v);
    }

    void update()
    {
        params();
        fDsp.update();
    }

    nullfoley::Foley fDsp;
    nullfoley::MidiEv fEvents[nullfoley::kMaxEvents];
    bool fWasPlaying = false;
    float fPl = 0.0f, fPr = 0.0f;
    uint32_t fPn = 0;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginFoley)
};

Plugin* createPlugin()
{
    return new PluginFoley();
}

END_NAMESPACE_DISTRHO
