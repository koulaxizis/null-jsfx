/*
 * NULL JSFX - Drum Kit (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * The parameters are slider1..slider56 of the JSFX. The kits are read from the null_jsfx_kits
 * folder (DrumKitFiles.hpp), never on the audio thread:
 *   - on activate (a host restoring a project, the start of a render), the chosen kit is read
 *     there and then, as the JSFX reads it in its first @slider;
 *   - when Kit changes while the plugin plays, the voices stop and the kit is read by the
 *     plugin's own loader thread, then handed to the DSP without a lock at the start of a block
 *     (NullMailbox.hpp). Until it arrives (a fraction of a second) the plugin is silent; the
 *     JSFX reads it inside @slider instead, so this is the one place the two can differ.
 */

#include "NullPlugin.hpp"
#include "DrumKitShared.hpp"
#include "DrumKitFiles.hpp"
#include "DrumKitSliders.hpp"
#include "NullMailbox.hpp"

#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <thread>

START_NAMESPACE_DISTRHO

class PluginDrumKit : public DrumKitPluginBase
{
public:
    PluginDrumKit()
        : DrumKitPluginBase(nulldk::kSliders, nulldk::kNumParams)
    {
        // no kit is read here (a host scanning plugins creates them): activate reads it
        fCurKit = kitParam();
        fDsp.setSampleRate(getSampleRate());
        update();
        fLoader = std::thread([this] { loaderLoop(); });
    }

    ~PluginDrumKit() override
    {
        {
            std::lock_guard<std::mutex> lock(fLoaderMutex);
            fQuit = true;
        }
        fLoaderWake.notify_all();
        if (fLoader.joinable())
            fLoader.join();
    }

protected:
    const char* getLabel() const override { return "DrumKit"; }
    const char* getDescription() const override
    {
        return "Recorded drum kits on the 16 General MIDI drum keys: velocity layers, round robin, "
               "hi-hat choke, per-pad level, pan and tune, group outputs.";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'D', 'K', 't'); }

    // four stereo buses, like the JSFX pins
    void initAudioPort(bool input, uint32_t index, AudioPort& port) override
    {
        if (input)
            return;
        static const char* const kSide[] = { "Left", "Right" };
        static const char* const kGroup[] = { "", "Snare ", "Hats ", "Perc " };
        const uint32_t g = index / 2;
        port.groupId = g;
        port.name = String(kGroup[g]) + kSide[index % 2];
        port.symbol = String("out") + String(int(index + 1));
    }

    void initPortGroup(uint32_t groupId, PortGroup& group) override
    {
        static const char* const kNames[] = { "Main", "Snare", "Hats", "Perc" };
        static const char* const kSymbols[] = { "main", "snare", "hats", "perc" };
        group.name = kNames[groupId & 3];
        group.symbol = kSymbols[groupId & 3];
    }

    void valueChanged(uint32_t, double) override { update(); }

    // the JSFX's @init and first @slider: the voices stop, the chosen kit is read now when it
    // is not in the DSP yet (activate is not the audio thread)
    void onActivate() override
    {
        fDsp.setSampleRate(getSampleRate());
        if (!fInstalled)
        {
            nulldk::Kit* k = new nulldk::Kit();
            nulldk::readKit(fCurKit, *k);
            fDsp.setKit(*k);
            delete k;
            fInstalled = true;
        }
        update();
        publish();
    }

    void sampleRateChanged(double newSampleRate) override
    {
        fDsp.setSampleRate(newSampleRate);
        update();
    }

    void process(const float**, float** outputs, uint32_t frames, const MidiEvent* midi, uint32_t midiCount) override
    {
        // the JSFX sends every message it receives on (midisend in @block); SysEx, which the
        // JSFX never sees, passes through there as well
        for (uint32_t i = 0; i < midiCount; ++i)
            writeMidiEvent(midi[i]);

        // a kit read by the loader: the JSFX's @slider after slider1 changed
        if (Pending* p = fFiles.take())
        {
            if (p->serial == fSerial && !fInstalled)
            {
                fDsp.setKit(p->kit); // the old kit goes back in p, freed off the audio thread
                fInstalled = true;
                update();
                publish();
            }
            fFiles.giveBack(p);
        }

        uint32_t n = 0;
        for (uint32_t i = 0; i < midiCount && n < uint32_t(nulldk::kMaxEvents); ++i)
        {
            const MidiEvent& ev = midi[i];
            const uint8_t* d = ev.size > MidiEvent::kDataSize ? ev.dataExt : ev.data;
            if (ev.size >= 1 && ev.size <= 3 && d[0] >= 0x80 && d[0] < 0xF0)
                fEvents[n++] = { ev.frame, d[0], uint8_t(ev.size > 1 ? d[1] : 0), uint8_t(ev.size > 2 ? d[2] : 0) };
        }
        const int preview = taps.request.exchange(0);
        fDsp.beginBlock(fEvents, n, preview >= 36 && preview <= 51 ? preview : 0);
        fDsp.process(outputs, frames);

        // the pads' lights: the strongest voice of each key
        float light[16] = {};
        for (int i = 0; i < nulldk::kVoices; ++i)
        {
            const nulldk::DrumKit::Voice& v = fDsp.voice(i);
            if (v.on)
            {
                const int pad = nulldk::DrumKit::padOf(v.key);
                light[pad] = std::fmax(light[pad], float(v.env));
            }
        }
        for (int i = 0; i < 16; ++i)
            taps.aux[i].store(light[i], std::memory_order_relaxed);
    }

