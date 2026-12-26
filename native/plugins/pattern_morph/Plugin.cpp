/*
 * NULL JSFX - Pattern Morph (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * A MIDI effect: the audio passes through, the MIDI that comes in too (SysEx, which the JSFX
 * never sees, as well; note-ons only with Thru or while capturing), and patterns A and B, morphed
 * step by step, add notes on the host's beat (PatternMorph, pattern_morph.jsfx's @block and
 * @sample). The patterns are the "patterns" state, as the JSFX's @serialize: setState() decodes
 * it and hands it to process() without a lock; getState() reads the patterns in use from a
 * snapshot that process() writes after they change (a capture, Built-in, a loaded state).
 */

#include "PatternMorphSliders.hpp"
#include "NullMailbox.hpp"
#include "NullMidiNotes.hpp"

#include <cstring>

START_NAMESPACE_DISTRHO

class PluginPatternMorph : public PatternMorphPluginBase
{
public:
    PluginPatternMorph()
    {
        fDsp.setSampleRate(getSampleRate());
        update();
        fDsp.reset();
        publishPatterns();
    }

protected:
    const char* getLabel() const override { return "PatternMorph"; }
    const char* getDescription() const override
    {
        return "Two step patterns, A and B, captured from incoming MIDI (or built in), and Morph from one to "
               "the other step by step in an order Seed deals out.";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'P', 'M', 'r'); }

    void valueChanged(uint32_t, double) override { update(); }

    void onActivate() override
    {
        fDsp.setSampleRate(getSampleRate());
        fDsp.reset();
    }

    void sampleRateChanged(double newSampleRate) override { fDsp.setSampleRate(newSampleRate); }

    void initState(uint32_t index, State& state) override
    {
        if (index != 0)
            return;
        double a[nullpm::kPatternSize], b[nullpm::kPatternSize], v[nullpm::kStateSize];
        nullpm::builtinPatterns(a, b);
        std::memcpy(v, a, sizeof(a));
        std::memcpy(v + nullpm::kPatternSize, b, sizeof(b));
        state.hints = kStateIsOnlyForDSP;
        state.key = "patterns";
        state.label = "Patterns";
        state.defaultValue = String(nullpm::encode(v).c_str());
    }

    String getState(const char* key) const override
    {
        if (std::strcmp(key, "patterns") != 0)
            return String();
        double v[nullpm::kStateSize];
        fSnap.read(v);
        return String(nullpm::encode(v).c_str());
    }

    void setState(const char* key, const char* value) override
    {
        if (std::strcmp(key, "patterns") != 0)
            return;
        Saved* s = new Saved();
        if (!nullpm::decode(value, s->v))
        {
            delete s;
            return;
        }
        fMail.post(s);
    }

    void process(const float** inputs, float** outputs, uint32_t frames, const MidiEvent* midi, uint32_t midiCount) override
    {
        if (Saved* s = fMail.take())
        {
            fDsp.load(s->v);
            fMail.giveBack(s);
        }
        const TimePosition& tp = getTimePosition();
        const double tempo = tp.bbt.valid && tp.bbt.beatsPerMinute > 0.0 ? tp.bbt.beatsPerMinute : 120.0;
        const bool playing = tp.playing;
        double beat = 0.0;
        if (playing)
        {
            if (tp.bbt.valid && tp.bbt.ticksPerBeat > 0.0)
                beat = nullQuarterPosition(tp.bbt);
            else
                beat = double(tp.frame) / getSampleRate() * tempo / 60.0;
        }
        fDsp.begin(frames, playing, tempo, beat);
        for (uint32_t i = 0; i < midiCount; ++i)
            if (midi[i].size >= 1 && midi[i].size <= 3)
                fDsp.input(midi[i].frame, midi[i].data[0], midi[i].size > 1 ? midi[i].data[1] : 0,
                           midi[i].size > 2 ? midi[i].data[2] : 0);
        uint32_t sx = 0;
        auto sysexUpTo = [&](uint32_t frame) {
            for (; sx < midiCount; ++sx)
            {
                if (midi[sx].size <= 3)
                    continue;
                if (midi[sx].frame > frame)
                    break;
                writeMidiEvent(midi[sx]);
            }
        };
        auto send = [&](uint32_t ofs, int a, int b, int c) {
            sysexUpTo(ofs);
            MidiEvent ev {};
            ev.frame = ofs;
            ev.size = nulljsfx::MidiNotes::size(a);
            ev.data[0] = uint8_t(a);
            ev.data[1] = uint8_t(b);
            ev.data[2] = uint8_t(c);
            ev.dataExt = nullptr;
            writeMidiEvent(ev);
        };
        for (uint32_t i = 0; i < frames; ++i)
            fDsp.processSample(send);
        sysexUpTo(frames);
        for (int c = 0; c < 2; ++c)
            if (outputs[c] != inputs[c])
                std::memmove(outputs[c], inputs[c], sizeof(float) * frames);

        if (fDsp.changed() != fPublished)
            publishPatterns();
        for (int p = 0; p < 3; ++p)
            for (int i = 0; i < nullpm::kSteps; ++i)
                counts[p][i] = float(fDsp.count(p, i));
        curStep.store(fDsp.currentStep(), std::memory_order_relaxed);
        capState.store(fDsp.captureState(), std::memory_order_relaxed);
        capTarget.store(fDsp.captureTarget(), std::memory_order_relaxed);
        capStep.store(fDsp.captureStep(), std::memory_order_relaxed);
        running.store(fDsp.running(), std::memory_order_relaxed);
        done.store(fDsp.done(), std::memory_order_release);
    }

private:
    void update()
    {
        fDsp.setParams(nullpm::paramsFrom([this](uint32_t i) { return nullpm::sliderValue(i, value(i)); }));
    }

    void publishPatterns()
    {
        double v[nullpm::kStateSize];
        fDsp.save(v);
        fSnap.write(v);
        fPublished = fDsp.changed();
    }

    // the patterns in use, for getState() off the audio thread (a sequence lock: odd while the
    // audio thread writes; every value is a whole number below 2^18, exact in a float)
    struct Snapshot {
        std::atomic<uint32_t> seq { 0 };
        std::atomic<float> v[nullpm::kStateSize] = {};

        void write(const double* x) noexcept
        {
            seq.fetch_add(1, std::memory_order_acq_rel);
            for (int i = 0; i < nullpm::kStateSize; ++i)
                v[i].store(float(x[i]), std::memory_order_relaxed);
            seq.fetch_add(1, std::memory_order_release);
        }
        void read(double* x) const noexcept
        {
            for (int tries = 0; tries < 1000; ++tries)
            {
                const uint32_t a = seq.load(std::memory_order_acquire);
                if (a & 1u)
                    continue;
                for (int i = 0; i < nullpm::kStateSize; ++i)
                    x[i] = double(v[i].load(std::memory_order_relaxed));
                std::atomic_thread_fence(std::memory_order_acquire);
                if (seq.load(std::memory_order_relaxed) == a)
                    return;
            }
        }
    };

    struct Saved {
        double v[nullpm::kStateSize] = {};
    };

    nullpm::PatternMorph fDsp;
    Snapshot fSnap;
    uint32_t fPublished = 0;
    nulljsfx::Mailbox<Saved> fMail;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginPatternMorph)
};

Plugin* createPlugin()
{
    return new PluginPatternMorph();
}

END_NAMESPACE_DISTRHO
