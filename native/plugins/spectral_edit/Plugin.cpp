/*
 * NULL JSFX - Spectral Edit (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * The edit list is the state "edits" (SpectralEditPlugin.hpp), which the interface writes and
 * the host saves; the JSFX keeps the same list in @serialize. setState parses it off the audio
 * thread and hands it over through a Mailbox. The host's transport stands in for REAPER's play
 * position (frame / sample rate). Reports the 2047-sample FFT delay as latency (pdc_delay).
 */

#include "NullMailbox.hpp"
#include "SpectralEditPlugin.hpp"

#include <cstring>

START_NAMESPACE_DISTRHO

class PluginSpectralEdit : public SpectralEditBase
{
public:
    PluginSpectralEdit()
    {
        fDsp.setSampleRate(getSampleRate());
        update();
    }

protected:
    const char* getLabel() const override { return "SpectralEdit"; }
    const char* getDescription() const override
    {
        return "Turns rectangles of the spectrogram (time, frequency) up or down, as orOS Studio's spectral edits.";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'S', 'p', 'E'); }

    void valueChanged(uint32_t, double) override { update(); }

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

    void initState(uint32_t index, State& state) override
    {
        if (index != 0)
            return;
        state.key = "edits";
        state.label = "Edits";
        state.defaultValue = "";
    }

    void setState(const char* key, const char* value) override
    {
        if (std::strcmp(key, "edits") != 0)
            return;
        fBox.post(new std::vector<nullspedit::Edit>(nullspedit::decodeEdits(value)));
    }

    void process(const float** inputs, float** outputs, uint32_t frames) override
    {
        if (std::vector<nullspedit::Edit>* e = fBox.take())
        {
            fDsp.setEdits(e->data(), int(e->size()));
            fBox.giveBack(e);
        }
        const TimePosition& tp = getTimePosition();
        fDsp.beginBlock(tp.playing, double(tp.frame) / getSampleRate());
        // the spectrogram's input, by the item's sample index (the GFX's meter)
        const bool trk = fDsp.tracking();
        double v = fDsp.nextIndex();
        if (trk)
            for (uint32_t n = 0; n < frames; ++n, v += 1.0)
                if (v >= 0.0)
                    spec.ring[uint32_t(std::fmod(v, double(nullspedit::SpecTap::kLen)))] =
                    (inputs[0][n] + inputs[1][n]) * 0.5f;
        fDsp.process(inputs[0], inputs[1], outputs[0], outputs[1], frames);
        spec.rate.store(fDsp.rate(), std::memory_order_relaxed);
        spec.start.store(fDsp.restartIndex(), std::memory_order_relaxed);
        spec.last.store(trk ? v : fDsp.nextIndex(), std::memory_order_release);
        spec.tracking.store(trk, std::memory_order_release);
    }

private:
    void update()
    {
        double v[nullspedit::kNumSliders];
        for (uint32_t i = 0; i < nullspedit::kNumSliders; ++i)
            v[i] = jsfxValue(nullspedit::kSliders[i], value(i));
        fDsp.setParams(v);
        setLatency(nullspedit::EditProcessor::latency()); // the JSFX's pdc_delay
    }

    nullspedit::EditProcessor fDsp;
    nulljsfx::Mailbox<std::vector<nullspedit::Edit>> fBox;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginSpectralEdit)
};

Plugin* createPlugin()
{
    return new PluginSpectralEdit();
}

END_NAMESPACE_DISTRHO
