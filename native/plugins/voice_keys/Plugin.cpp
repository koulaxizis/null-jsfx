/*
 * NULL JSFX - Voice Keys (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * The parameters are slider2..slider12 of the JSFX. The word is the "sample" state, a file path
 * (the host saves it with the project): read, mixed to mono and its period measured off the
 * audio thread when it is set, handed to the DSP without a lock at the start of a block, as in
 * Granular. An empty or unreadable path plays the built-in word, as the JSFX does without a file.
 */

#include "VoiceKeysSliders.hpp"
#include "../sampler/SamplerRead.hpp"
#include "NullMailbox.hpp"

#include <cstring>
#include <string>

START_NAMESPACE_DISTRHO

class PluginVoiceKeys : public VoiceKeysPluginBase
{
public:
    PluginVoiceKeys()
        : VoiceKeysPluginBase(nullvk::kSliders, nullvk::kNumParams)
    {
        init(getSampleRate());
    }

protected:
    const char* getLabel() const override { return "VoiceKeys"; }
    const char* getDescription() const override
    {
        return "Voice instrument: a recorded word (your WAV or FLAC file, or a built-in sung word) played as a "
               "melody on the keys, in 8 characters: Natural, Robot, Whisper, Chipmunk, Giant, Choir, Radio and "
               "Vocoder.";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'V', 'K', 'y'); }

    void valueChanged(uint32_t, double) override { update(); }

    void onActivate() override { init(getSampleRate()); }

    void sampleRateChanged(double newSampleRate) override { init(newSampleRate); }

    void initState(uint32_t index, State& state) override
    {
        if (index != 0)
            return;
        state.hints = kStateIsFilenamePath;
        state.key = "sample";
        state.defaultValue = "";
        state.label = "Sample File";
        state.description = "WAV or FLAC file with the word to play (none: the built-in word)";
    }

    // the word: read, mixed to mono and measured off the audio thread, handed over to run()
    // without a lock
    void setState(const char* key, const char* value) override
    {
        if (std::strcmp(key, "sample") != 0)
            return;
        nullsmp::SampleFile file;
        nullsmp::readSample(value, file, nullvk::kMaxValues);
        Pending* p = new Pending();
        const int ch = file.channels;
        if (ch > 0 && file.sampleRate > 0 && file.data.size() >= size_t(4096 * ch))
        {
            p->data.assign(file.data.begin(), file.data.end()); // file_mem's values
            p->data.resize(p->data.size() - p->data.size() % size_t(ch));
            nullvk::mixToMono(p->data, ch);
            p->rate = file.sampleRate;
            p->period = nullvk::findPeriod(p->data.data(), double(p->data.size()), p->rate);
            nullvk::makeOverview(p->data.data(), double(p->data.size()), p->ov);
        }
        fFiles.post(p);
    }

    void process(const float**, float** outputs, uint32_t frames, const MidiEvent* midi, uint32_t midiCount) override
    {
        // the JSFX sends every message it receives on (midisend in @block); SysEx, which the
        // JSFX never sees, passes through there as well
        for (uint32_t i = 0; i < midiCount; ++i)
            writeMidiEvent(midi[i]);

        // a new file: the JSFX's update() after slider1 changed
        if (Pending* p = fFiles.take())
        {
            fDsp.setSample(p->data, p->rate, p->period); // the old data goes back in p, freed off the audio thread
            std::memcpy(overview, fDsp.fileOk() ? p->ov : fBuiltinOv, sizeof(overview));
            fFiles.giveBack(p);
            publish();
        }

        uint32_t n = 0;
        for (uint32_t i = 0; i < midiCount && n < uint32_t(nullvk::kMaxEvents); ++i)
        {
            const MidiEvent& ev = midi[i];
            const uint8_t* d = ev.size > MidiEvent::kDataSize ? ev.dataExt : ev.data;
            if (ev.size >= 1 && ev.size <= 3 && d[0] >= 0x80 && d[0] < 0xF0)
                fEvents[n++] = { ev.frame, d[0], uint8_t(ev.size > 1 ? d[1] : 0), uint8_t(ev.size > 2 ? d[2] : 0) };
        }
        fDsp.beginBlock(fEvents, n);
        fDsp.process(outputs[0], outputs[1], frames);

        // the voices for the display
        for (int i = 0; i < nullvk::kVoices; ++i)
        {
            const nullvk::VoiceKeys::Voice& v = fDsp.voice(i);
            voicePos[i] = v.on != 0 ? float(v.tpos) : -1.0f;
            voiceEnv[i] = float(v.env);
        }
    }

private:
    void init(double sr)
    {
        fDsp.setSampleRate(sr);
        update();
        // the built-in word's waveform, shown when no file plays
        const std::vector<double>& b = fDsp.builtin();
        nullvk::makeOverview(b.data(), double(b.size()), fBuiltinOv);
        if (!fDsp.fileOk())
            std::memcpy(overview, fBuiltinOv, sizeof(overview));
        publish();
    }

    void publish()
    {
        fileOk.store(fDsp.fileOk(), std::memory_order_relaxed);
        fileRate.store(float(fDsp.fileRate()), std::memory_order_relaxed);
        frames.store(float(fDsp.frames()), std::memory_order_relaxed);
        period.store(float(fDsp.wordPeriod()), std::memory_order_relaxed);
    }

    void update()
    {
        double v[nullvk::kNumParams];
        for (uint32_t i = 0; i < nullvk::kNumParams; ++i)
            v[i] = jsfxValue(nullvk::kSliders[i], value(i));
        fDsp.setParams(v);
    }

    nullvk::VoiceKeys fDsp;
    nullvk::MidiEv fEvents[nullvk::kMaxEvents];
    float fBuiltinOv[nullvk::kOverview] = {};

    // a loaded word on its way to run(): its mono values, rate, period and waveform
    struct Pending {
        std::vector<double> data;
        double rate = 0.0, period = 0.0;
        float ov[nullvk::kOverview] = {};
    };
    nulljsfx::Mailbox<Pending> fFiles;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginVoiceKeys)
};

Plugin* createPlugin()
{
    return new PluginVoiceKeys();
}

END_NAMESPACE_DISTRHO
