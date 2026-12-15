/*
 * NULL JSFX - Feedback Finder (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#include "FeedbackFinderSliders.hpp"

START_NAMESPACE_DISTRHO

class PluginFeedbackFinder : public FeedbackFinderBase
{
public:
    PluginFeedbackFinder()
    {
        fDsp.setView(&view);
        fDsp.setSampleRate(getSampleRate());
        update();
    }

protected:
    const char* getLabel() const override { return "FeedbackFinder"; }
    const char* getDescription() const override
    {
        return "Finds the frequencies that start to ring during a ring-out and lists the GEQ band and PEQ cut for each; "
               "it never notches by itself.";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'F', 'b', 'F'); }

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

    void process(const float** inputs, float** outputs, uint32_t frames) override
    {
        // Clear, as the JSFX's @block: forget everything found and set Clear back to Off; the
        // interface sees the count go up and tells the host
        if (value(5) >= 0.5f)
        {
            fDsp.clear();
            setOwnValue(5, 0.0f);
            view.clears.fetch_add(1, std::memory_order_release);
        }
        fDsp.process(inputs[0], inputs[1], outputs[0], outputs[1], frames);
    }

private:
    void update()
    {
        fDsp.setParams(value(0), value(1), value(2), value(3), int(std::lround(value(4))), int(std::lround(value(6))),
                       int(std::lround(value(7))));
    }

    nullff::FeedbackFinder fDsp;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginFeedbackFinder)
};

Plugin* createPlugin()
{
    return new PluginFeedbackFinder();
}

END_NAMESPACE_DISTRHO
