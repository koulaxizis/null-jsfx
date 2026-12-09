/*
 * NULL JSFX - Sample Keys (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * The parameters are slider1..slider11 of the JSFX. The instruments are read from the
 * null_jsfx_keys folder (SampleKeysFiles.hpp), never on the audio thread:
 *   - on activate (a host restoring a project, the start of a render), the chosen instrument
 *     is read there and then, as the JSFX reads it in its first @slider;
 *   - when Instrument changes while the plugin plays, the voices stop and the instrument is
 *     read by the plugin's own loader thread, then handed to the DSP without a lock at the start
 *     of a block (NullMailbox.hpp). Until it arrives (a fraction of a second) the plugin is
 *     silent; the JSFX reads it inside @slider instead, so this is the one place the two can
 *     differ.
 */

#include "NullPlugin.hpp"
#include "SampleKeysShared.hpp"
#include "SampleKeysFiles.hpp"
#include "SampleKeysSliders.hpp"
#include "NullMailbox.hpp"

#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <thread>

START_NAMESPACE_DISTRHO

class PluginSampleKeys : public SampleKeysPluginBase
{
public:
    PluginSampleKeys()
        : SampleKeysPluginBase(nullsk::kSliders, nullsk::kNumParams)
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

    // the JSFX's @init and first @slider: the voices stop, the chosen instrument is read now
    // when it is not in the DSP yet (activate is not the audio thread)
    void onActivate() override
    {
        fDsp.setSampleRate(getSampleRate());
        if (!fInstalled)
        {
            nullsk::Kit* k = new nullsk::Kit();
            nullsk::readSet(fCurSet, *k);
            fDsp.setSet(*k);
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
    int setParam() const
    {
        return std::max(0, std::min(nullsk::kSets - 1, int(std::floor(double(value(0)) + 0.5))));
    }

    // @slider: a new instrument is asked of the loader (the voices stop, silent until it
    // arrives), then the other sliders
    void update()
    {
        const int k = setParam();
        if (k != fCurSet)
        {
            fCurSet = k;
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
                nullsk::readSet(int(want & 0xFF), p->notes);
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
