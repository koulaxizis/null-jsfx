/*
 * NULL JSFX - Loop Mix (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * The parameters are slider5..slider17 of the JSFX. The loops are the "loop_a".."loop_d" states,
 * file paths (the host saves them with the project): read off the audio thread when one is set,
 * handed to the DSP without a lock at the start of a block, like Sampler's file. An empty or
 * unreadable path leaves that loop empty; with none at all the built-in loops play, as the JSFX
 * does. The pattern follows the host's transport in quarter notes from the current meter
 * section, as the JSFX's qn_pos - qn_org. Taps for the display: extra = the slice playing (-1
 * none), aux[0] its reroll block, aux[1] the MIDI variation, aux[2] the number of loops that
 * play, aux[3..6] which, aux[7] 1 with the built-in loops, aux[8..11] 1 for a loop with a file,
 * outLevel the peak.
 */

#include "NullPlugin.hpp"
#include "LoopMixDSP.hpp"
#include "LoopMixSliders.hpp"
#include "../sampler/SamplerRead.hpp"
#include "NullMailbox.hpp"

#include <cstring>
#include <string>

START_NAMESPACE_DISTRHO

class PluginLoopMix : public NullMultiPlugin
{
public:
    PluginLoopMix()
        : NullMultiPlugin(nullloopmix::kSliders, nullloopmix::kNumSliders, 4)
    {
        init(getSampleRate());
    }

protected:
    const char* getLabel() const override { return "Loop Mix"; }
    const char* getDescription() const override
    {
        return "Remixes up to four loops of the same tempo by slices, in time with the host: variation, "
               "shuffle, density, reverse, repeat and octave chances from a seed, new patterns live from MIDI.";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'L', 'm', 'x'); }

    void valueChanged(uint32_t, double) override { update(); }

    void onActivate() override { init(getSampleRate()); }

    void sampleRateChanged(double newSampleRate) override { init(newSampleRate); }

    void initState(uint32_t index, State& state) override
    {
        if (index >= 4)
            return;
        static const char* const kLabels[4] = { "Loop A", "Loop B", "Loop C", "Loop D" };
        state.hints = kStateIsFilenamePath;
        state.key = nullloopmix::kStateKeys[index];
        state.defaultValue = "";
        state.label = kLabels[index];
        state.description = "WAV or FLAC loop (none: empty; with no loop at all the built-in ones play)";
    }

    // a loop file: read and converted off the audio thread, handed over to run() without a lock
    void setState(const char* key, const char* value) override
    {
        for (int k = 0; k < 4; ++k)
        {
            if (std::strcmp(key, nullloopmix::kStateKeys[k]) != 0)
                continue;
            nullsmp::SampleFile file;
            nullsmp::readSample(value, file, nullloopmix::kMaxValues);
            Pending* p = new Pending();
            p->data.swap(file.data); // file_mem's values
            p->channels = p->data.empty() ? 0 : file.channels;
            p->path = value ? value : "";
            fFiles[k].post(p);
        }
    }

    void process(const float** inputs, float** outputs, uint32_t frames, const MidiEvent* midi, uint32_t midiCount) override
    {
        // the JSFX sends every message it receives on (midisend in @block); SysEx, which the
        // JSFX never sees, passes through there as well
        for (uint32_t i = 0; i < midiCount; ++i)
            writeMidiEvent(midi[i]);

        // a new file: the JSFX's @slider after a file slider changed
        for (int k = 0; k < 4; ++k)
            if (Pending* p = fFiles[k].take())
            {
                fDsp.setLoop(k, p->data, p->channels, p->path); // the old data goes back in p, freed off the audio thread
                fFiles[k].giveBack(p);
            }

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
        // a transport start starts the pattern again, as the JSFX's null_tr() does (REAPER also
        // resets the CLAP itself there, Bible II.1)
        if (tp.playing && !fWasPlaying)
        {
            fDsp.reset();
            update();
        }
        fWasPlaying = tp.playing;

        uint32_t n = 0;
        for (uint32_t i = 0; i < midiCount && n < uint32_t(nullloopmix::kMaxEvents); ++i)
        {
            const MidiEvent& ev = midi[i];
            const uint8_t* d = ev.size > MidiEvent::kDataSize ? ev.dataExt : ev.data;
            if (ev.size >= 1 && ev.size <= 3 && d[0] >= 0x80 && d[0] < 0xF0)
                fEvents[n++] = { ev.frame, d[0], uint8_t(ev.size > 1 ? d[1] : 0), uint8_t(ev.size > 2 ? d[2] : 0) };
        }
        fDsp.beginBlock(fEvents, n, tp.playing, tempo, beatPos - origin);
        fDsp.process(inputs[0], inputs[1], outputs[0], outputs[1], frames);

        float pk = 0.0f;
        for (uint32_t i = 0; i < frames; ++i)
            pk = std::max(pk, std::max(std::fabs(outputs[0][i]), std::fabs(outputs[1][i])));
        taps.outLevel.store(pk, std::memory_order_relaxed);
        taps.extra.store(float(fDsp.step), std::memory_order_relaxed);
        taps.aux[0].store(float(fDsp.block), std::memory_order_relaxed);
        taps.aux[1].store(float(fDsp.in.vr), std::memory_order_relaxed);
        taps.aux[2].store(float(fDsp.in.nl), std::memory_order_relaxed);
        for (int k = 0; k < 4; ++k)
        {
            taps.aux[3 + k].store(float(fDsp.in.li[k]), std::memory_order_relaxed);
            taps.aux[8 + k].store(fDsp.loaded(k) ? 1.0f : 0.0f, std::memory_order_relaxed);
        }
        taps.aux[7].store(fDsp.builtin ? 1.0f : 0.0f, std::memory_order_relaxed);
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
        double v[nullloopmix::kNumParams];
        for (uint32_t i = 0; i < nullloopmix::kNumSliders; ++i)
            v[i] = nullloopmix::sliderValue(i, value(i));
        fDsp.setParams(v);
    }

    void update()
    {
        params();
        fDsp.update();
    }

    nullloopmix::LoopMix fDsp;
    nullloopmix::MidiEv fEvents[nullloopmix::kMaxEvents];
    bool fWasPlaying = false;
    NullSectionOrigin fOrigin;

    // a loaded loop on its way to run(): the file_mem values, the channels (0: none), the path
    struct Pending {
        std::vector<float> data;
        int channels = 0;
        std::string path;
    };
    nulljsfx::Mailbox<Pending> fFiles[4];

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginLoopMix)
};

Plugin* createPlugin()
{
    return new PluginLoopMix();
}

END_NAMESPACE_DISTRHO
