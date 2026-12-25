/*
 * NULL JSFX - is the host rendering offline? (Drum Kit, Sample Keys)
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * The JSFX reads a new kit or instrument inside @slider, so its next sample already plays it.
 * The native plugins read it on a loader thread while they play (never on the audio thread in
 * real time), silent until it arrives. In an offline render nothing waits for that thread: at
 * full speed a second of audio passes in a few milliseconds, so a kit file read in 1 s left
 * 0.9-1.25 s of the render silent (REAPER, 2026-12-24, Bible C65). Offline, the plugin reads
 * the new set inside process() instead, as the JSFX does.
 *
 * Offline means: the host said so (VST3 kOffline, CLAP render OFFLINE; DPF patch
 * render-mode.patch), or the blocks come faster than real time. REAPER tells plugins only with
 * its preference "Inform plug-ins of offline rendering state", so the second test is the one
 * that counts there: the audio the plugin has processed runs more than kLead seconds ahead of
 * the wall clock. Playing in real time the audio is never ahead by more than the host's
 * render-ahead buffer (REAPER's anticipative FX: 200 ms by default); a pause or a slow block
 * starts the count again. A render slower than real time is offline only when the host says so.
 */

#pragma once

#include <chrono>
#include <cstdint>

namespace nulljsfx {

class RenderSpeed {
public:
    static constexpr double kLead = 0.5;

    // audio thread, at the start of each block, before the block is processed
    void block(uint32_t frames, double sampleRate, bool hostOffline) noexcept
    {
        const Clock::time_point now = Clock::now();
        if (!fRunning)
        {
            fBase = now;
            fAudio = 0.0;
            fRunning = true;
        }
        const double lead = fAudio - std::chrono::duration<double>(now - fBase).count();
        if (lead < 0.0)
        {
            fBase = now;
            fAudio = 0.0;
        }
        fOffline = hostOffline || lead > kLead;
        if (sampleRate > 0.0)
            fAudio += double(frames) / sampleRate;
    }

    // this block runs without real-time pressure
    bool offline() const noexcept { return fOffline; }

private:
    using Clock = std::chrono::steady_clock;
    Clock::time_point fBase {};
    double fAudio = 0.0;
    bool fRunning = false;
    bool fOffline = false;
};

} // namespace nulljsfx