private:
    int kitParam() const
    {
        return std::max(0, std::min(nulldk::kKits - 1, int(std::floor(double(value(0)) + 0.5))));
    }

    // @slider: a new kit is asked of the loader (the voices stop, silent until it arrives),
    // then the other sliders
    void update()
    {
        const int k = kitParam();
        if (k != fCurKit)
        {
            fCurKit = k;
            fSerial += 1;
            fInstalled = false;
            fDsp.clearKit();
            fWant.store((uint64_t(fSerial) << 8) | uint64_t(k), std::memory_order_release);
            loading.store(true, std::memory_order_relaxed);
            kitOk.store(false, std::memory_order_relaxed);
        }
        double v[nulldk::kNumParams];
        for (uint32_t i = 0; i < nulldk::kNumParams; ++i)
        {
            const SliderInfo& in = nulldk::kSliders[i];
            // back on the JSFX's grid in double (a float 0.1 step is not 0.1)
            v[i] = in.step > 0.0f ? double(in.min) + std::round((double(value(i)) - in.min) / double(in.step)) * double(in.step)
                                  : double(value(i));
            if (in.step > 0.0f && in.step < 1.0f)
                v[i] = std::round(v[i] * 10.0) / 10.0;
        }
        fDsp.setParams(v);
    }

    void publish()
    {
        kit.store(fCurKit, std::memory_order_relaxed);
        kitOk.store(fDsp.kitOk(), std::memory_order_relaxed);
        zones.store(fDsp.zones(), std::memory_order_relaxed);
        kitRate.store(float(fDsp.kitRate()), std::memory_order_relaxed);
        seconds.store(fDsp.kitRate() > 0 ? float(fDsp.frames() / fDsp.kitRate()) : 0.0f, std::memory_order_relaxed);
        loading.store(false, std::memory_order_relaxed);
    }

    // the loader thread: reads the kit the audio thread asked for, posts it
    void loaderLoop()
    {
        uint64_t done = 0;
        std::unique_lock<std::mutex> lock(fLoaderMutex);
        while (!fQuit)
        {
            const uint64_t want = fWant.load(std::memory_order_acquire);
            if (want != done)
            {
                lock.unlock();
                Pending* p = new Pending();
                p->serial = uint32_t(want >> 8);
                nulldk::readKit(int(want & 0xFF), p->kit);
                fFiles.post(p);
                done = want;
                lock.lock();
                continue;
            }
            fLoaderWake.wait_for(lock, std::chrono::milliseconds(20));
        }
    }

    nulldk::DrumKit fDsp;
    nulldk::MidiEv fEvents[nulldk::kMaxEvents];

    // the kit the parameter chose, the request it went out with, and whether it is in the DSP
    // (audio thread, and activate)
    int fCurKit = -1;
    uint32_t fSerial = 0;
    bool fInstalled = false;

    struct Pending {
        uint32_t serial = 0;
        nulldk::Kit kit;
    };
    nulljsfx::Mailbox<Pending> fFiles;
    std::atomic<uint64_t> fWant { 0 };
    std::thread fLoader;
    std::mutex fLoaderMutex;
    std::condition_variable fLoaderWake;
    bool fQuit = false;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginDrumKit)
};

Plugin* createPlugin()
{
    return new PluginDrumKit();
}

END_NAMESPACE_DISTRHO
