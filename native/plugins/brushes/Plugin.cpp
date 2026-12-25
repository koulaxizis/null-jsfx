/*
 * NULL JSFX - Brushes (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * The parameters are the JSFX sliders. The MIDI of a block goes to the DSP at its frames, like
 * the JSFX's @block queue; the groove follows the host's transport in quarter notes from the
 * current meter section, as the JSFX's qn_pos - qn_org. Taps for the display: extra = the step
 * playing (-1 none), aux[0] the circle's phase, aux[1] the swirl's level, outLevel the peak.
 */

#include "NullPlugin.hpp"
#include "BrushesDSP.hpp"
#include "BrushesSliders.hpp"

START_NAMESPACE_DISTRHO

class PluginBrushes : public NullMultiPlugin
{
public:
    PluginBrushes()
        : NullMultiPlugin(nullbrushes::kSliders, nullbrushes::kNumParams)
    {
        init(getSampleRate());
    }

protected:
    const char* getLabel() const override { return "Brushes"; }
    const char* getDescription() const override
    {
        return "Brushes on a drum, synthesized: taps and swirls in two lanes, eight grooves that follow the "
               "host or your own pattern, played by MIDI too.";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'B', 'r', 'u'); }

    void valueChanged(uint32_t, double) override { update(); }

    void onActivate() override { init(getSampleRate()); }

    void sampleRateChanged(double newSampleRate) override { init(newSampleRate); }

    void process(const float**, float** outputs, uint32_t frames, const MidiEvent* midi, uint32_t midiCount) override
    {
        // the JSFX sends every message it receives on (midisend in @block); SysEx, which the
        // JSFX never sees, passes through there as well
        for (uint32_t i = 0; i < midiCount; ++i)
            writeMidiEvent(midi[i]);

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
        // where the current meter section began (Π14), as the JSFX's qn_org
        const double origin = fOrigin.update(tp.playing, double(tp.frame) / getSampleRate(), beatPos,
                                             tp.bbt.valid ? double(tp.bbt.beatsPerBar) : 0.0,
                                             tp.bbt.valid ? double(tp.bbt.beatType) : 0.0);
        // a transport start resets the voices, as the JSFX's null_tr() does (REAPER also resets the
        // CLAP itself there, Bible II.1)
        if (tp.playing && !fWasPlaying)
        {
            fDsp.reset();
            update();
        }
        fWasPlaying = tp.playing;

        uint32_t n = 0;
        for (uint32_t i = 0; i < midiCount && n < uint32_t(nullbrushes::kMaxEvents); ++i)
        {
            const MidiEvent& ev = midi[i];
            const uint8_t* d = ev.size > MidiEvent::kDataSize ? ev.dataExt : ev.data;
            if (ev.size >= 1 && ev.size <= 3 && d[0] >= 0x80 && d[0] < 0xF0)
                fEvents[n++] = { ev.frame, d[0], uint8_t(ev.size > 1 ? d[1] : 0), uint8_t(ev.size > 2 ? d[2] : 0) };
        }
        fDsp.beginBlock(fEvents, n, tp.playing, tempo, beatPos - origin);
        fDsp.process(outputs, frames);

        float pk = 0.0f;
        for (uint32_t i = 0; i < frames; ++i)
            pk = std::max(pk, std::max(std::fabs(outputs[0][i]), std::fabs(outputs[1][i])));
        taps.outLevel.store(pk, std::memory_order_relaxed);
        taps.extra.store(float(fDsp.step), std::memory_order_relaxed);
        taps.aux[0].store(float(fDsp.circle), std::memory_order_relaxed);
        taps.aux[1].store(float(fDsp.swirlLevel), std::memory_order_relaxed);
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
        double v[nullbrushes::kNumParams];
        for (uint32_t i = 0; i < nullbrushes::kNumParams; ++i)
            v[i] = nullbrushes::sliderValue(i, value(i));
        fDsp.setParams(v);
    }

    void update()
    {
        params();
        fDsp.update();
    }

    nullbrushes::Brushes fDsp;
    nullbrushes::MidiEv fEvents[nullbrushes::kMaxEvents];
    bool fWasPlaying = false;
    NullSectionOrigin fOrigin;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginBrushes)
};

Plugin* createPlugin()
{
    return new PluginBrushes();
}

END_NAMESPACE_DISTRHO
