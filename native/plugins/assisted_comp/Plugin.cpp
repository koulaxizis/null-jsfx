/*
 * NULL JSFX - Assisted Comp (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "NullPlugin.hpp"
#include "NullMailbox.hpp"
#include "AssistedRefFile.hpp"

#include <cstring>
#include <mutex>
#include <string>
#include <utility>
#include "AssistedCompDSP.hpp"
#include "AssistedCompSliders.hpp"

START_NAMESPACE_DISTRHO

class PluginAssistedComp : public NullMultiPlugin
{
public:
    PluginAssistedComp()
        : NullMultiPlugin(nullassistedcomp::kSliders, nullassistedcomp::kNumSliders, 1)
    {
        for (uint32_t i = 0; i < nullassistedcomp::kNumSliders; ++i)
            fDsp.s[i] = nullassistedcomp::sliderValue(i, value(i));
        fDsp.setSampleRate(getSampleRate());
        fDsp.setReferenceFile(&fRefFile);
    }

protected:
    const char* getLabel() const override { return "AssistedComp"; }
    const char* getDescription() const override
    {
        return "A compressor that sets itself: Learn listens to the track, then threshold, ratio, attack, release and makeup follow the chosen target.";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'A', 'C', 'o'); }

    // inputs 1/2: the track (the main stereo bus, as before), inputs 3/4: the reference (since 4.3),
    // a separate port (JSFX pins 3/4) that Learn Reference listens to
    void initAudioPort(bool input, uint32_t index, AudioPort& port) override
    {
        if (input && index >= 2)
        {
            port.hints = kAudioPortIsSidechain;
            port.name = index == 2 ? "Reference Left" : "Reference Right";
            port.symbol = index == 2 ? "reference_left" : "reference_right";
            return;
        }
        port.groupId = kPortGroupStereo;
        NullMultiPlugin::initAudioPort(input, index, port);
    }

    void valueChanged(uint32_t index, double v) override
    {
        fDsp.s[index] = nullassistedcomp::sliderValue(index, v);
        fDsp.update();
    }

    void onActivate() override { fDsp.setSampleRate(getSampleRate()); }

    void sampleRateChanged(double newSampleRate) override { fDsp.setSampleRate(newSampleRate); }

    // (4.3) one state, "referencefile": the Reference File's path, which Learn Reference reads with
    // Reference From on File. It is read here, off the audio thread, and handed to process()
    // through the mailbox (AssistedRefFile.hpp)
    void initState(uint32_t index, State& state) override
    {
        if (index != 0)
            return;
        state.hints = kStateIsFilenamePath;
        state.key = "referencefile";
        state.defaultValue = "";
        state.label = "Reference File";
        state.description = "WAV file Learn Reference learns from when Reference From is File";
    }

    void setState(const char* key, const char* value) override
    {
        if (std::strcmp(key, "referencefile") != 0)
            return;
        auto* f = new nullassisted::RefFile();
        nullassisted::loadRefFile(value, *f);
        std::lock_guard<std::mutex> lock(fRefLock);
        fRefMail.post(f);
    }

    void process(const float** inputs, float** outputs, uint32_t frames) override
    {
        // (4.3) a new Reference File, swapped in between two Learn References
        if (!fDsp.feeding())
            if (nullassisted::RefFile* m = fRefMail.take())
            {
                std::swap(fRefFile, *m);
                fRefMail.giveBack(m);
            }
        bool learned = fDsp.block();
        learned = fDsp.process(inputs[0], inputs[1], outputs[0], outputs[1], frames,
#if DISTRHO_PLUGIN_NUM_INPUTS > 2
                                inputs[2], inputs[3]
#else
                                nullptr, nullptr
#endif
                                ) || learned;
        if (learned)
        {
            // Learn wrote its sliders (and set Learn back to Off), as the JSFX does; the
            // interface sees the count go up and tells the host
            setOwnValue(0, float(fDsp.s[0]));
            setOwnValue(1, float(fDsp.s[1])); // Source, when Auto Source set it
            for (uint32_t i = 8; i < nullassistedcomp::kNumSliders; ++i)
                setOwnValue(i, float(fDsp.s[i]));
            taps.aux[1].store(taps.aux[1].load(std::memory_order_relaxed) + 1.0f, std::memory_order_release);
        }
        // for the interface: gain reduction, listening or not, how far, and seconds heard
        taps.gr.store(float(fDsp.reduction()), std::memory_order_relaxed);
        taps.aux[2].store(fDsp.learning() ? 1.0f : 0.0f, std::memory_order_relaxed);
        taps.extra.store(float(fDsp.progress()), std::memory_order_relaxed);
        taps.aux[0].store(float(fDsp.heard()), std::memory_order_relaxed);
    }

private:
    nullassisted::RefFile fRefFile; // the Reference File in use (audio thread)
    nulljsfx::Mailbox<nullassisted::RefFile> fRefMail;
    std::mutex fRefLock; // setState() may come from more than one thread
    nullassistedcomp::AssistedCompProcessor fDsp;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginAssistedComp)
};

Plugin* createPlugin()
{
    return new PluginAssistedComp();
}

END_NAMESPACE_DISTRHO
