/*
 * NULL JSFX - Rack (VST3/CLAP), DSP side: up to 8 NULL JSFX modules in series or on two
 * parallel lanes, with per-slot bands and channels, a feedback loop, macros, two LFOs, an
 * envelope follower and a step sequencer (RackEngine.hpp)
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Parameters: RackParams.hpp (22 globals, then On/Mix/Band/Channel/Value 1-25 per slot, then,
 * appended after 2.1, the step sequencer, Lane Mix, Feedback, Feedback From/To and S1-S8 Lane).
 * State: "slots" (8 module ids), "routes", "preset", (4.0) "scenes" and (4.2) "noiseprofiles"
 * (RackParams.hpp). The module in a slot is
 * state, not a parameter: changing it allocates, which happens here, never on the audio thread.
 * A slot's lane is a parameter like its band and channel (appended, so 2.1 sessions load with
 * every slot on lane A).
 * Programs: the factory presets (RackPresets.hpp).
 */

#include "RackPlugin.hpp"
#include "NullModules.hpp"

START_NAMESPACE_DISTRHO

class PluginRack : public RackPluginBase
{
public:
    PluginRack()
        : RackPluginBase(nullrack::kModules, nullrack::kNumModules)
    {
        fEngine->setSampleRate(getSampleRate());
    }

protected:
    const char* getLabel() const override { return "Rack"; }
    const char* getDescription() const override
    {
        return "Chains up to 8 NULL JSFX modules, in series or on two parallel lanes, each on a band or channel of its own, "
               "with a feedback loop and macros, LFOs, an envelope and a step sequencer to modulate them.";
    }
    const char* getMaker() const override { return "NULL JSFX"; }
    const char* getHomePage() const override { return "https://nulljsfx.tech"; }
    const char* getLicense() const override { return "MIT"; }
    uint32_t getVersion() const override
    {
        return d_version(NULL_JSFX_VERSION_MAJOR, NULL_JSFX_VERSION_MINOR, NULL_JSFX_VERSION_PATCH);
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'R', 'c', 'k'); }

    // ---- parameters --------------------------------------------------------------------------

    void initParameter(uint32_t index, Parameter& p) override
    {
        // paramInfo writes the buffers only for slot and appended parameters: read the name and
        // symbol from what it returns (the globals' come from kGlobals)
        char name[32], sym[32];
        const SliderInfo in = rack::paramInfo(index, name, sizeof(name), sym, sizeof(sym));
        p.hints = kParameterIsAutomatable;
        p.name = in.name;
        p.shortName = in.name;
        p.symbol = in.symbol;
        p.unit = in.unit;
        p.ranges.min = in.min;
        p.ranges.max = in.max;
        p.ranges.def = in.def;
        if (in.step >= 1.0f)
            p.hints |= kParameterIsInteger;
        if (index >= rack::kNumGlobals && index < rack::kExtFirst &&
            (index - rack::kNumGlobals) % rack::kSlotParams == rack::kSlotOn)
            p.hints |= kParameterIsBoolean;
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
                p.enumValues.values[i].label = in.options[i];
            }
        }
    }

    float getParameterValue(uint32_t index) const override { return fEngine->param(index); }
    void setParameterValue(uint32_t index, float v) override { fEngine->setParam(index, v); }

    // ---- programs (factory presets) ----------------------------------------------------------

    void initProgramName(uint32_t index, String& name) override
    {
        if (index < rack::kNumPresets)
            name = rack::kPresets[index].name;
    }

    void loadProgram(uint32_t index) override
    {
        if (index >= rack::kNumPresets)
            return;
        fEngine->loadPreset(rack::kPresets[index]);
        setLufsTarget(targetFromName(rack::kPresets[index].name));
        bumpState();
    }

    // ---- state -------------------------------------------------------------------------------

    void initState(uint32_t index, State& s) override
    {
        // 2026-12-05: + "lufstarget", the loudness meter's target in LUFS (RackPlugin.hpp)
        static const char* const keys[] = { "slots", "routes", "preset", "scenes", "noiseprofiles", "lufstarget" };
        static const char* const labels[] = { "Slots", "Routes", "Preset", "Scenes", "Noise Profiles", "Loudness Target" };
        s.hints = index == 4 ? kStateIsOnlyForDSP : kStateIsHostReadable;
        s.key = keys[index];
        s.label = labels[index];
        s.defaultValue = index == 0 || index == 4 ? ",,,,,,," : (index == 2 ? "Init" : (index == 5 ? "-14" : ""));
    }

    String getState(const char* key) const override
    {
        if (std::strcmp(key, "slots") == 0)
        {
            std::string ids[rack::kSlots];
            for (uint32_t i = 0; i < rack::kSlots; ++i)
                ids[i] = fEngine->slotId(i);
            return String(rack::formatSlots(ids).c_str());
        }
        if (std::strcmp(key, "routes") == 0)
        {
            rack::Route r[rack::kMaxRoutes];
            const uint32_t n = fEngine->routes(r);
            return String(rack::formatRoutes(r, n).c_str());
        }
        if (std::strcmp(key, "preset") == 0)
            return String(fEngine->presetName().c_str());
        if (std::strcmp(key, "lufstarget") == 0)
        {
            char buf[16];
            std::snprintf(buf, sizeof(buf), "%g", double(lufsTarget()));
            return String(buf);
        }
        if (std::strcmp(key, "scenes") == 0)
        {
            std::unique_ptr<rack::Scene[]> sc(new rack::Scene[rack::kScenes]);
            fEngine->scenes(sc.get());
            return String(rack::formatScenes(sc.get()).c_str());
        }
        if (std::strcmp(key, "noiseprofiles") == 0)
        {
            std::string data[rack::kSlots];
            for (uint32_t i = 0; i < rack::kSlots; ++i)
                data[i] = fEngine->moduleData(i);
            return String(rack::formatSlots(data).c_str());
        }
        return String();
    }

    void setState(const char* key, const char* value) override
    {
        if (std::strcmp(key, "slots") == 0)
        {
            std::string ids[rack::kSlots];
            rack::parseSlots(value, ids);
            fEngine->setSlots(ids);
        }
        else if (std::strcmp(key, "routes") == 0)
        {
            rack::Route r[rack::kMaxRoutes];
            const uint32_t n = rack::parseRoutes(value, r);
            fEngine->setRoutes(r, n);
        }
        else if (std::strcmp(key, "preset") == 0)
        {
            fEngine->setPresetName(value);
            // a Mastering preset brings its target; a session's own "lufstarget" comes after it
            const float t = targetFromName(value);
            if (t != 0.0f)
                setLufsTarget(t);
        }
        else if (std::strcmp(key, "lufstarget") == 0)
        {
            setLufsTarget(float(std::atof(value)));
            return; // the meter's line, not what the slots show: no bumpState
        }
        else if (std::strcmp(key, "scenes") == 0)
        {
            std::unique_ptr<rack::Scene[]> sc(new rack::Scene[rack::kScenes]);
            rack::parseScenes(value, sc.get());
            fEngine->setScenes(sc.get());
        }
        else if (std::strcmp(key, "noiseprofiles") == 0)
        {
            // module data, not what the UI shows: no bumpState
            std::string data[rack::kSlots];
            rack::parseSlots(value, data);
            fEngine->setModuleData(data);
            return;
        }
        else
            return;
        bumpState();
    }

    // ---- audio -------------------------------------------------------------------------------

    void activate() override
    {
        fEngine->setSampleRate(getSampleRate());
        setLoudnessRate(getSampleRate());
    }
    void sampleRateChanged(double sr) override
    {
        fEngine->setSampleRate(sr);
        setLoudnessRate(sr);
    }

    void run(const float** inputs, float** outputs, uint32_t frames, const MidiEvent* midi, uint32_t midiCount) override
    {
        // 4.0: the MIDI input, short messages only, for the MIDI sources
        uint32_t ne = 0;
        for (uint32_t i = 0; i < midiCount && ne < kMaxMidi; ++i)
        {
            if (midi[i].size < 1 || midi[i].size > 3)
                continue;
            fMidi[ne].frame = midi[i].frame;
            fMidi[ne].size = uint8_t(midi[i].size);
            for (uint32_t k = 0; k < 3; ++k)
                fMidi[ne].data[k] = k < midi[i].size ? midi[i].data[k] : 0;
            ++ne;
        }
        fEngine->setMidi(fMidi, ne);
        // the transport as pumper's Plugin.cpp reads it: the BBT position when the host gives one,
        // else the frame position at the tempo while playing, else 0 (exact in LV2 too:
        // common/NullBeatClock.hpp)
        const TimePosition& tp = fClock.update(getTimePosition(), getSampleRate(), frames);
        rack::RackEngine::Time t;
        t.tempo = tp.bbt.beatsPerMinute > 0.0 ? tp.bbt.beatsPerMinute : 120.0;
        t.valid = tp.bbt.valid;
        t.playing = tp.playing;
        if (tp.playing)
        {
            if (tp.bbt.valid && tp.bbt.ticksPerBeat > 0.0)
                t.beat = (tp.bbt.bar - 1) * double(tp.bbt.beatsPerBar) + (tp.bbt.beat - 1) +
                         tp.bbt.tick / tp.bbt.ticksPerBeat;
            else
                t.beat = double(tp.frame) / getSampleRate() * t.tempo / 60.0;
        }
#if DISTRHO_PLUGIN_NUM_INPUTS >= 4
        fEngine->setReference(inputs[2], inputs[3]); // the sidechain, for Compare's Reference
#endif
        fEngine->process(inputs[0], inputs[1], outputs[0], outputs[1], frames, t);
        measureLoudness(outputs[0], outputs[1], frames, t.playing);
        const uint32_t lat = fEngine->latency();
        if (lat != fLatency)
        {
            fLatency = lat;
            setLatency(lat);
        }
    }

protected:
    // 2026-12-08: inputs 3 and 4 are a sidechain, the reference song (Compare: Reference);
    // the main pair keeps DPF's own names and symbols
    void initAudioPort(bool input, uint32_t index, AudioPort& port) override
    {
        if (input && index >= 2)
        {
            port.hints = kAudioPortIsSidechain;
            port.name = index == 2 ? "Reference Left" : "Reference Right";
            port.symbol = index == 2 ? "reference_left" : "reference_right";
            return;
        }
        Plugin::initAudioPort(input, index, port);
    }

private:
    uint32_t fLatency = 0;
    static constexpr uint32_t kMaxMidi = 512;
    rack::RackEngine::MidiEvent fMidi[kMaxMidi];

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginRack)
};

Plugin* createPlugin()
{
    return new PluginRack();
}

END_NAMESPACE_DISTRHO
