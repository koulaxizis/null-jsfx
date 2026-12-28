/*
 * NULL JSFX - base classes for the VST3/CLAP plugins
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * NullOneSliderPlugin: one automatable parameter that mirrors slider1 of the JSFX.
 * NullMultiPlugin: one parameter per JSFX slider, in the order the JSFX declares them.
 * Both carry the shared maker/licence metadata and the Taps the UI reads for its display.
 * A plugin implements getLabel, getDescription, getUniqueId, valueChanged,
 * onActivate/sampleRateChanged and process.
 *
 * Threads: DPF calls setParameterValue from the host's main thread too (VST3 interface edits,
 * VST3 and CLAP state loads), while process() may be running. So setParameterValue only stores
 * the value (atomic) and marks it changed; valueChanged runs on the audio thread at the start
 * of the next block (run), or before onActivate (activate), like the JSFX's @slider.
 *
 * A value that arrives after activate but before the first block (a CLAP state load or edit
 * REAPER makes after activating the plugin, as when it opens a project with the audio device
 * closed, or the events of the first process()) is where the plugin starts, as the JSFX runs
 * @init and @slider before its first sample: the first block applies it and runs onActivate
 * again, so the plugin plays exactly as if the value had come before activate, with no glide
 * from the default (Tilt's CLAP glided 2.9 ms, REAPER stable round 2, 2026-12-22). onActivate
 * already runs on the audio thread when the host calls reset() (DPF patch clap-reset.patch).
 */

#pragma once

#include "DistrhoPlugin.hpp"
#include "NullBeatClock.hpp"
#include "NullSliders.hpp"
#include "NullTaps.hpp"
#include "NullWindowSize.hpp"

#include <atomic>
#include <cmath>
#include <cstdint>

// the suite's version, from project(... VERSION) in native/CMakeLists.txt
#if !defined(NULL_JSFX_VERSION_MAJOR) || !defined(NULL_JSFX_VERSION_MINOR) || !defined(NULL_JSFX_VERSION_PATCH)
# error "NULL_JSFX_VERSION_* not defined: build through native/CMakeLists.txt"
#endif

START_NAMESPACE_DISTRHO

// the Taps (meters, scopes) and the metadata every NULL JSFX plugin shares
class NullPluginBase : public NullPluginWindow
{
public:
    explicit NullPluginBase(uint32_t parameters, uint32_t states = 0)
        : NullPluginWindow(parameters, 0, states) {}

    nulljsfx::Taps taps;

protected:
    const char* getMaker() const override    { return "NULL JSFX"; }
    const char* getHomePage() const override { return "https://nulljsfx.tech"; }
    const char* getLicense() const override  { return "MIT"; }
    uint32_t getVersion() const override
    {
        return d_version(NULL_JSFX_VERSION_MAJOR, NULL_JSFX_VERSION_MINOR, NULL_JSFX_VERSION_PATCH);
    }

    // the plugin's own activate and run; parameter changes are already applied when they start
    virtual void onActivate() {}
#if DISTRHO_PLUGIN_WANT_MIDI_INPUT
    virtual void process(const float** inputs, float** outputs, uint32_t frames,
                         const MidiEvent* midiEvents, uint32_t midiEventCount) = 0;
#else
    virtual void process(const float** inputs, float** outputs, uint32_t frames) = 0;
#endif

    void activate() final
    {
        applyChangedParameters();
        onActivate();
        fStarted = false;
    }

#if DISTRHO_PLUGIN_WANT_MIDI_INPUT
    void run(const float** inputs, float** outputs, uint32_t frames,
             const MidiEvent* midiEvents, uint32_t midiEventCount) final
    {
        applyStartValues();
        tick(frames);
        const uint32_t n = cleanMidi(midiEvents, midiEventCount);
        process(inputs, outputs, frames, fMidiIn, n);
    }
#else
    void run(const float** inputs, float** outputs, uint32_t frames) final
    {
        applyStartValues();
        tick(frames);
        process(inputs, outputs, frames);
    }
#endif

#if DISTRHO_PLUGIN_WANT_TIMEPOS
    // the host's position for this block, exact in LV2 too (NullBeatClock.hpp); it hides
    // Plugin::getTimePosition for the plugins
    const TimePosition& getTimePosition() const noexcept { return fClock.time(); }
#endif

