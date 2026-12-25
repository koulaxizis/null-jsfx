/*
 * NULL JSFX - Sample Keys (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * The parameters are slider1..slider12 of the JSFX. The instruments are read from the
 * null_jsfx_keys folder (SampleKeysFiles.hpp), never on the audio thread. Source Set File plays
 * the "setfile" state instead (the JSFX's slider13, Set File): a converted set's map, a path the
 * host saves with the project; its audio is the file the map names inside null_jsfx_keys.
 *   - on activate (a host restoring a project, the start of a render), the chosen instrument
 *     is read there and then, as the JSFX reads it in its first @slider;
 *   - when Instrument, Source or the set file changes while the plugin plays, the voices stop and the instrument is
 *     read by the plugin's own loader thread, then handed to the DSP without a lock at the start
 *     of a block (NullMailbox.hpp). Until it arrives (a fraction of a second) the plugin is
 *     silent; the JSFX reads it inside @slider instead, so in real time this is the one place
 *     the two can differ;
 *   - in an offline render (NullRenderSpeed.hpp) the instrument is read inside process()
 *     instead, in the block where it changed, as the JSFX does: no note is lost (2026-12-24).
 */

#include "NullPlugin.hpp"
#include "SampleKeysShared.hpp"
#include "SampleKeysFiles.hpp"
#include "SampleKeysSliders.hpp"
#include "NullMailbox.hpp"
#include "NullRenderSpeed.hpp"

#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>

START_NAMESPACE_DISTRHO

class PluginSampleKeys : public SampleKeysPluginBase
{
public:
    PluginSampleKeys()
        : SampleKeysPluginBase(nullsk::kSliders, nullsk::kNumParams, 1)
    {
        // no instrument is read here (a host scanning plugins creates them): activate reads it
        fCurSet = setParam();
        fDsp.setSampleRate(getSampleRate());
        update();
        fLoader = std::thread([this] { loaderLoop(); });
    }

