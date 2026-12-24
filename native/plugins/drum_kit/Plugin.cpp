/*
 * NULL JSFX - Drum Kit (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * The parameters are slider1..slider56 and slider58 (Use Kit File, 4.8) of the JSFX. The kits are
 * read from the null_jsfx_kits folder (DrumKitFiles.hpp), never on the audio thread. Use Kit
 * File On plays the "kitfile" state instead (the JSFX's slider57, Kit File): a text file naming
 * the user's own audio files, a path the host saves with the project.
 *   - on activate (a host restoring a project, the start of a render), the chosen kit is read
 *     there and then, as the JSFX reads it in its first @slider;
 *   - when Kit, Use Kit File or the kit file changes while the plugin plays, the voices stop and the kit is read by the
 *     plugin's own loader thread, then handed to the DSP without a lock at the start of a block
 *     (NullMailbox.hpp). Until it arrives (a fraction of a second) the plugin is silent; the
 *     JSFX reads it inside @slider instead, so in real time this is the one place the two can
 *     differ;
 *   - in an offline render (NullRenderSpeed.hpp) the kit is read inside process() instead, in
 *     the block where it changed, as the JSFX does: no hit is lost (REAPER, 2026-12-24).
 */

#include "NullPlugin.hpp"
#include "DrumKitShared.hpp"
#include "DrumKitFiles.hpp"
#include "DrumKitSliders.hpp"
#include "NullMailbox.hpp"
#include "NullRenderSpeed.hpp"

#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>

START_NAMESPACE_DISTRHO

class PluginDrumKit : public DrumKitPluginBase
{
public:
    PluginDrumKit()
        : DrumKitPluginBase(nulldk::kSliders, nulldk::kNumParams, 1)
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

    void initState(uint32_t index, State& state) override
    {
        if (index != 0)
            return;
        state.hints = kStateIsFilenamePath;
        state.key = "kitfile";
        state.defaultValue = "";
        state.label = "Kit File";
        state.description = "A text file naming your own WAV or FLAC files, one hit per line (<key> [<lo>-<hi>] <file>), played with Use Kit File On";
    }

    // the kit file's path: kept for the loader (not the audio thread); process() sees the new
    // generation and asks for it when Use Kit File is On
    void setState(const char* key, const char* value) override
    {
        if (std::strcmp(key, "kitfile") != 0)
            return;
        {
            std::lock_guard<std::mutex> lock(fPathMutex);
            fPath = value ? value : "";
        }
        fPathGen.fetch_add(1, std::memory_order_acq_rel);
    }

    // the JSFX's @init and first @slider: the voices stop, the chosen kit is read now when it
    // is not in the DSP yet (activate is not the audio thread)
    void onActivate() override
    {
        fDsp.setSampleRate(getSampleRate());
        const int k = kitParam();
        const uint32_t pg = fPathGen.load(std::memory_order_acquire);
        fSeenPathGen = pg;
        if (k != fCurKit || (k == nulldk::kKitFileSrc && pg != fCurPathGen))
        {
            fCurKit = k;
            fCurPathGen = pg;
            fSerial += 1;
            fInstalled = false;
        }
        if (!fInstalled)
            readNow();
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

        // a new kit file (the host or the interface set the state)
        const uint32_t pg = fPathGen.load(std::memory_order_acquire);
        if (pg != fSeenPathGen)
        {
            fSeenPathGen = pg;
            update();
        }

        // offline (an offline render): a new kit is read here and now, as the JSFX reads it
        // inside @slider; whatever the loader reads for it as well is dropped below
        fSpeed.block(frames, getSampleRate(), isOfflineProcessing());
        if (!fInstalled && fSpeed.offline())
        {
            readNow();
            update();
            publish();
        }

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
    // the kit to play: Kit (0..31), or with Use Kit File On kKitFileSrc (the JSFX's kit_src)
    int kitParam() const
    {
        if (value(nulldk::kUseKitFile) >= 0.5)
            return nulldk::kKitFileSrc;
        return std::max(0, std::min(nulldk::kKits - 1, int(std::floor(double(value(0)) + 0.5))));
    }

    // read kit k (kKitFileSrc: the kit file's path as it is now); not the audio thread
    void readWanted(int k, nulldk::Kit& out)
    {
        if (k != nulldk::kKitFileSrc)
        {
            nulldk::readKit(k, out);
            return;
        }
        std::string path;
        {
            std::lock_guard<std::mutex> lock(fPathMutex);
            path = fPath;
        }
        nulldk::readKitFile(path, out);
    }

    // the kit the parameter chose (fCurKit), read and put in the DSP at once: activate, and
    // process() in an offline render (which may allocate and wait, as the JSFX's @slider)
    void readNow()
    {
        nulldk::Kit* k = new nulldk::Kit();
        readWanted(fCurKit, *k);
        fDsp.setKit(*k); // the old kit goes back in k
        delete k;
        fInstalled = true;
    }

    // @slider: a new kit (or kit file) is asked of the loader (the voices stop, silent until it
    // arrives), then the other sliders
    void update()
    {
        const int k = kitParam();
        const uint32_t pg = fPathGen.load(std::memory_order_acquire);
        if (k != fCurKit || (k == nulldk::kKitFileSrc && pg != fCurPathGen))
        {
            fCurKit = k;
            fCurPathGen = pg;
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
        seconds.store(fCurKit == nulldk::kKitFileSrc ? float(fDsp.seconds())
                      : fDsp.kitRate() > 0 ? float(fDsp.frames() / fDsp.kitRate()) : 0.0f, std::memory_order_relaxed);
        missing.store(fDsp.missing(), std::memory_order_relaxed);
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
                readWanted(int(want & 0xFF), p->kit);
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
    // whether this block runs offline (audio thread)
    nulljsfx::RenderSpeed fSpeed;
    // the kit file: its path (setState, the loader and activate, under the mutex), its
    // generation, the generation in the DSP and the last one process() saw
    std::string fPath;
    std::mutex fPathMutex;
    std::atomic<uint32_t> fPathGen { 0 };
    uint32_t fCurPathGen = 0, fSeenPathGen = 0;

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