    // the parameter changes (one bit per index) waiting for the audio thread
    static constexpr uint32_t kMaxChangeBits = 64;

    void markChanged(uint32_t index) noexcept
    {
        fChanged.fetch_or(uint64_t(1) << index, std::memory_order_release);
    }

    // calls applyParameter for every index marked since the last call, lowest index first
    void applyChangedParameters()
    {
        uint64_t bits = fChanged.exchange(0, std::memory_order_acquire);
        for (uint32_t i = 0; bits != 0; ++i, bits >>= 1)
            if (bits & 1)
                applyParameter(i);
    }

    virtual void applyParameter(uint32_t index) = 0;

    // the changes at the start of a block; in the first block after activate they are the
    // values the plugin starts at, so onActivate runs again after them (see the top of the file)
    void applyStartValues()
    {
        if (fStarted)
        {
            applyChangedParameters();
            return;
        }
        fStarted = true;
        if (fChanged.load(std::memory_order_acquire) != 0)
        {
            applyChangedParameters();
            onActivate();
        }
    }

    // A value from the host (an edit, automation or a saved state), held in the slider's range
    // as the JSFX's own sliders are; a value that is not a number becomes the default. In-range
    // values pass unchanged, so the sound does not move (R17).
    static float sanitize(const SliderInfo& in, float v) noexcept
    {
        if (!std::isfinite(v))
            return in.def;
        return v < in.min ? in.min : (v > in.max ? in.max : v);
    }

    static void fillParameter(Parameter& p, const SliderInfo& in)
    {
        p.hints      = kParameterIsAutomatable;
        p.name       = in.name;
        p.shortName  = in.name;
        p.symbol     = in.symbol;
        p.unit       = in.hostUnit ? in.hostUnit : in.unit;
        p.ranges.min = in.min;
        p.ranges.max = in.max;
        p.ranges.def = in.def;
        if (in.step >= 1.0f)
            p.hints |= kParameterIsInteger;
        if (in.options)
        {
            const int n = int(in.max - in.min + 0.5f) + 1;
            p.hints |= kParameterIsInteger;
            p.enumValues.count = uint8_t(n);
            p.enumValues.restrictedMode = true;
            p.enumValues.values = new ParameterEnumerationValue[n];
            for (int i = 0; i < n; ++i)
            {
                p.enumValues.values[i].value = in.min + float(i);
                p.enumValues.values[i].label = in.hostOptions ? in.hostOptions[i] : in.options[i];
            }
        }
    }

private:
#if DISTRHO_PLUGIN_WANT_MIDI_INPUT
    // DPF hands over at most 512 events per block (kMaxMidiEvents in every wrapper)
    static constexpr uint32_t kMaxMidi = 512;
    MidiEvent fMidiIn[kMaxMidi];

    // The block's MIDI as the plugins read it: a data byte of a short message has 7 bits, as
    // MIDI defines it. System exclusive stays as it is.
    uint32_t cleanMidi(const MidiEvent* in, uint32_t count) noexcept
    {
        const uint32_t n = count < kMaxMidi ? count : kMaxMidi;
        for (uint32_t i = 0; i < n; ++i)
        {
            MidiEvent& e = fMidiIn[i];
            e = in[i];
            if (e.size <= MidiEvent::kDataSize && e.data[0] != 0xF0 && e.data[0] != 0xF7)
                for (uint32_t k = 1; k < e.size; ++k)
                    e.data[k] &= 0x7F;
        }
        return n;
    }
#endif

    void tick(uint32_t frames)
    {
#if DISTRHO_PLUGIN_WANT_TIMEPOS
        fClock.update(Plugin::getTimePosition(), getSampleRate(), frames);
#else
        (void)frames;
#endif
    }

    std::atomic<uint64_t> fChanged { 0 };
    // a block has run since activate (audio thread only, and activate)
    bool fStarted = false;
#if DISTRHO_PLUGIN_WANT_TIMEPOS
    NullBeatClock fClock;
#endif
};

class NullOneSliderPlugin : public NullPluginBase
{
public:
    explicit NullOneSliderPlugin(const SliderInfo& info)
        : NullPluginBase(1), fInfo(info), fValue(info.def) {}