    ~PluginSampleKeys() override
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
    const char* getLabel() const override { return "SampleKeys"; }
    const char* getDescription() const override
    {
        return "Recorded instruments over the keyboard: pianos, guitar, bass and mallets with "
               "velocity layers, round robin, sustain pedal, attack, release and width.";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'S', 'K', 'y'); }

    void valueChanged(uint32_t, double) override { update(); }

    void initState(uint32_t index, State& state) override
    {
        if (index != 0)
            return;
        state.hints = kStateIsFilenamePath;
        state.key = "setfile";
        state.defaultValue = "";
        state.label = "Set File";
        state.description = "A converted set's map (.txt, made from an SFZ instrument by sfz2null), played with Source on Set File";
    }

    // the set file's path: kept for the loader (not the audio thread); process() sees the new
    // generation and asks for it when Source is Set File
    void setState(const char* key, const char* value) override
    {
        if (std::strcmp(key, "setfile") != 0)
            return;
        {
            std::lock_guard<std::mutex> lock(fPathMutex);
            fPath = value ? value : "";
        }
        fPathGen.fetch_add(1, std::memory_order_acq_rel);
    }

    // the JSFX's @init and first @slider: the voices stop, the chosen instrument is read now
    // when it is not in the DSP yet (activate is not the audio thread)
    void onActivate() override
    {
        fDsp.setSampleRate(getSampleRate());
        const int k = setParam();
        const uint32_t pg = fPathGen.load(std::memory_order_acquire);
        fSeenPathGen = pg;
        if (k != fCurSet || (k == nullsk::kSetFile && pg != fCurPathGen))
        {
            fCurSet = k;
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

        // a new set file (the host or the interface set the state)
        const uint32_t pg = fPathGen.load(std::memory_order_acquire);
        if (pg != fSeenPathGen)
        {
            fSeenPathGen = pg;
            update();
        }

        // offline (an offline render): a new instrument is read here and now, as the JSFX reads
        // it inside @slider; whatever the loader reads for it as well is dropped below
        fSpeed.block(frames, getSampleRate(), isOfflineProcessing());
        if (!fInstalled && fSpeed.offline())
        {
            readNow();
            update();
            publish();
        }

        // an instrument read by the loader: the JSFX's @slider after slider1 changed
        if (Pending* p = fFiles.take())
        {
            if (p->serial == fSerial && !fInstalled)
            {
                fDsp.setSet(p->notes); // the old set goes back in p, freed off the audio thread
                fInstalled = true;
                update();
                publish();
            }
            fFiles.giveBack(p);
        }

        uint32_t n = 0;
        for (uint32_t i = 0; i < midiCount && n < uint32_t(nullsk::kMaxEvents); ++i)
        {
            const MidiEvent& ev = midi[i];
            const uint8_t* d = ev.size > MidiEvent::kDataSize ? ev.dataExt : ev.data;
            if (ev.size >= 1 && ev.size <= 3 && d[0] >= 0x80 && d[0] < 0xF0)
                fEvents[n++] = { ev.frame, d[0], uint8_t(ev.size > 1 ? d[1] : 0), uint8_t(ev.size > 2 ? d[2] : 0) };
        }
        // a key let go waits a block when its press is still pending (a quick click)
        const int on = press.exchange(0), off = on ? 0 : release.exchange(0);
        fDsp.beginBlock(fEvents, n, off >= 1 && off <= 128 ? off : 0, on >= 1 && on <= 128 ? on : 0);
        fDsp.process(outputs, frames);

        // the display: how loud each key sounds (its strongest voice), the voices, the pedal
        float lv[128] = {};
        int nv = 0;
        for (int i = 0; i < nullsk::kVoices; ++i)
        {
            const nullsk::SampleKeys::Voice& v = fDsp.voice(i);
            if (v.on)
            {
                ++nv;
                if (v.key < 0) // a release zone (format 2) answers no key
                    continue;
                const int k = std::max(0, std::min(127, int(v.key)));
                lv[k] = std::fmax(lv[k], float(v.env * v.att));
            }
        }
        for (int i = 0; i < 128; ++i)
            level[i].store(lv[i], std::memory_order_relaxed);
        voices.store(nv, std::memory_order_relaxed);
        sustain.store(fDsp.sustain(), std::memory_order_relaxed);
    }

private:
    // the set to play: Instrument (0..31), or with Source Set File kSetFile (the JSFX's k)
    int setParam() const
    {
        if (value(11) >= 0.5)
            return nullsk::kSetFile;
        return std::max(0, std::min(nullsk::kSets - 1, int(std::floor(double(value(0)) + 0.5))));
    }

    // read set k (kSetFile: the set file's path as it is now); not the audio thread
    void readWanted(int k, nullsk::Kit& out)
    {
        if (k != nullsk::kSetFile)
        {
            nullsk::readSet(k, out);
            return;
        }
        std::string path;
        {
            std::lock_guard<std::mutex> lock(fPathMutex);
            path = fPath;
        }
        nullsk::readSetFile(path, out);
    }

    // the instrument the parameters chose (fCurSet), read and put in the DSP at once: activate,
    // and process() in an offline render (which may allocate and wait, as the JSFX's @slider)
    void readNow()
    {
        nullsk::Kit* kit = new nullsk::Kit();
        readWanted(fCurSet, *kit);
        fDsp.setSet(*kit); // the old set goes back in kit
        delete kit;
        fInstalled = true;
    }

    // @slider: a new instrument (or set file) is asked of the loader (the voices stop, silent
    // until it arrives), then the other sliders
    void update()
    {
        const int k = setParam();
        const uint32_t pg = fPathGen.load(std::memory_order_acquire);
        if (k != fCurSet || (k == nullsk::kSetFile && pg != fCurPathGen))
        {
            fCurSet = k;
            fCurPathGen = pg;
            fSerial += 1;
            fInstalled = false;
            fDsp.clearSet();
            fWant.store((uint64_t(fSerial) << 8) | uint64_t(k), std::memory_order_release);
            loading.store(true, std::memory_order_relaxed);
            setOk.store(false, std::memory_order_relaxed);
        }
        double v[nullsk::kNumParams];
        for (uint32_t i = 0; i < nullsk::kNumParams; ++i)
        {
            const SliderInfo& in = nullsk::kSliders[i];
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
        set.store(fCurSet, std::memory_order_relaxed);
        setOk.store(fDsp.setOk(), std::memory_order_relaxed);
        format.store(fDsp.format(), std::memory_order_relaxed);
        zones.store(fDsp.zones(), std::memory_order_relaxed);
        setRate.store(float(fDsp.setRate()), std::memory_order_relaxed);
        seconds.store(fDsp.setRate() > 0 ? float(fDsp.frames() / fDsp.setRate()) : 0.0f, std::memory_order_relaxed);
        uint32_t r[4] = {};
        for (int i = 0; i < fDsp.zones(); ++i)
        {
            const int k = std::max(0, std::min(127, int(fDsp.root(i))));
            r[k / 32] |= 1u << (k % 32);
        }
        for (int i = 0; i < 4; ++i)
            roots[i].store(r[i], std::memory_order_relaxed);
        loading.store(false, std::memory_order_relaxed);
    }

    // the loader thread: reads the instrument the audio thread asked for, posts it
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
                readWanted(int(want & 0xFF), p->notes);
                fFiles.post(p);
                done = want;
                lock.lock();
                continue;
            }
            fLoaderWake.wait_for(lock, std::chrono::milliseconds(20));
        }
    }

    nullsk::SampleKeys fDsp;
    nullsk::MidiEv fEvents[nullsk::kMaxEvents];

    // the instrument the parameter chose, the request it went out with, and whether it is in the DSP
    // (audio thread, and activate)
    int fCurSet = -1;
    uint32_t fSerial = 0;
    bool fInstalled = false;
    // whether this block runs offline (audio thread)
    nulljsfx::RenderSpeed fSpeed;
    // the set file: its path (setState, the loader and activate, under the mutex), its
    // generation, the generation in the DSP and the last one process() saw
    std::string fPath;
    std::mutex fPathMutex;
    std::atomic<uint32_t> fPathGen { 0 };
    uint32_t fCurPathGen = 0, fSeenPathGen = 0;

    struct Pending {
        uint32_t serial = 0;
        nullsk::Kit notes;
    };
    nulljsfx::Mailbox<Pending> fFiles;
    std::atomic<uint64_t> fWant { 0 };
    std::thread fLoader;
    std::mutex fLoaderMutex;
    std::condition_variable fLoaderWake;
    bool fQuit = false;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginSampleKeys)
};

Plugin* createPlugin()
{
    return new PluginSampleKeys();
}

END_NAMESPACE_DISTRHO
