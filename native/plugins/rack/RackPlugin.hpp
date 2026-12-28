/*
 * NULL JSFX - Rack (VST3/CLAP): the plugin class, shared by Plugin.cpp and UI.cpp (the interface
 * reads the engine directly for module names, modulation and meters; DISTRHO_PLUGIN_WANT_DIRECT_ACCESS)
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "DistrhoPlugin.hpp"
#include "NullBeatClock.hpp"
#include "NullWindowSize.hpp"
#include "RackEngine.hpp"
#include "../loudness_meter/LoudnessMeterDSP.hpp"

#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <memory>

START_NAMESPACE_DISTRHO

class RackPluginBase : public NullPluginWindow
{
public:
    RackPluginBase(const nulljsfx::ModuleDesc* const* modules, uint32_t numModules)
        : NullPluginWindow(rack::kNumParams, rack::kNumPresets, 6), // 4.0: + "scenes", 4.2: + "noiseprofiles", + "lufstarget"
          fEngine(new rack::RackEngine(modules, numModules)),
          fLoud(new nullloud::LoudnessMeter()), fLoudView(new nullloud::View())
    {
        fLoud->setView(fLoudView.get());
    }

    rack::RackEngine& engine() { return *fEngine; }

    // ---- the loudness meter (2026-12-05) ------------------------------------------------------
    // BS.1770 / EBU R128 on the rack's output, as the Loudness Meter plugin measures it
    // (loudness_meter/LoudnessMeterDSP.hpp): momentary, short-term, integrated, loudness range and
    // the highest true peak. It only reads the output, so the sound never changes. Integrated, LRA
    // and the maxima start again when the transport starts or the interface asks (resetLoudness).
    // The target is the line the interface draws them against: the "lufstarget" state, set from a
    // preset's name when it ends in "<n> LUFS" (the Mastering presets) and by the interface.

    const nullloud::View& loudness() const { return *fLoudView; }
    void resetLoudness() { fLoudReset.store(true, std::memory_order_release); }
    float lufsTarget() const { return fLufsTarget.load(std::memory_order_relaxed); }
    // seconds of signal (momentary above -70 LUFS) measured since the last reset: the Master
    // Assistant waits for enough of the song before it reads the integrated loudness
    float loudSeconds() const { return fLoudSecs.load(std::memory_order_relaxed); }

    // the target a preset name gives ("Master -14 LUFS": -14), or 0 for none
    static float targetFromName(const char* name)
    {
        const char* q = name ? std::strstr(name, " LUFS") : nullptr;
        if (!q)
            return 0.0f;
        const char* b = q;
        while (b > name && b[-1] != ' ')
            --b;
        const float v = float(std::atof(b));
        return v <= -5.0f && v >= -40.0f ? v : 0.0f;
    }

    // bumped whenever the slots, routes, scenes or preset name change (state, program or UI)
    uint32_t stateVersion() const { return fStateVersion.load(std::memory_order_acquire); }

protected:
    void bumpState() { fStateVersion.fetch_add(1, std::memory_order_release); }

    void setLufsTarget(float v)
    {
        if (std::isfinite(v) && v <= -5.0f && v >= -40.0f)
            fLufsTarget.store(v, std::memory_order_relaxed);
    }

    // after the engine, on the audio thread: the outputs pass through unchanged
    void measureLoudness(float* l, float* r, uint32_t frames, bool playing)
    {
        if (fLoudReset.exchange(false, std::memory_order_acq_rel) || (playing && !fWasPlaying))
        {
            fLoud->reset();
            fLoudSecs.store(0.0f, std::memory_order_relaxed);
        }
        fWasPlaying = playing;
        fLoud->process(l, r, l, r, frames, false);
        if (fLoudView->m.load(std::memory_order_relaxed) > -70.0f && fLoudRate > 0.0)
            fLoudSecs.store(fLoudSecs.load(std::memory_order_relaxed) + float(double(frames) / fLoudRate),
                            std::memory_order_relaxed);
    }

    void setLoudnessRate(double sr)
    {
        fLoud->setSampleRate(sr);
        fLoudRate = sr;
        fLoudSecs.store(0.0f, std::memory_order_relaxed);
    }

    std::unique_ptr<rack::RackEngine> fEngine;
    std::atomic<uint32_t> fStateVersion { 1 };
    NullBeatClock fClock;
    std::unique_ptr<nullloud::LoudnessMeter> fLoud;
    std::unique_ptr<nullloud::View> fLoudView;
    std::atomic<bool> fLoudReset { false };
    std::atomic<float> fLufsTarget { -14.0f };
    std::atomic<float> fLoudSecs { 0.0f };
    double fLoudRate = 0.0;
    bool fWasPlaying = false;
};

END_NAMESPACE_DISTRHO