    // the slider's value as the JSFX holds it: the host's float back on the slider's decimal
    // grid in double (jsfxValue, NullSliders.hpp), so 6.2 is 6.2 and not 6.19999980926513671875
    double value() const noexcept { return jsfxValue(fInfo, rawValue()); }
    // the host's float as it was set
    float rawValue() const noexcept { return fValue.load(std::memory_order_relaxed); }

protected:
    // called on the audio thread when the parameter has changed (also once from the constructor
    // of the derived class if it wants the default applied; call valueChanged(value()) there);
    // v is value()
    virtual void valueChanged(double v) = 0;

    void initParameter(uint32_t index, Parameter& p) override
    {
        if (index == 0)
            fillParameter(p, fInfo);
    }

    float getParameterValue(uint32_t index) const override { return index == 0 ? rawValue() : 0.0f; }

    // any thread
    void setParameterValue(uint32_t index, float v) override
    {
        if (index != 0)
            return;
        fValue.store(sanitize(fInfo, v), std::memory_order_relaxed);
        markChanged(0);
    }

    void applyParameter(uint32_t) override { valueChanged(value()); }

private:
    const SliderInfo fInfo;
    std::atomic<float> fValue;
};

// one parameter per JSFX slider; infos must outlive the plugin (a static array); states for
// plugins that keep more than their sliders (the Drum Machine's User pattern)
class NullMultiPlugin : public NullPluginBase
{
public:
    // more than kMaxParams sliders: only the first kMaxParams become parameters, which the
    // comparison test reports (the CLAP and the JSFX then differ in parameter count)
    NullMultiPlugin(const SliderInfo* infos, uint32_t count, uint32_t states = 0)
        : NullPluginBase(count < kMaxParams ? count : kMaxParams, states), fInfos(infos),
          fCount(count < kMaxParams ? count : kMaxParams)
    {
        DISTRHO_SAFE_ASSERT(count <= kMaxParams);
        for (uint32_t i = 0; i < fCount; ++i)
            fValues[i].store(infos[i].def, std::memory_order_relaxed);
    }

    static constexpr uint32_t kMaxParams = 64;
    static_assert(kMaxParams <= kMaxChangeBits, "one change bit per parameter");

    // slider index's value as the JSFX holds it: the host's float back on the slider's decimal
    // grid in double (jsfxValue, NullSliders.hpp), so 6.2 is 6.2 and not 6.19999980926513671875.
    // Every plugin hands its DSP this, never the float (R9).
    double value(uint32_t index) const noexcept
    {
        return index < fCount ? jsfxValue(fInfos[index], rawValue(index)) : 0.0;
    }
    // the host's float as it was set
    float rawValue(uint32_t index) const noexcept
    {
        return index < fCount ? fValues[index].load(std::memory_order_relaxed) : 0.0f;
    }

protected:
    // called on the audio thread when a parameter has changed; derived classes apply the
    // defaults in their constructor (e.g. by calling their own update code); v is value(index)
    virtual void valueChanged(uint32_t index, double v) = 0;

    void initParameter(uint32_t index, Parameter& p) override
    {
        if (index < fCount)
            fillParameter(p, fInfos[index]);
    }

    float getParameterValue(uint32_t index) const override { return rawValue(index); }

    // any thread
    void setParameterValue(uint32_t index, float v) override
    {
        if (index >= fCount)
            return;
        fValues[index].store(sanitize(fInfos[index], v), std::memory_order_relaxed);
        markChanged(index);
    }

    void applyParameter(uint32_t index) override { valueChanged(index, value(index)); }

    // audio thread: the plugin moved one of its own sliders, as a JSFX writes sliderN in its
    // code (the Assisted plugins' Learn). Stores the value without calling valueChanged (the
    // DSP already uses it), so getParameterValue and the saved state carry it; the interface
    // tells the host when it is open (the Assisted plugins' UI.cpp).
    void setOwnValue(uint32_t index, float v) noexcept
    {
        if (index < fCount)
            fValues[index].store(v, std::memory_order_relaxed);
    }

private:
    const SliderInfo* fInfos;
    const uint32_t fCount;
    std::atomic<float> fValues[kMaxParams] = {};
};

END_NAMESPACE_DISTRHO
