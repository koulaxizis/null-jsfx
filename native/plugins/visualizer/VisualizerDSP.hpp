/*
 * NULL JSFX - Visualizer, framework-independent DSP core
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Port of DATA/Effects/null_jsfx/visualizer.jsfx (the audio passes through untouched) and of the
 * listening in the @block and @sample of gfx/visualizer_gfx.jsfx, in the same order: the last
 * kRing samples of the mid and the side, and the envelopes of the level, the lows (below 200 Hz),
 * the mids and the highs (above 3 kHz) and of the loudest recent peak, copied to a View the
 * interface reads. No slider changes the audio.
 */

#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace nullviz {

static constexpr int kRing = 512; // VZ_N

// what the interface draws from; written by the audio thread, read by the UI (a torn read only
// draws one odd frame)
struct View {
    float mid[kRing] = {}, side[kRing] = {};
    std::atomic<int> w { 0 };            // the next sample's place in the ring
    std::atomic<float> level { 0.0f }, low { 0.0f }, mids { 0.0f }, high { 0.0f }, peak { 0.0f };
};

class Visualizer {
public:
    void setView(View* v) noexcept { fView = v; }

    // @block of the GFX file (it runs every block there; the rate is all it reads)
    void setSampleRate(double sr) noexcept
    {
        constexpr double kPi = 3.141592653589793;
        fC1 = 1.0 - std::exp(-2.0 * kPi * std::min(200.0, 0.45 * sr) / sr);
        fC2 = 1.0 - std::exp(-2.0 * kPi * std::min(3000.0, 0.45 * sr) / sr);
        fRel = std::exp(-1.0 / (0.15 * sr));
        fRpk = std::exp(-1.0 / (3.0 * sr));
    }

    // @init of the GFX file
    void reset() noexcept
    {
        fW = 0;
        fLp = fLp2 = fEl = fEm = fEh = fEv = fPk = 0.0;
        if (fView)
        {
            std::fill(fView->mid, fView->mid + kRing, 0.0f);
            std::fill(fView->side, fView->side + kRing, 0.0f);
        }
        publish();
    }

    void process(const float* inL, const float* inR, float* outL, float* outR, uint32_t frames) noexcept
    {
        for (uint32_t i = 0; i < frames; ++i)
        {
            const float l = inL[i], r = inR[i];
            listen(l, r);
            outL[i] = l;
            outR[i] = r;
        }
        publish();
    }

private:
    static constexpr double kTiny = 0.000000000001;

    void listen(double s0, double s1) noexcept
    {
        const double m = (s0 + s1) * 0.5, s = (s0 - s1) * 0.5;
        if (fView)
        {
            fView->mid[fW] = float(m);
            fView->side[fW] = float(s);
        }
        fW = (fW + 1) % kRing;
        fLp += (m - fLp) * fC1;
        fLp2 += (m - fLp2) * fC2;
        fEl = std::max(std::fabs(fLp), fEl * fRel);
        fEm = std::max(std::fabs(fLp2 - fLp), fEm * fRel);
        fEh = std::max(std::fabs(m - fLp2), fEh * fRel);
        fEv = std::max(std::max(std::fabs(s0), std::fabs(s1)), fEv * fRel);
        fPk = std::max(std::max(std::fabs(m), std::fabs(s)), fPk * fRpk);
        // no denormals in silence
        if (std::fabs(fLp) < kTiny) fLp = 0.0;
        if (std::fabs(fLp2) < kTiny) fLp2 = 0.0;
        if (fEl < kTiny) fEl = 0.0;
        if (fEm < kTiny) fEm = 0.0;
        if (fEh < kTiny) fEh = 0.0;
        if (fEv < kTiny) fEv = 0.0;
        if (fPk < kTiny) fPk = 0.0;
    }

    void publish() noexcept
    {
        if (!fView)
            return;
        fView->w.store(fW, std::memory_order_relaxed);
        fView->level.store(float(fEv), std::memory_order_relaxed);
        fView->low.store(float(fEl), std::memory_order_relaxed);
        fView->mids.store(float(fEm), std::memory_order_relaxed);
        fView->high.store(float(fEh), std::memory_order_relaxed);
        fView->peak.store(float(fPk), std::memory_order_relaxed);
    }

    View* fView = nullptr;
    int fW = 0;
    double fC1 = 0.0, fC2 = 0.0, fRel = 0.0, fRpk = 0.0;
    double fLp = 0.0, fLp2 = 0.0, fEl = 0.0, fEm = 0.0, fEh = 0.0, fEv = 0.0, fPk = 0.0;
};

} // namespace nullviz
