/*
 * NULL JSFX - Assisted Feedback Suppressor (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "AssistedFeedbackSuppressorSliders.hpp"

START_NAMESPACE_DISTRHO

class PluginAssistedFeedbackSuppressor : public AssistedFeedbackSuppressorBase
{
public:
    PluginAssistedFeedbackSuppressor()
    {
        for (uint32_t i = 0; i < nullafs::kNumSliders; ++i)
            fS[i] = value(i);
        fDsp.setView(&view);
        fDsp.setSampleRate(getSampleRate());
        fDsp.setParams(fS);
    }

protected:
    const char* getLabel() const override { return "AssistedFeedbackSuppressor"; }
    const char* getDescription() const override
    {
        return "Finds the frequencies that ring in a ring-out (Learn) or during the show (Live) and puts narrow notches "
               "on them by fixed rules (beta).";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'A', 'F', 's'); }

    void initAudioPort(bool input, uint32_t index, AudioPort& port) override
    {
        port.groupId = kPortGroupStereo;
        NullMultiPlugin::initAudioPort(input, index, port);
    }

    void valueChanged(uint32_t index, double v) override
    {
        // as the JSFX's @slider (Clear acts in process, as in @block)
        fS[index] = v;
        if (index != 9)
            fDsp.setParams(fS);
    }

    // REAPER activates the plugin again at Play, Record and a render (a reset): the JSFX's
    // null_tr() at a transport start
    void onActivate() override { fDsp.transportStart(fS); }

    void sampleRateChanged(double newSampleRate) override { setRate(newSampleRate); }

    void process(const float** inputs, float** outputs, uint32_t frames) override
    {
        // the JSFX's @block. Clear acts once, on the step to Live or All, and goes back to Off
        // after a quarter second of audio (a host that sets Clear reads it back first, as
        // clap-validator's param-set-events does); the interface sees the count go up, sets
        // Clear back at once and tells the host. What Clear All writes into the Learned sliders
        // plays at once, as in the JSFX, but the host sees it when Clear is back at Off, so a
        // host that sets every parameter and reads them back finds what it set.
        double s[nullafs::kNumSliders];
        std::memcpy(s, fS, sizeof(s));
        if (fS[9] >= 0.5)
        {
            if (fClearOn)
            {
                s[9] = 0;
                if ((fClearLeft -= frames) <= 0.0)
                {
                    setOwnValue(9, 0.0f);
                    fS[9] = 0;
                    fClearOn = false;
                    showLearned();
                }
            }
            else
            {
                fClearOn = true;
                fClearLeft = 0.25 * getSampleRate();
            }
        }
        else
        {
            fClearOn = false;
            showLearned();
        }
        if (fDsp.block(s))
        {
            // Learn stopped or Clear All: the fixed notches went into the Learned sliders, as
            // the JSFX writes them
            for (uint32_t i = 12; i < nullafs::kNumSliders; ++i)
                if (s[i] != fS[i])
                {
                    fS[i] = s[i];
                    fLearnedShown = false;
                }
            if (!fClearOn)
                showLearned();
        }
        fDsp.process(inputs[0], inputs[1], outputs[0], outputs[1], frames);
    }

private:
    // the Learned sliders as the DSP holds them, to the host
    void showLearned() noexcept
    {
        if (fLearnedShown)
            return;
        for (uint32_t i = 12; i < nullafs::kNumSliders; ++i)
            setOwnValue(i, float(fS[i]));
        fLearnedShown = true;
    }

    void setRate(double sr)
    {
        fDsp.setSampleRate(sr);
        fDsp.setParams(fS);
    }

    nullafs::FeedbackSuppressor fDsp;
    double fS[nullafs::kNumSliders] = {};
    bool fClearOn = false;  // Clear is on and this step was already done
    double fClearLeft = 0;  // samples until Clear goes back to Off by itself
    bool fLearnedShown = true; // the host has the Learned sliders the DSP holds

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginAssistedFeedbackSuppressor)
};

Plugin* createPlugin()
{
    return new PluginAssistedFeedbackSuppressor();
}

END_NAMESPACE_DISTRHO
