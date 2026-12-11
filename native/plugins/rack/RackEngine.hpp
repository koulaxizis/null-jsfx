/*
 * NULL JSFX - Rack: the engine (framework-free, used by Plugin.cpp and test/rack_test.cpp)
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Up to 8 modules in series. Per slot: On, Mix (dry delayed by the module's latency), Band (the
 * slot's own Linkwitz-Riley 4th-order crossovers at the two global frequencies; the module runs
 * on one band and the other bands, delayed by its latency, are added back: LP^2 + HP^2 is an
 * allpass, so what the module leaves alone stays flat) and Channel (Mid, Side, Left or Right:
 * the module gets that component on both inputs, its output is averaged, the other component
 * passes, delayed by its latency).
 *
 * Modulation, every kChunk samples: Macro 1-8, two LFOs (free or tempo-synced; sine, triangle,
 * saw up/down, square, random S&H by an exact Park-Miller step), an envelope follower of the
 * rack input and (added after 2.1) a 16-step sequencer (Steps 1..16, free in Hz or synced, Glide: a linear
 * ramp from the previous step over that share of each step), routed to slot values with depth
 * -1..1 of the value's range (log sliders in log space). A module's setValue is called only when
 * its effective (snapped) value changes.
 *
 * Added after 2.1, each off at its default so 2.1 sessions render bit for bit as before
 * (rack_test "identity" checks it against a copy of the 2.1 engine):
 * - Lanes: each slot is on lane A or B. With a slot on B, lane A and lane B each run the rack
 *   input through their own slots in order; the shorter lane is delayed to line up with the
 *   longer one (the rack reports the longer lane's latency) and Lane Mix blends them (0 = A,
 *   100 = B). With no slot on B, the rack is the single serial chain of 2.1, whatever Lane Mix.
 * - Feedback: the output of slot To is fed back into the input of slot From (From > To are
 *   swapped) with a delay of kChunk samples (the processing block, whatever the host's block
 *   size), through a DC blocker, a 40 Hz low cut, a 12 kHz high cut and a tanh soft clip.
 *   At 0 the loop is not computed.
 * - Keyed modules (RackKeyed.hpp, Sidechain Ducker) get the rack input as their key, delayed by
 *   the latency of the slots before them in their lane.
 * - Lanes C and D (4.0): a slot's Lane C/D moves it to lane C or D. With any slot off lane A, every
 *   lane in use (A always; B, C, D with a slot on them) runs the rack input through its slots, the
 *   lanes are lined up to the longest and summed with weights: A (1 - Lane Mix) x 2 / N and
 *   B Lane Mix x 2 / N when B is in use (else A 1 / N), C and D 1 / N, N the lanes in use, so two
 *   lanes A and B blend exactly as before. Each lane then has Gain, Pan (a balance), Mute and
 *   Solo (any solo mutes the lanes not soloed); at 0 dB, centre, off they change nothing.
 *
 * Threads: parameters are atomics (any thread). Module changes, routes and the sample rate are
 * set off the audio thread: the new module is created and prepared there, then swapped in under
 * a try-lock that process() takes per block; when it cannot, process() outputs the input delayed
 * by the last reported latency. Old modules are deleted outside the lock, never in process().
 * process() does not allocate.
 */

#pragma once

#include "NullModule.hpp"
#include "RackKeyed.hpp"
#include "RackParams.hpp"
#include "RackPresets.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace rack {

class SpinLock {
public:
    bool tryLock() noexcept { return !fFlag.test_and_set(std::memory_order_acquire); }
    void lock() noexcept
    {
        while (fFlag.test_and_set(std::memory_order_acquire))
            std::this_thread::yield();
    }
    void unlock() noexcept { fFlag.clear(std::memory_order_release); }

private:
    std::atomic_flag fFlag = ATOMIC_FLAG_INIT;
};

inline bool isLogSlider(const char* id, uint32_t index)
{
    for (uint32_t i = 0; i < kNumLogSliders; ++i)
        if (kLogSliders[i].index == index && std::strcmp(kLogSliders[i].id, id) == 0)
            return true;
    return false;
}

// ---- small DSP pieces ------------------------------------------------------------------------

// stereo delay line with a fixed power-of-two capacity, allocated once
struct DelayLine {
    std::vector<float> l, r;
    uint32_t mask = 0, pos = 0;

    void allocate(uint32_t frames) // frames: a power of two
    {
        l.assign(frames, 0.0f);
        r.assign(frames, 0.0f);
        mask = frames - 1;
        pos = 0;
    }
    void clear()
    {
        std::fill(l.begin(), l.end(), 0.0f);
        std::fill(r.begin(), r.end(), 0.0f);
    }
    uint32_t maxDelay() const { return mask; }
    // clears the last `frames` samples written (what delays up to frames - 1 read next)
    void clearRecent(uint32_t frames)
    {
        frames = std::min(frames, mask + 1);
        for (uint32_t i = 1; i <= frames; ++i)
            l[(pos - i) & mask] = r[(pos - i) & mask] = 0.0f;
    }
    // writes x, returns the sample written d samples ago (d = 0: x itself)
    inline void process(float xl, float xr, uint32_t d, float& yl, float& yr)
    {
        l[pos] = xl;
        r[pos] = xr;
        const uint32_t k = (pos - d) & mask;
        yl = l[k];
        yr = r[k];
        pos = (pos + 1) & mask;
    }
};

// stereo ring written a chunk at a time: read() taps it relative to the chunk being written
// (d = 0: the chunk's own samples, once written), advance() moves on to the next chunk
struct ChunkRing {
    std::vector<float> l, r;
    uint32_t mask = 0, pos = 0;

    void allocate(uint32_t frames) // frames: a power of two
    {
        l.assign(frames, 0.0f);
        r.assign(frames, 0.0f);
        mask = frames - 1;
        pos = 0;
    }
    void clear()
    {
        std::fill(l.begin(), l.end(), 0.0f);
        std::fill(r.begin(), r.end(), 0.0f);
    }
    uint32_t maxDelay(uint32_t chunk) const { return mask + 1 - chunk; }
    void write(const float* xl, const float* xr, uint32_t n)
    {
        for (uint32_t i = 0; i < n; ++i)
        {
            l[(pos + i) & mask] = xl[i];
            r[(pos + i) & mask] = xr[i];
        }
    }
    void read(uint32_t d, uint32_t n, float* ol, float* orr) const
    {
        for (uint32_t i = 0; i < n; ++i)
        {
            const uint32_t k = (pos + i - d) & mask;
            ol[i] = l[k];
            orr[i] = r[k];
        }
    }
    void advance(uint32_t n) { pos = (pos + n) & mask; }
};

// RBJ biquad, transposed direct form II in double
struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    enum Type { kLow, kHigh, kAll };
    void set(Type t, double f, double sr, double q = 0.7071067811865476)
    {
        const double w = 2.0 * M_PI * f / sr, cw = std::cos(w), al = std::sin(w) / (2.0 * q), a0 = 1.0 + al;
        switch (t)
        {
        case kLow:  b0 = (1.0 - cw) * 0.5; b1 = 1.0 - cw; b2 = b0; break;
        case kHigh: b0 = (1.0 + cw) * 0.5; b1 = -(1.0 + cw); b2 = b0; break;
        case kAll:  b0 = 1.0 - al; b1 = -2.0 * cw; b2 = 1.0 + al; break;
        }
        a1 = -2.0 * cw / a0;
        a2 = (1.0 - al) / a0;
        b0 /= a0; b1 /= a0; b2 /= a0;
    }
    void copyCoefs(const Biquad& o) { b0 = o.b0; b1 = o.b1; b2 = o.b2; a1 = o.a1; a2 = o.a2; }
    void reset() { z1 = z2 = 0.0; }
    inline double process(double x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

// three-band LR4 split of one channel: low (allpassed at f2 to match), mid and high
struct Split3 {
    Biquad lp1[2], hp1[2], lp2[2], hp2[2], ap2;

    void set(double f1, double f2, double sr)
    {
        Biquad l1, h1, l2, h2;
        l1.set(Biquad::kLow, f1, sr);
        h1.set(Biquad::kHigh, f1, sr);
        l2.set(Biquad::kLow, f2, sr);
        h2.set(Biquad::kHigh, f2, sr);
        for (int i = 0; i < 2; ++i)
        {
            lp1[i].copyCoefs(l1);
            hp1[i].copyCoefs(h1);
            lp2[i].copyCoefs(l2);
            hp2[i].copyCoefs(h2);
        }
        ap2.set(Biquad::kAll, f2, sr);
    }
    void reset()
    {
        for (int i = 0; i < 2; ++i)
        {
            lp1[i].reset(); hp1[i].reset(); lp2[i].reset(); hp2[i].reset();
        }
        ap2.reset();
    }
    inline void process(double x, double& lo, double& mid, double& hi)
    {
        lo = ap2.process(lp1[1].process(lp1[0].process(x)));
        const double h = hp1[1].process(hp1[0].process(x));
        mid = lp2[1].process(lp2[0].process(h));
        hi = hp2[1].process(hp2[0].process(h));
    }
};

// up to 5 bands (added in 4.0): LR4 crossovers in a cascade, each lower band passed through the
// allpasses of the crossovers above it, so the bands sum to an allpass (flat in level)
struct Split5 {
    Biquad lp[kMaxBands - 1][2], hp[kMaxBands - 1][2];
    Biquad ap[kMaxBands - 1][kMaxBands - 1]; // ap[k][j]: band k through crossover j's allpass (j > k)
    uint32_t bands = 0;

    void set(const double* f, uint32_t nb, double sr)
    {
        bands = nb;
        for (uint32_t k = 0; k + 1 < nb; ++k)
        {
            Biquad l, h, a;
            l.set(Biquad::kLow, f[k], sr);
            h.set(Biquad::kHigh, f[k], sr);
            a.set(Biquad::kAll, f[k], sr);
            for (int i = 0; i < 2; ++i)
            {
                lp[k][i].copyCoefs(l);
                hp[k][i].copyCoefs(h);
            }
            for (uint32_t b = 0; b < k; ++b)
                ap[b][k].copyCoefs(a);
        }
    }
    void reset()
    {
        for (uint32_t k = 0; k + 1 < kMaxBands; ++k)
        {
            for (int i = 0; i < 2; ++i)
            {
                lp[k][i].reset();
                hp[k][i].reset();
            }
            for (uint32_t j = 0; j + 1 < kMaxBands; ++j)
                ap[k][j].reset();
        }
    }
    // the bands of x (out[0..bands-1])
    inline void process(double x, double* out)
    {
        double rest = x;
        for (uint32_t k = 0; k + 1 < bands; ++k)
        {
            double b = lp[k][1].process(lp[k][0].process(rest));
            rest = hp[k][1].process(hp[k][0].process(rest));
            for (uint32_t j = k + 1; j + 1 < bands; ++j)
                b = ap[k][j].process(b);
            out[k] = b;
        }
        out[bands - 1] = rest;
    }
};

// ---- the engine ------------------------------------------------------------------------------

class RackEngine {
public:
    static constexpr uint32_t kChunk = 128;          // modulation and processing block
    static constexpr uint32_t kSlotDelay = 1u << 16; // per-slot dry / pass-through capacity
    static constexpr uint32_t kRackDelay = 1u << 18; // the rack's own dry / fallback capacity

    struct Time {
        double tempo = 120.0;
        double beat = 0.0;      // beat position (quarter notes) at the start of the block
        bool playing = false;
        bool valid = false;     // the host reported a tempo/BBT
    };

    RackEngine(const nulljsfx::ModuleDesc* const* modules, uint32_t numModules)
        : fModules(modules), fNumModules(numModules)
    {
        for (uint32_t i = 0; i < kNumParams; ++i)
        {
            char n[32], s[32];
            bool lg = false;
            const DISTRHO::SliderInfo in = paramInfo(i, n, sizeof(n), s, sizeof(s), &lg);
            fLog[i] = lg;
            fMin[i] = in.min;
            fMax[i] = in.max;
            fDef[i] = in.def;
            fParams[i].store(in.def, std::memory_order_relaxed);
        }
        for (Slot& s : fSlot)
        {
            s.dry.allocate(kSlotDelay);
            s.pass.allocate(kSlotDelay);
            for (auto& e : s.eff)
                e.store(0.0f, std::memory_order_relaxed);
        }
        fRackDry.allocate(kRackDelay);
        fAlignA.allocate(kRackDelay);
        fAlignB.allocate(kRackDelay);
        fAlignC.allocate(kRackDelay);
        fAlignD.allocate(kRackDelay);
        fKey.allocate(kRackDelay);
        fFbRing.allocate(2 * kChunk);
        for (auto& v : fSourceValue)
            v.store(0.0f, std::memory_order_relaxed);
        setSampleRate(44100.0);
    }

    ~RackEngine() = default;

    // ---- catalogue ---------------------------------------------------------------------------

    const nulljsfx::ModuleDesc* const* modules() const { return fModules; }
    uint32_t numModules() const { return fNumModules; }

    const nulljsfx::ModuleDesc* find(const char* id) const
    {
        if (!id || !*id)
            return nullptr;
        for (uint32_t i = 0; i < fNumModules; ++i)
            if (std::strcmp(fModules[i]->id, id) == 0)
                return fModules[i];
        return nullptr;
    }

    // ---- parameters (any thread) -------------------------------------------------------------

    float param(uint32_t i) const { return i < kNumParams ? fParams[i].load(std::memory_order_relaxed) : 0.0f; }
    void setParam(uint32_t i, float v)
    {
        // held in the parameter's range; NaN becomes the default (in-range values pass unchanged)
        if (i >= kNumParams)
            return;
        if (!std::isfinite(v))
            v = fDef[i];
        fParams[i].store(v < fMin[i] ? fMin[i] : (v > fMax[i] ? fMax[i] : v), std::memory_order_relaxed);
    }

    // ---- setup (never on the audio thread) ---------------------------------------------------

    void setSampleRate(double sr)
    {
        fLock.lock();
        fSampleRate = sr;
        for (Slot& s : fSlot)
        {
            if (s.mod)
                s.mod->setSampleRate(sr);
            s.split[0].reset();
            s.split[1].reset();
            s.split5[0].reset();
            s.split5[1].reset();
            s.dry.clear();
            s.pass.clear();
        }
        fRackDry.clear();
        fCmpWet.set(sr);
        fCmpDry.set(sr);
        fCmpGain = 1.0;
        fCmpMix = 0.0;
        fCmpCoef = 1.0 - std::exp(-1.0 / (3.0 * sr));   // the mean square over about 3 s (short-term)
        fCmpFade = 1.0 - std::exp(-1.0 / (0.02 * sr));  // 20 ms between the chain and the input
        fXLow = fXHigh = -1.0f;
        fSplitKey = -1.0;
        fOutSplit[0].reset();
        fOutSplit[1].reset();
        fEnv = 0.0;
        fLfoPhase[0] = fLfoPhase[1] = 0.0;
        fLfoCycle[0] = fLfoCycle[1] = -1;
        fSeqPos = 0.0;
        fRandPhase = fRandFrom = fRandTo = 0.0;
        fRandSeed = 4242.0;
        fFollowN = 0;
        fFollowEnv = 0.0;
        fAdsrLevel = fAdsrValue = fAdsrRelFrom = 0.0;
        fAdsrStage = 0;
        fAdsrGate = false;
        fAdsrAudioGate = false;
        std::memset(fNoteOn, 0, sizeof(fNoteOn));
        fNumHeld = 0;
        fLastNote = -1;
        fVelocity = fNoteSeen = fNoteUsed = 0.0;
        for (int k = 0; k < 4; ++k)
            fMidiTarget[k] = fMidiValue[k] = 0.0;
        fMidiCount = 0;
        std::memset(fPitchBuf, 0, sizeof(fPitchBuf));
        fPitchPos = fPitchHop = fPitchAccN = 0;
        fPitchDec = uint32_t(std::max(1.0, std::round(sr / 12000.0)));
        fPitchAcc = fPitchTarget = fPitchOut = 0.0;
        fAlignA.clear();
        fAlignB.clear();
        fAlignC.clear();
        fAlignD.clear();
        fKey.clear();
        fFbRing.clear();
        fLanesActive = fFbActive = false;
        // the feedback loop's filters: DC blocker (10 Hz), low cut (40 Hz), high cut (12 kHz)
        fFbDc = std::exp(-2.0 * M_PI * 10.0 / sr);
        fFbLc = std::exp(-2.0 * M_PI * 40.0 / sr);
        fFbHc = std::exp(-2.0 * M_PI * std::min(12000.0, 0.45 * sr) / sr);
        fLock.unlock();
    }
    double sampleRate() const { return fSampleRate; }

    const nulljsfx::ModuleDesc* slotModule(uint32_t slot) const { return slot < kSlots ? fSlot[slot].desc : nullptr; }
    const char* slotId(uint32_t slot) const
    {
        const nulljsfx::ModuleDesc* d = slotModule(slot);
        return d ? d->id : "";
    }

    // Sets all 8 slots (ids; unknown or empty = no module). A slot that keeps its module keeps
    // it; a module that moved to another slot moves with its instance and its slot parameters
    // (a reorder); every other slot gets a new module with its values reset to the defaults.
    // Returns false if an id is unknown (that slot is left empty).
    bool setSlots(const std::string ids[kSlots])
    {
        bool ok = true;
        const nulljsfx::ModuleDesc* want[kSlots];
        for (uint32_t i = 0; i < kSlots; ++i)
        {
            want[i] = find(ids[i].c_str());
            if (!want[i] && !ids[i].empty())
                ok = false;
        }
        // which old slot each new slot takes its instance from (-1 = a new one)
        int from[kSlots];
        bool used[kSlots] = {};
        for (uint32_t i = 0; i < kSlots; ++i)
        {
            from[i] = -1;
            if (want[i] && fSlot[i].desc == want[i])
            {
                from[i] = int(i);
                used[i] = true;
            }
        }
        for (uint32_t i = 0; i < kSlots; ++i)
            if (want[i] && from[i] < 0)
                for (uint32_t j = 0; j < kSlots; ++j)
                    if (!used[j] && fSlot[j].desc == want[i] && !(want[j] == fSlot[j].desc))
                    {
                        from[i] = int(j);
                        used[j] = true;
                        break;
                    }
        // create the new modules here, off the audio thread
        std::unique_ptr<nulljsfx::Module> fresh[kSlots];
        for (uint32_t i = 0; i < kSlots; ++i)
            if (want[i] && from[i] < 0)
            {
                fresh[i].reset(want[i]->create());
                fresh[i]->setSampleRate(fSampleRate);
                for (uint32_t v = 0; v < want[i]->numSliders && v < kValues; ++v)
                    fresh[i]->setValue(v, want[i]->sliders[v].def);
            }

        std::unique_ptr<nulljsfx::Module> old[kSlots];
        fLock.lock();
        Moved moved[kSlots];
        for (uint32_t j = 0; j < kSlots; ++j)
        {
            moved[j].mod = std::move(fSlot[j].mod);
            moved[j].desc = fSlot[j].desc;
            std::memcpy(moved[j].applied, fSlot[j].applied, sizeof(moved[j].applied));
            for (uint32_t p = 0; p < kSlotParams; ++p)
                moved[j].params[p] = param(slotParam(j, p));
            moved[j].lane = param(laneParam(j));
            moved[j].laneX = param(laneXParam(j));
            moved[j].split = param(splitParam(j));
        }
        for (uint32_t i = 0; i < kSlots; ++i)
        {
            Slot& s = fSlot[i];
            if (from[i] >= 0)
            {
                Moved& m = moved[from[i]];
                s.mod = std::move(m.mod);
                s.desc = m.desc;
                std::memcpy(s.applied, m.applied, sizeof(s.applied));
                if (from[i] != int(i))
                {
                    for (uint32_t p = 0; p < kSlotParams; ++p)
                        setParam(slotParam(i, p), m.params[p]);
                    setParam(laneParam(i), m.lane);
                    setParam(laneXParam(i), m.laneX);
                    setParam(splitParam(i), m.split);
                    resetSlotAudio(s);
                }
            }
            else
            {
                s.mod = std::move(fresh[i]);
                s.desc = want[i];
                resetSlotAudio(s);
                for (uint32_t v = 0; v < kValues; ++v)
                {
                    float def = 0.0f;
                    if (s.desc && v < s.desc->numSliders)
                    {
                        def = plainToValue(s.desc->sliders[v], isLogSlider(s.desc->id, v), s.desc->sliders[v].def);
                        s.applied[v] = s.desc->sliders[v].def;
                    }
                    setParam(valueParam(i, v), def);
                }
            }
            for (uint32_t v = 0; v < kValues; ++v)
                s.log[v] = s.desc && v < s.desc->numSliders && isLogSlider(s.desc->id, v);
            s.keyed = dynamic_cast<KeyedModule*>(s.mod.get());
        }
        for (uint32_t j = 0; j < kSlots; ++j)
            old[j] = std::move(moved[j].mod); // the instances nobody took
        fLock.unlock();
        // 4.2: module data loaded with the state before the slots (DPF loads the states in key
        // order, "noiseprofiles" before "slots") goes to the modules now in those slots
        for (uint32_t i = 0; i < kSlots; ++i)
        {
            if (fSlot[i].mod && !fPendingData[i].empty())
                fSlot[i].mod->loadData(fPendingData[i].c_str());
            fPendingData[i].clear();
        }
        // old[] is deleted here, outside the lock
        fVersion.fetch_add(1, std::memory_order_release);
        return ok;
    }

    // 4.2: the data of the module in each slot beyond its values (state "noiseprofiles"; "" =
    // none), main thread only, like setSlots
    std::string moduleData(uint32_t slot) const
    {
        return slot < kSlots && fSlot[slot].mod ? fSlot[slot].mod->saveData() : std::string();
    }
    // goes to the modules in the slots now and, if the slots are set next (a saved state), to
    // the modules then in them
    void setModuleData(const std::string data[kSlots])
    {
        for (uint32_t i = 0; i < kSlots; ++i)
        {
            fPendingData[i] = data[i];
            if (fSlot[i].mod && !data[i].empty())
                fSlot[i].mod->loadData(data[i].c_str());
        }
    }

    bool setSlot(uint32_t slot, const char* id)
    {
        std::string ids[kSlots];
        for (uint32_t i = 0; i < kSlots; ++i)
            ids[i] = slotId(i);
        if (slot < kSlots)
            ids[slot] = id ? id : "";
        return setSlots(ids);
    }

    void setRoutes(const Route* r, uint32_t n)
    {
        fLock.lock();
        fNumRoutes = 0;
        for (uint32_t i = 0; i < n && fNumRoutes < kMaxRoutes; ++i)
            if (r[i].source >= 0 && r[i].source < kNumSources && r[i].value >= 0 &&
                ((r[i].slot >= 0 && r[i].slot < int(kSlots) && r[i].value < int(kValues)) ||
                 (r[i].slot == kModSlot && r[i].value < int(kNumModTargets))))
                fRoutes[fNumRoutes++] = r[i];
        fLock.unlock();
        fVersion.fetch_add(1, std::memory_order_release);
    }

    uint32_t routes(Route* out) const
    {
        const_cast<SpinLock&>(fLock).lock();
        const uint32_t n = fNumRoutes;
        for (uint32_t i = 0; i < n; ++i)
            out[i] = fRoutes[i];
        const_cast<SpinLock&>(fLock).unlock();
        return n;
    }

    // ---- presets -----------------------------------------------------------------------------

    // What a preset sets: the slots' module ids, every parameter (the defaults, the modules'
    // default values, then the preset's own) and the routes
    struct PresetState {
        std::string ids[kSlots];
        float params[kNumParams];
        Route routes[kMaxRoutes];
        uint32_t numRoutes = 0;
    };

    // Resolves a preset against this build's modules. Returns false (and the reasons in err) if
    // it names a module, slider, source or global this build does not have; the rest still
    // resolves.
    bool resolvePreset(const Preset& p, PresetState& out, std::string* err = nullptr) const
    {
        bool ok = true;
        auto fail = [&](const std::string& why) {
            ok = false;
            if (err)
                *err += (err->empty() ? "" : "; ") + why;
        };
        for (uint32_t i = 0; i < kNumParams; ++i)
        {
            char n[32], s[32];
            out.params[i] = paramInfo(i, n, sizeof(n), s, sizeof(s)).def;
        }
        for (uint32_t i = 0; i < kSlots; ++i)
        {
            out.ids[i].clear();
            for (uint32_t v = 0; v < kValues; ++v)
                out.params[valueParam(i, v)] = 0.0f;
        }
        for (uint32_t i = 0; i < p.numSlots && i < kSlots; ++i)
        {
            const PresetSlot& ps = p.slots[i];
            const nulljsfx::ModuleDesc* d = find(ps.id);
            if (!d)
            {
                fail(std::string("no module ") + ps.id);
                continue;
            }
            out.ids[i] = ps.id;
            out.params[slotParam(i, kSlotOn)] = ps.on ? 1.0f : 0.0f;
            out.params[slotParam(i, kSlotMix)] = ps.mix;
            out.params[slotParam(i, kSlotBand)] = float(ps.band);
            out.params[slotParam(i, kSlotChannel)] = float(ps.channel);
            out.params[laneParam(i)] = ps.lane == kLaneB ? 1.0f : 0.0f;
            out.params[laneXParam(i)] = ps.lane == kLaneC ? 1.0f : ps.lane == kLaneD ? 2.0f : 0.0f;
            out.params[splitParam(i)] = float(std::min<uint32_t>(ps.split, kMaxBands));
            for (uint32_t v = 0; v < d->numSliders && v < kValues; ++v)
                out.params[valueParam(i, v)] = plainToValue(d->sliders[v], isLogSlider(d->id, v), d->sliders[v].def);
            for (uint32_t k = 0; k < ps.numValues; ++k)
            {
                const PresetValue& pv = ps.values[k];
                if (pv.index >= d->numSliders || pv.index >= kValues)
                {
                    fail(std::string(d->id) + " has no slider " + std::to_string(pv.index + 1));
                    continue;
                }
                const DISTRHO::SliderInfo& in = d->sliders[pv.index];
                if (pv.value < in.min || pv.value > in.max)
                    fail(std::string(d->id) + " " + pv.name + " out of range");
                out.params[valueParam(i, pv.index)] = plainToValue(in, isLogSlider(d->id, pv.index), pv.value);
            }
        }
        for (uint32_t k = 0; k < p.numGlobals; ++k)
        {
            const PresetGlobal& g = p.globals[k];
            const int gi = globalFromSymbol(g.symbol);
            if (gi < 0)
            {
                fail(std::string("no parameter ") + g.symbol);
                continue;
            }
            float v = g.value;
            char gn[32], gs[32];
            const DISTRHO::SliderInfo in = paramInfo(uint32_t(gi), gn, sizeof(gn), gs, sizeof(gs));
            if (g.option)
            {
                int found = -1;
                const int n = in.options ? int(in.max - in.min + 0.5f) + 1 : 0;
                for (int o = 0; o < n; ++o)
                    if (std::strcmp(in.options[o], g.option) == 0)
                        found = o;
                if (found < 0)
                {
                    fail(std::string(g.symbol) + " has no option " + g.option);
                    continue;
                }
                v = in.min + float(found);
            }
            else if (v < in.min || v > in.max)
                fail(std::string(g.symbol) + " out of range");
            out.params[gi] = v;
        }
        out.numRoutes = 0;
        for (uint32_t k = 0; k < p.numRoutes && out.numRoutes < kMaxRoutes; ++k)
        {
            const PresetRoute& pr = p.routes[k];
            const int src = sourceFromSymbol(pr.source);
            const bool modTarget = pr.slot == uint32_t(kModSlot) && pr.value < kNumModTargets;
            if (src < 0 || (!modTarget && (pr.slot >= kSlots || pr.value >= kValues)))
            {
                fail(std::string("bad route from ") + pr.source);
                continue;
            }
            Route& r = out.routes[out.numRoutes++];
            r.source = src;
            r.slot = pr.slot;
            r.value = pr.value;
            r.depth = pr.depth;
            r.curve = pr.curve;
        }
        return ok;
    }

    // 4.0: the scenes of preset p (resolved into st) into sc: each is the preset as resolved, with
    // its changed values; a preset without scenes leaves all of them unused. Returns false (and
    // the reasons in err) for a value that names no slot, slider or macro.
    bool presetScenes(const Preset& p, const PresetState& st, Scene* sc, std::string* err = nullptr) const
    {
        bool ok = true;
        for (uint32_t k = 0; k < kScenes; ++k)
        {
            sc[k] = Scene();
            if (k >= p.numScenes)
                continue;
            sc[k].used = true;
            for (uint32_t i = 0; i < kSlots; ++i)
            {
                sc[k].ids[i] = st.ids[i];
                sc[k].vals[i][0] = st.params[slotParam(i, kSlotMix)];
                for (uint32_t v = 0; v < kValues; ++v)
                    sc[k].vals[i][1 + v] = st.params[valueParam(i, v)];
            }
            for (uint32_t m = 0; m < 8; ++m)
                sc[k].macros[m] = st.params[kMacro1 + m];
        }
        for (uint32_t j = 0; j < p.numSceneValues; ++j)
        {
            const PresetSceneValue& v = p.sceneValues[j];
            const nulljsfx::ModuleDesc* d = v.slot < kSlots ? find(st.ids[v.slot].c_str()) : nullptr;
            bool good = v.scene < p.numScenes && v.scene < kScenes;
            if (good && v.slot == kSlots)
                good = v.value >= 0 && v.value < 8;
            else if (good)
                good = d && v.value >= -1 && v.value < int(std::min<uint32_t>(d->numSliders, kValues));
            if (!good)
            {
                ok = false;
                if (err)
                    *err += (err->empty() ? "" : "; ") + std::string("bad scene value ") + v.name;
                continue;
            }
            if (v.slot == kSlots)
                sc[v.scene].macros[v.value] = v.plain;
            else if (v.value < 0)
                sc[v.scene].vals[v.slot][0] = v.plain;
            else
                sc[v.scene].vals[v.slot][1 + v.value] = plainToValue(d->sliders[v.value], isLogSlider(d->id, uint32_t(v.value)), v.plain);
        }
        return ok;
    }

    // Loads a preset: fresh modules in every slot, every parameter, the routes and (4.0) its scenes.
    bool loadPreset(const Preset& p, std::string* err = nullptr)
    {
        std::unique_ptr<PresetState> st(new PresetState());
        bool ok = resolvePreset(p, *st, err);
        std::string none[kSlots];
        setSlots(none);
        setSlots(st->ids);
        for (uint32_t i = 0; i < kNumParams; ++i)
            setParam(i, st->params[i]);
        setRoutes(st->routes, st->numRoutes);
        std::unique_ptr<Scene[]> sc(new Scene[kScenes]);
        ok = presetScenes(p, *st, sc.get(), err) && ok;
        setScenes(sc.get()); // none for a preset without scenes
        fPresetName = p.name;
        return ok;
    }

    // 4.0 scenes: swapped in under the lock (strings swap without allocating)
    void setScenes(Scene* sc)
    {
        fLock.lock();
        for (uint32_t k = 0; k < kScenes; ++k)
            std::swap(fScenes[k], sc[k]);
        fLock.unlock();
        fVersion.fetch_add(1, std::memory_order_release);
    }

    void scenes(Scene* out) const
    {
        const_cast<SpinLock&>(fLock).lock();
        for (uint32_t k = 0; k < kScenes; ++k)
            out[k] = fScenes[k];
        const_cast<SpinLock&>(fLock).unlock();
    }

    std::string presetName() const { return fPresetName; }
    void setPresetName(const std::string& n) { fPresetName = n; }

    // ---- state for the interface (read from any thread; torn reads are harmless) -------------

    uint32_t version() const { return fVersion.load(std::memory_order_acquire); }
    uint32_t latency() const { return fLatency.load(std::memory_order_relaxed); }

    // the reference song (the Rack's sidechain) for the next process() call only; Compare's
    // Reference plays it at the chain's loudness. Without one (nullptr), Reference plays silence.
    void setReference(const float* l, const float* r)
    {
        fRefL = l;
        fRefR = r;
    }
    uint32_t slotLatency(uint32_t s) const { return s < kSlots ? fSlot[s].latency.load(std::memory_order_relaxed) : 0; }
    // the effective (modulated) normalized value of a slot value
    float effective(uint32_t slot, uint32_t v) const
    {
        return slot < kSlots && v < kValues ? fSlot[slot].eff[v].load(std::memory_order_relaxed) : 0.0f;
    }
    // the current value of a modulation source (macros, env 0..1; LFOs -1..1)
    float sourceValue(int src) const
    {
        return src >= 0 && src < kNumSources ? fSourceValue[src].load(std::memory_order_relaxed) : 0.0f;
    }
    float lfoPhase(int i) const { return fLfoPhaseOut[i & 1].load(std::memory_order_relaxed); }
    // the step the sequencer is on (0..15)
    int seqStep() const { return fSeqStepOut.load(std::memory_order_relaxed); }
    float inputPeak() const { return fInPeak.load(std::memory_order_relaxed); }
    float outputPeak() const { return fOutPeak.load(std::memory_order_relaxed); }

    // the plain value a slot value parameter (0..1) means for the slot's module
    float plainValue(uint32_t slot, uint32_t v, float norm) const
    {
        const nulljsfx::ModuleDesc* d = slotModule(slot);
        if (!d || v >= d->numSliders)
            return 0.0f;
        return valueToPlain(d->sliders[v], isLogSlider(d->id, v), norm);
    }

    // ---- audio -------------------------------------------------------------------------------

    void process(const float* inL, const float* inR, float* outL, float* outR, uint32_t frames, const Time& time)
    {
        if (!fLock.tryLock())
        {
            // a module is being swapped: the input, delayed by the last latency
            const uint32_t d = std::min(fLatency.load(std::memory_order_relaxed), fRackDry.maxDelay());
            for (uint32_t i = 0; i < frames; ++i)
            {
                float l, r;
                fRackDry.process(inL[i], inR[i], d, l, r);
                outL[i] = l;
                outR[i] = r;
            }
            for (uint32_t ev = 0; ev < fMidiCount; ++ev)
                midiEvent(fMidiEvents[ev]);
            fMidiCount = 0;
            fRefL = fRefR = nullptr;
            return;
        }
        Time t = time;
        uint32_t ev = 0;
        for (uint32_t done = 0; done < frames;)
        {
            const uint32_t n = std::min(kChunk, frames - done);
            // the MIDI of this chunk reaches the sources before it (chunk resolution, as all
            // modulation)
            for (; ev < fMidiCount && fMidiEvents[ev].frame < done + n; ++ev)
                midiEvent(fMidiEvents[ev]);
            fRefOff = done;
            processChunk(inL + done, inR + done, outL + done, outR + done, n, t);
            done += n;
            const double tempo = t.tempo > 0.0 ? t.tempo : 120.0;
            if (t.playing)
                t.beat += double(n) / fSampleRate * tempo / 60.0;
        }
        for (; ev < fMidiCount; ++ev)
            midiEvent(fMidiEvents[ev]);
        fMidiCount = 0;
        fRefL = fRefR = nullptr; // valid for one call only
        fLock.unlock();
    }

    // 4.0: the MIDI input. The events of the next process() call only, in frame order; the
    // pointer must stay valid during that call. Notes, CCs, pressure and bend feed the MIDI sources.
    struct MidiEvent {
        uint32_t frame;
        uint8_t size;
        uint8_t data[3];
    };
    void setMidi(const MidiEvent* events, uint32_t count)
    {
        fMidiEvents = events;
        fMidiCount = events ? count : 0;
    }

private:
    struct Slot {
        std::unique_ptr<nulljsfx::Module> mod;
        const nulljsfx::ModuleDesc* desc = nullptr;
        float applied[kValues] = {};
        bool log[kValues] = {};
        DelayLine dry, pass;
        Split3 split[2];
        Split5 split5[2]; // added in 4.0
        std::atomic<float> eff[kValues];
        std::atomic<uint32_t> latency { 0 };
        KeyedModule* keyed = nullptr; // mod, when it takes a key
    };

    struct Moved {
        std::unique_ptr<nulljsfx::Module> mod;
        const nulljsfx::ModuleDesc* desc = nullptr;
        float applied[kValues] = {};
        float params[kSlotParams] = {};
        float lane = 0.0f, laneX = 0.0f, split = 0.0f;
    };

    void resetSlotAudio(Slot& s)
    {
        s.dry.clear();
        s.pass.clear();
        s.split[0].reset();
        s.split[1].reset();
        s.split5[0].reset();
        s.split5[1].reset();
        s.latency.store(0, std::memory_order_relaxed);
    }

    // ---- modulation sources ------------------------------------------------------------------

    double lfoShape(int shape, double ph, int lfo) const
    {
        switch (shape)
        {
        case 0: return std::sin(2.0 * M_PI * ph);
        case 1: return ph < 0.25 ? 4.0 * ph : (ph < 0.75 ? 2.0 - 4.0 * ph : 4.0 * ph - 4.0);
        case 2: return 2.0 * ph - 1.0;
        case 3: return 1.0 - 2.0 * ph;
        case 4: return ph < 0.5 ? 1.0 : -1.0;
        default: return fLfoHeld[lfo];
        }
    }

    // exact Park-Miller minimal standard step (16807 * seed mod 2^31 - 1), in doubles
    static double parkMiller(double& seed)
    {
        seed = std::fmod(16807.0 * seed, 2147483647.0);
        return seed / 2147483647.0;
    }

    // 4.0: with Scenes on, the values Scene Morph gives (fSceneOn false: the parameters)
    void updateScenes()
    {
        fSceneOn = false;
        if (param(kScenesOn) < 0.5f)
            return;
        int used[kScenes], nu = 0;
        for (uint32_t k = 0; k < kScenes; ++k)
            if (fScenes[k].used)
                used[nu++] = int(k);
        if (!nu)
            return;
        fSceneOn = true;
        const double pos = double(clamp01(modParam(kSceneMorph) / 100.0f)) * double(nu - 1);
        const int ia = std::min(nu - 1, int(std::floor(pos))), ib = std::min(nu - 1, ia + 1);
        const float t = float(pos - double(ia));
        const Scene& A = fScenes[used[ia]];
        const Scene& B = fScenes[used[ib]];
        for (uint32_t m = 0; m < 8; ++m)
            fSceneMacro[m] = A.macros[m] + (B.macros[m] - A.macros[m]) * t;
        for (uint32_t sl = 0; sl < kSlots; ++sl)
        {
            const nulljsfx::ModuleDesc* d = fSlot[sl].desc;
            const bool va = d && A.ids[sl] == d->id, vb = d && B.ids[sl] == d->id;
            fSceneSlot[sl] = va || vb;
            if (!fSceneSlot[sl])
                continue;
            const Scene& a = va ? A : B;
            const Scene& b = vb ? B : A;
            const float tt = va && vb ? t : 0.0f;
            fSceneVal[sl][0] = a.vals[sl][0] + (b.vals[sl][0] - a.vals[sl][0]) * tt;
            const uint32_t nv = std::min<uint32_t>(d->numSliders, kValues);
            for (uint32_t v = 0; v < kValues; ++v)
            {
                const float x = a.vals[sl][1 + v], y = b.vals[sl][1 + v];
                // stepped sliders (options, steps of 1 or more) switch half way
                const bool stepped = v < nv && (d->sliders[v].options || d->sliders[v].step >= 1.0f);
                fSceneVal[sl][1 + v] = stepped ? (tt < 0.5f ? x : y) : x + (y - x) * tt;
            }
        }
    }

    // a slot value's base (before modulation): the scene's with Scenes on, else the parameter
    float baseValue(uint32_t s, uint32_t v) const
    {
        return fSceneOn && fSceneSlot[s] ? fSceneVal[s][1 + v] : param(valueParam(s, v));
    }

    // 4.0: a modulator setting moved by the routes to it (from the sources of the chunk before):
    // the parameter itself when no route moves it
    float modParam(uint32_t p) const
    {
        for (uint32_t k = 0; k < kNumModTargets; ++k)
            if (kModTargets[k] == p)
            {
                if (fModOff[k] == 0.0f)
                    return param(p);
                const double lo = fMin[p], hi = fMax[p], v = param(p);
                double t = fLog[p] ? std::log(v / lo) / std::log(hi / lo) : (v - lo) / (hi - lo);
                t = std::min(1.0, std::max(0.0, t + double(fModOff[k])));
                return float(fLog[p] ? lo * std::pow(hi / lo, t) : lo + (hi - lo) * t);
            }
        return param(p);
    }

    void updateSources(const float* l, const float* r, uint32_t n, const Time& t)
    {
        for (uint32_t k = 0; k < kNumModTargets; ++k)
            fModOff[k] = 0.0f;
        for (uint32_t i = 0; i < fNumRoutes; ++i)
            if (fRoutes[i].slot == kModSlot)
                fModOff[fRoutes[i].value] += fRoutes[i].depth * remap(fSrc[fRoutes[i].source], fRoutes[i].curve);

        for (int m = 0; m < 8; ++m)
            fSrc[kSrcMacro1 + m] = clamp01((fSceneOn ? fSceneMacro[m] : param(kMacro1 + m)) / 100.0f);

        const double tempo = t.tempo > 0.0 ? t.tempo : 120.0;
        for (int k = 0; k < 2; ++k)
        {
            const uint32_t base = k ? kLfo2Rate : kLfo1Rate;
            const int sync = int(std::lround(param(base + 1)));
            const int shape = int(std::lround(param(base + 2)));
            const double beats = sync > 0 && sync < 16 ? kSyncBeats[sync] : 0.0;
            double ph;
            long long cycle;
            if (beats > 0.0 && t.playing && t.valid)
            {
                const double c = t.beat / beats;
                cycle = (long long)std::floor(c);
                ph = c - std::floor(c);
                fLfoPhase[k] = ph;
            }
            else
            {
                ph = fLfoPhase[k];
                cycle = fLfoCycle[k] < 0 ? 0 : fLfoCycle[k];
            }
            if (cycle != fLfoCycle[k])
            {
                fLfoHeld[k] = parkMiller(fSeed[k]) * 2.0 - 1.0;
                fLfoCycle[k] = cycle;
            }
            fSrc[k ? kSrcLfo2 : kSrcLfo1] = float(lfoShape(shape, ph, k));
            fLfoPhaseOut[k].store(float(ph), std::memory_order_relaxed);
            if (!(beats > 0.0 && t.playing && t.valid))
            {
                // free running: Hz, or the synced note at the host tempo while stopped
                const double hz = beats > 0.0 ? tempo / 60.0 / beats : double(modParam(base));
                double next = fLfoPhase[k] + hz * double(n) / fSampleRate;
                if (next >= 1.0)
                {
                    next -= std::floor(next);
                    fLfoCycle[k] = fLfoCycle[k] + 1; // a new S&H value for the new cycle
                    fLfoHeld[k] = parkMiller(fSeed[k]) * 2.0 - 1.0;
                }
                fLfoPhase[k] = next;
            }
        }

        // envelope follower of the rack input (after the input gain)
        const double att = std::exp(-1.0 / (std::max(0.1f, param(kEnvAttack)) * 0.001 * fSampleRate));
        const double rel = std::exp(-1.0 / (std::max(1.0f, param(kEnvRelease)) * 0.001 * fSampleRate));
        double e = fEnv;
        for (uint32_t i = 0; i < n; ++i)
        {
            const double x = std::max(std::fabs(double(l[i])), std::fabs(double(r[i])));
            e = x > e ? att * e + (1.0 - att) * x : rel * e + (1.0 - rel) * x;
        }
        fEnv = e < 1e-30 ? 0.0 : e;
        const double g = std::pow(10.0, double(modParam(kEnvGain)) / 20.0);
        fSrc[kSrcEnv] = float(std::min(1.0, fEnv * g));

        // step sequencer: the position in steps, from the host's beat when synced and playing,
        // else running at Rate (or the synced note at the host tempo while stopped)
        {
            const int steps = std::max(1, std::min(int(kSeqSteps), int(std::lround(param(kSeqLength)))));
            const int sync = int(std::lround(param(kSeqSync)));
            const double beats = sync > 0 && sync < 16 ? kSyncBeats[sync] : 0.0; // per step
            const bool locked = beats > 0.0 && t.playing && t.valid;
            double pos = locked ? t.beat / beats : fSeqPos;
            pos = std::fmod(pos, double(steps));
            if (pos < 0.0)
                pos += double(steps);
            int k = int(std::floor(pos));
            if (k >= steps)
                k = steps - 1;
            const double frac = pos - double(k);
            const double cur = clamp01(param(kSeqStep1 + uint32_t(k)));
            const double prev = clamp01(param(kSeqStep1 + uint32_t((k + steps - 1) % steps)));
            const double glide = std::min(1.0, std::max(0.0, double(param(kSeqGlide)) / 100.0));
            fSrc[kSrcSeq] = float(glide > 0.0 && frac < glide ? prev + (cur - prev) * frac / glide : cur);
            fSeqStepOut.store(k, std::memory_order_relaxed);
            if (locked)
                fSeqPos = pos;
            else
            {
                const double rate = beats > 0.0 ? tempo / 60.0 / beats : double(modParam(kSeqRate)); // steps/s
                fSeqPos = std::fmod(pos + rate * double(n) / fSampleRate, double(steps));
            }
        }

        updateNewSources(l, r, n);

        for (int s = 0; s < kNumSources; ++s)
            fSourceValue[s].store(fSrc[s], std::memory_order_relaxed);
    }

    // ---- the 4.0 modulators ------------------------------------------------------------------

    void releaseNote(int note)
    {
        if (!fNoteOn[note])
            return;
        fNoteOn[note] = false;
        uint32_t j = 0;
        for (uint32_t i = 0; i < fNumHeld; ++i)
            if (fHeld[i] != note)
                fHeld[j++] = fHeld[i];
        fNumHeld = j;
        if (fNumHeld)
            fLastNote = fHeld[fNumHeld - 1];
    }

    void allNotesOff()
    {
        std::memset(fNoteOn, 0, sizeof(fNoteOn));
        fNumHeld = 0;
    }

    void midiEvent(const MidiEvent& e)
    {
        if (e.size < 1)
            return;
        const uint8_t st = e.data[0];
        if (st < 0x80 || st >= 0xF0)
            return;
        const int ch = int(std::lround(param(kMidiChannel)));
        if (ch >= 1 && ch <= 16 && (st & 0x0F) != ch - 1)
            return;
        const uint8_t a = e.size > 1 ? e.data[1] & 0x7F : 0, b = e.size > 2 ? e.data[2] & 0x7F : 0;
        switch (st & 0xF0)
        {
        case 0x90:
            if (b > 0)
            {
                if (fNoteOn[a])
                    releaseNote(a);
                if (fNumHeld == sizeof(fHeld))
                    releaseNote(fHeld[0]);
                fNoteOn[a] = true;
                fHeld[fNumHeld++] = a;
                fLastNote = a;
                fVelocity = double(b) / 127.0;
                fNoteSeen += 1.0;
                break;
            }
            releaseNote(a); // a note-on at velocity 0 is a note-off
            break;
        case 0x80:
            releaseNote(a);
            break;
        case 0xA0: // polyphonic pressure: the last value of any key
            fMidiTarget[1] = double(b) / 127.0;
            break;
        case 0xB0:
            if (a == 120 || a == 123)
                allNotesOff();
            if (a == 1)
                fMidiTarget[0] = double(b) / 127.0;
            if (int(a) == int(std::lround(param(kMidiCC))))
                fMidiTarget[3] = double(b) / 127.0;
            break;
        case 0xD0:
            fMidiTarget[1] = double(a) / 127.0;
            break;
        case 0xE0:
            fMidiTarget[2] = std::max(-1.0, (double((b << 7) | a) - 8192.0) / 8191.0);
            break;
        default:
            break;
        }
    }

    void updateNewSources(const float* l, const float* r, uint32_t n)
    {
        const double dt = double(n) / fSampleRate;

        // Smooth Random: a new random target every 1 / Rate s; Smooth glides to it (an S-curve over
        // that share of the cycle; 0 = steps)
        {
            fRandPhase += double(modParam(kRandRate)) * dt;
            if (fRandPhase >= 1.0)
            {
                fRandPhase -= std::floor(fRandPhase);
                fRandFrom = fRandTo;
                fRandTo = parkMiller(fRandSeed);
            }
            const double sm = std::min(1.0, std::max(0.0, double(modParam(kRandSmooth)) / 100.0));
            double u = sm > 0.0 ? std::min(1.0, fRandPhase / sm) : 1.0;
            u = u * u * (3.0 - 2.0 * u);
            fSrc[kSrcRand] = float(fRandFrom + (fRandTo - fRandFrom) * u);
        }

        // Follower: the level after the slot Follower Slot, measured in the chunk before
        {
            const double att = std::exp(-1.0 / (std::max(0.1f, param(kFollowAttack)) * 0.001 * fSampleRate));
            const double rel = std::exp(-1.0 / (std::max(1.0f, param(kFollowRelease)) * 0.001 * fSampleRate));
            double e = fFollowEnv;
            for (uint32_t i = 0; i < fFollowN; ++i)
            {
                const double x = fFollowBuf[i];
                e = x > e ? att * e + (1.0 - att) * x : rel * e + (1.0 - rel) * x;
            }
            fFollowEnv = e < 1e-30 ? 0.0 : e;
            fSrc[kSrcFollow] = float(std::min(1.0, fFollowEnv * std::pow(10.0, double(param(kFollowGain)) / 20.0)));
        }

        // ADSR: gated by the rack input (after the input gain) above Threshold, 3 dB of hysteresis
        {
            double pk = fAdsrLevel;
            const double fall = std::exp(-1.0 / (0.05 * fSampleRate));
            for (uint32_t i = 0; i < n; ++i)
            {
                const double x = std::max(std::fabs(double(l[i])), std::fabs(double(r[i])));
                pk = x > pk ? x : pk * fall;
            }
            fAdsrLevel = pk < 1e-30 ? 0.0 : pk;
            const double on = std::pow(10.0, double(param(kAdsrThreshold)) / 20.0), off = on * 0.7079457843841379;
            if (!fAdsrAudioGate && fAdsrLevel > on)
                fAdsrAudioGate = true;
            else if (fAdsrAudioGate && fAdsrLevel < off)
                fAdsrAudioGate = false;
            // Trigger (4.0): Audio (the input's level, as before), MIDI (a held note; every new
            // note starts the attack again from where the ADSR is) or Both
            const int trig = int(std::lround(param(kAdsrTrigger)));
            const bool midi = trig >= 1 && fNumHeld > 0;
            const bool gate = trig == 1 ? midi : (trig == 2 ? (midi || fAdsrAudioGate) : fAdsrAudioGate);
            const bool retrig = trig >= 1 && fNoteSeen != fNoteUsed && midi;
            fNoteUsed = fNoteSeen;
            if ((!fAdsrGate && gate) || (gate && retrig))
            {
                fAdsrGate = true;
                fAdsrStage = 1;
            }
            else if (fAdsrGate && !gate)
            {
                fAdsrGate = false;
                fAdsrStage = 4;
                fAdsrRelFrom = fAdsrValue;
            }
            const double sus = std::min(1.0, std::max(0.0, double(modParam(kAdsrSustain)) / 100.0));
            double v = fAdsrValue;
            switch (fAdsrStage)
            {
            case 1: // attack: up to 1
                v += dt / (std::max(0.1f, modParam(kAdsrAttack)) * 0.001);
                if (v >= 1.0)
                {
                    v = 1.0;
                    fAdsrStage = 2;
                }
                break;
            case 2: // decay: down to Sustain
                v -= (1.0 - sus) * dt / (std::max(1.0f, modParam(kAdsrDecay)) * 0.001);
                if (v <= sus)
                {
                    v = sus;
                    fAdsrStage = 3;
                }
                break;
            case 3: // sustain (follows Sustain)
                v = sus;
                break;
            case 4: // release: down to 0 from where it was
                v -= fAdsrRelFrom * dt / (std::max(1.0f, modParam(kAdsrRelease)) * 0.001);
                if (v <= 0.0)
                {
                    v = 0.0;
                    fAdsrStage = 0;
                }
                break;
            default:
                v = 0.0;
                break;
            }
            fAdsrValue = v;
            fSrc[kSrcAdsr] = float(v);
        }

        // Pitch: only while a route listens (the analysis costs)
        bool pitchUsed = false;
        for (uint32_t i = 0; i < fNumRoutes; ++i)
            pitchUsed = pitchUsed || fRoutes[i].source == kSrcPitch;
        if (pitchUsed)
            updatePitch(l, r, n);

        // MIDI: the last held note and its velocity are held after the release; the gate is 1
        // while a note is held; mod wheel, pressure, bend and CC glide over 10 ms
        fSrc[kSrcNote] = fLastNote < 0 ? 0.0f : float(double(fLastNote) / 127.0);
        fSrc[kSrcVelocity] = float(fVelocity);
        fSrc[kSrcGate] = fNumHeld ? 1.0f : 0.0f;
        {
            const double a = 1.0 - std::exp(-dt / 0.01);
            for (int k = 0; k < 4; ++k)
            {
                fMidiValue[k] += (fMidiTarget[k] - fMidiValue[k]) * a;
                if (std::fabs(fMidiValue[k] - fMidiTarget[k]) < 1e-9)
                    fMidiValue[k] = fMidiTarget[k];
            }
            fSrc[kSrcModWheel] = float(fMidiValue[0]);
            fSrc[kSrcPressure] = float(fMidiValue[1]);
            fSrc[kSrcBend] = float(fMidiValue[2]);
            fSrc[kSrcCC] = float(fMidiValue[3]);
        }
        fSrc[kSrcPitch] = float(fPitchOut);
    }

    // pitch follower: the mono input averaged down to about 12 kHz, every 256 of those samples YIN
    // (difference function, cumulative mean normalized, threshold 0.15, parabolic peak) over 512 of
    // them; the found pitch on a log scale from Pitch Low (0) to Pitch High (1), held while
    // unvoiced or quieter than -50 dB, smoothed over 20 ms
    void updatePitch(const float* l, const float* r, uint32_t n)
    {
        for (uint32_t i = 0; i < n; ++i)
        {
            fPitchAcc += 0.5 * (double(l[i]) + double(r[i]));
            if (++fPitchAccN < fPitchDec)
                continue;
            fPitchBuf[fPitchPos] = fPitchAcc / double(fPitchDec);
            fPitchPos = (fPitchPos + 1) % kPitchLen;
            fPitchAcc = 0.0;
            fPitchAccN = 0;
            if (++fPitchHop < kPitchHop)
                continue;
            fPitchHop = 0;
            analysePitch();
        }
        const double a = 1.0 - std::exp(-double(n) / (0.02 * fSampleRate));
        fPitchOut += (fPitchTarget - fPitchOut) * a;
    }

    void analysePitch()
    {
        const double fs = fSampleRate / double(fPitchDec);
        const double lo = std::max(20.0, double(param(kPitchLow)));
        const double hi = std::max(lo * 1.01, double(param(kPitchHigh)));
        const uint32_t tmin = std::max<uint32_t>(2, uint32_t(fs / std::min(hi * 1.5, fs / 4.0)));
        const uint32_t tmax = std::min<uint32_t>(kPitchWin - 1, uint32_t(fs / (lo / 1.5)) + 1);
        // the last kPitchLen samples, oldest first
        double* x = fPitchWork;
        double energy = 0.0;
        for (uint32_t i = 0; i < kPitchLen; ++i)
        {
            x[i] = fPitchBuf[(fPitchPos + i) % kPitchLen];
            energy += x[i] * x[i];
        }
        if (energy / double(kPitchLen) < 1e-10) // -100 dB power, -50 dB rms
            return;
        double run = 0.0;
        int best = -1;
        double* d = fPitchDiff;
        d[0] = 1.0;
        for (uint32_t tau = 1; tau <= tmax; ++tau)
        {
            double s = 0.0;
            for (uint32_t i = 0; i < kPitchWin; ++i)
            {
                const double q = x[i] - x[i + tau];
                s += q * q;
            }
            run += s;
            d[tau] = run > 0.0 ? s * double(tau) / run : 1.0;
        }
        for (uint32_t tau = tmin; tau + 1 <= tmax; ++tau)
            if (d[tau] < 0.15)
            {
                while (tau + 1 <= tmax && d[tau + 1] < d[tau])
                    ++tau;
                best = int(tau);
                break;
            }
        if (best < 0)
            return;
        double tf = double(best);
        if (best > 1 && uint32_t(best) < tmax)
        {
            const double a = d[best - 1], b = d[best], c = d[best + 1], den = a - 2.0 * b + c;
            if (den > 0.0)
                tf += 0.5 * (a - c) / den;
        }
        const double f = fs / tf;
        fPitchTarget = std::min(1.0, std::max(0.0, std::log(f / lo) / std::log(hi / lo)));
    }

    // the level after slot s (in its lane), for the Follower
    void follow(uint32_t s, const float* xl, const float* xr, uint32_t n)
    {
        if (int(s) != int(std::lround(param(kFollowSlot))) - 1)
            return;
        for (uint32_t i = 0; i < n; ++i)
            fFollowBuf[i] = std::max(std::fabs(xl[i]), std::fabs(xr[i]));
        fFollowN = n;
    }

    // effective values -> Module::setValue where they changed
    void applyValues()
    {
        float mod[kSlots][kValues];
        bool any[kSlots] = {};
        std::memset(mod, 0, sizeof(mod));
        for (uint32_t i = 0; i < fNumRoutes; ++i)
        {
            const Route& r = fRoutes[i];
            if (r.slot == kModSlot)
                continue; // a modulator setting: updateSources
            mod[r.slot][r.value] += r.depth * remap(fSrc[r.source], r.curve);
            any[r.slot] = true;
        }
        for (uint32_t s = 0; s < kSlots; ++s)
        {
            Slot& sl = fSlot[s];
            if (!sl.desc)
                continue;
            const uint32_t nv = std::min<uint32_t>(sl.desc->numSliders, kValues);
            for (uint32_t v = 0; v < nv; ++v)
            {
                const float norm = clamp01(baseValue(s, v) + (any[s] ? mod[s][v] : 0.0f));
                sl.eff[v].store(norm, std::memory_order_relaxed);
                const float plain = valueToPlain(sl.desc->sliders[v], sl.log[v], norm);
                if (plain != sl.applied[v])
                {
                    sl.applied[v] = plain;
                    sl.mod->setValue(v, plain);
                }
            }
        }
    }

    // ---- one chunk ---------------------------------------------------------------------------

    void processChunk(const float* inL, const float* inR, float* outL, float* outR, uint32_t n, const Time& t)
    {
        float* xl = fBufL;
        float* xr = fBufR;
        const float inGain = param(kInput) == 0.0f ? 1.0f : float(std::pow(10.0, double(param(kInput)) / 20.0));
        float pin = 0.0f;
        for (uint32_t i = 0; i < n; ++i)
        {
            xl[i] = inL[i] * inGain;
            xr[i] = inR[i] * inGain;
            pin = std::max(pin, std::max(std::fabs(xl[i]), std::fabs(xr[i])));
        }

        updateScenes();
        updateSources(xl, xr, n, t);
        applyValues();
        updateCrossovers();

        nulljsfx::ModuleTime mt;
        mt.tempo = t.tempo;
        mt.beat = t.beat;
        mt.playing = t.playing;
        mt.valid = t.valid;

        // the key of keyed modules: the rack input after the input gain
        fKey.write(xl, xr, n);

        // the lane of each slot, and which lanes have a slot
        bool used[kLanes] = { true, false, false, false };
        bool lanes = false;
        for (uint32_t s = 0; s < kSlots; ++s)
        {
            fLaneOf[s] = slotLane(param(laneParam(s)), param(laneXParam(s)));
            if (fSlot[s].desc && fLaneOf[s] != kLaneA)
            {
                used[fLaneOf[s]] = true;
                lanes = true;
            }
        }
        const float fb = std::min(std::max(param(kFeedback), 0.0f), kMaxFeedback) / 100.0f;

        uint32_t total = 0;
        if (!lanes && !(fb > 0.0f))
        {
            // one serial chain, exactly as in 2.1
            fLanesActive = fFbActive = false;
            for (uint32_t s = 0; s < kSlots; ++s)
            {
                if (fSlot[s].desc)
                {
                    const uint32_t lat = processSlot(s, xl, xr, n, mt, total);
                    total += lat;
                }
                follow(s, xl, xr, n);
            }
        }
        else
            total = processLanes(xl, xr, n, mt, lanes, used, fb);
        fKey.advance(n);

        // 4.0: Band Solo, while a slot runs on a split band, keeps only the soloed bands
        bool splitUsed = false, bandSolo = false;
        for (uint32_t s = 0; s < kSlots; ++s)
            splitUsed = splitUsed || (fSlot[s].desc && std::lround(param(splitParam(s))) > 0);
        for (uint32_t k = 0; k < fSplitN; ++k)
            bandSolo = bandSolo || param(kBandSolo1 + k) >= 0.5f;
        if (splitUsed && bandSolo)
        {
            if (!fSplitUsed)
            {
                fOutSplit[0].reset();
                fOutSplit[1].reset();
                fSplitUsed = true;
            }
            bool keep[kMaxBands];
            for (uint32_t k = 0; k < fSplitN; ++k)
                keep[k] = param(kBandSolo1 + k) >= 0.5f;
            for (uint32_t i = 0; i < n; ++i)
            {
                double b0[kMaxBands], b1[kMaxBands], s0 = 0.0, s1 = 0.0;
                fOutSplit[0].process(xl[i], b0);
                fOutSplit[1].process(xr[i], b1);
                for (uint32_t k = 0; k < fSplitN; ++k)
                    if (keep[k])
                    {
                        s0 += b0[k];
                        s1 += b1[k];
                    }
                xl[i] = float(s0);
                xr[i] = float(s1);
            }
        }
        else
            fSplitUsed = false;

        // the rack's mix against its input delayed by the whole chain's latency, then the output gain
        const uint32_t d = std::min(total, fRackDry.maxDelay());
        const float mix = clamp01(param(kMix) / 100.0f);
        const float outGain = param(kOutput) == 0.0f ? 1.0f : float(std::pow(10.0, double(param(kOutput)) / 20.0));
        // Compare (2026-12-08): the input, delayed like the chain (Input), or the reference song on
        // the sidechain (Reference), at the chain's loudness. Both are K-weighted (BS.1770) and
        // averaged over about 3 s; the compared signal's gain follows their ratio (at most 24 dB
        // either way, held while it is silent). Off, nothing here runs and the output is the
        // chain's, bit for bit.
        const int cmpMode = int(std::lround(param(kCompare)));
        const bool cmpOn = cmpMode >= 1;
        const bool useRef = cmpMode == 2 || (!cmpOn && fCmpRef);
        if (cmpOn && fCmpWas && useRef != fCmpRef)
        {
            fCmpDry.reset(); // another source: measure it afresh
            fCmpGain = 1.0;
        }
        fCmpRef = useRef;
        const bool cmpRun = cmpOn || fCmpMix > 0.0;
        if (cmpOn && !fCmpWas)
        {
            fCmpWet.reset();
            fCmpDry.reset();
            fCmpGain = 1.0;
        }
        fCmpWas = cmpOn;
        float pout = 0.0f;
        for (uint32_t i = 0; i < n; ++i)
        {
            float dl, dr;
            fRackDry.process(inL[i], inR[i], d, dl, dr);
            float l = xl[i], r = xr[i];
            if (mix < 1.0f)
            {
                l = l * mix + dl * inGain * (1.0f - mix);
                r = r * mix + dr * inGain * (1.0f - mix);
            }
            outL[i] = l * outGain;
            outR[i] = r * outGain;
            if (cmpRun)
            {
                if (useRef)
                {
                    dl = fRefL ? fRefL[fRefOff + i] : 0.0f;
                    dr = fRefR ? fRefR[fRefOff + i] : 0.0f;
                }
                const double w = fCmpWet.step(outL[i], outR[i], fCmpCoef);
                const double y = fCmpDry.step(dl, dr, fCmpCoef);
                if (y > 1e-10 && w > 1e-10)
                    fCmpGain = std::min(15.85, std::max(0.0631, std::sqrt(w / y)));
                fCmpMix += ((cmpOn ? 1.0 : 0.0) - fCmpMix) * fCmpFade;
                if (!cmpOn && fCmpMix < 1e-4)
                    fCmpMix = 0.0;
                const double g = fCmpGain * fCmpMix;
                outL[i] = float(double(outL[i]) * (1.0 - fCmpMix) + double(dl) * g);
                outR[i] = float(double(outR[i]) * (1.0 - fCmpMix) + double(dr) * g);
            }
            pout = std::max(pout, std::max(std::fabs(outL[i]), std::fabs(outR[i])));
        }
        fLatency.store(total, std::memory_order_relaxed);
        fInPeak.store(std::max(pin, fInPeak.load(std::memory_order_relaxed) * fPeakFall), std::memory_order_relaxed);
        fOutPeak.store(std::max(pout, fOutPeak.load(std::memory_order_relaxed) * fPeakFall), std::memory_order_relaxed);
    }

    void updateCrossovers()
    {
        float f1 = param(kXoverLow), f2 = param(kXoverHigh);
        const float ny = float(fSampleRate) * 0.45f;
        f1 = std::min(std::max(f1, 20.0f), ny * 0.5f);
        f2 = std::min(std::max(f2, f1 * 1.25f), ny);
        if (f1 != fXLow || f2 != fXHigh)
        {
            fXLow = f1;
            fXHigh = f2;
            for (Slot& s : fSlot)
                for (Split3& sp : s.split)
                    sp.set(f1, f2, fSampleRate);
        }
        updateSplit();
    }

    // the split into up to 5 bands (4.0): Split Bands and Split 1..4, each crossover at least a
    // third of an octave (x 1.25) above the one below and under 0.45 x the sample rate
    void updateSplit()
    {
        const uint32_t nb = uint32_t(std::max(2L, std::min(long(kMaxBands), std::lround(param(kSplitBands)))));
        const double ny = fSampleRate * 0.45;
        double f[kMaxBands - 1], key = double(nb);
        for (uint32_t k = 0; k + 1 < nb; ++k)
        {
            double v = std::max(20.0, double(param(kSplitFreq1 + k)));
            if (k > 0)
                v = std::max(v, f[k - 1] * 1.25);
            f[k] = std::min(v, ny / std::pow(1.25, double(nb - 2 - k)));
            key = key * 1e6 + f[k];
        }
        if (key == fSplitKey)
            return;
        fSplitKey = key;
        fSplitN = nb;
        for (uint32_t k = 0; k + 1 < nb; ++k)
            fSplitF[k] = f[k];
        for (Slot& s : fSlot)
            for (Split5& sp : s.split5)
                sp.set(f, nb, fSampleRate);
        for (Split5& sp : fOutSplit)
            sp.set(f, nb, fSampleRate);
    }

    // two lanes and/or the feedback loop (added after 2.1); x holds the input and gets the output. Returns
    // the latency (the longer lane's).
    uint32_t processLanes(float* xl, float* xr, uint32_t n, const nulljsfx::ModuleTime& mt, bool lanes,
                          const bool used[kLanes], float fb)
    {
        // the buffers of lanes A (x itself), B, C and D
        float* bufL[kLanes] = { xl, fLaneL, fLaneCL, fLaneDL };
        float* bufR[kLanes] = { xr, fLaneR, fLaneCR, fLaneDR };
        // every lane buffer gets the input, used or not: the feedback loop and the envelope
        // follower may read an empty slot on a lane with no module, whose output is its input
        // (an unused lane is not summed, so the output does not change where a lane is used)
        for (uint32_t k = 1; k < kLanes; ++k)
            if (lanes)
            {
                std::memcpy(bufL[k], xl, n * sizeof(float));
                std::memcpy(bufR[k], xr, n * sizeof(float));
            }

        // feedback: what left slot `to` kChunk samples ago, through the loop's filters and soft clip
        const bool fbOn = fb > 0.0f;
        int from = int(std::lround(param(kFbFrom))) - 1, to = int(std::lround(param(kFbTo))) - 1;
        from = std::max(0, std::min(int(kSlots) - 1, from));
        to = std::max(0, std::min(int(kSlots) - 1, to));
        if (from > to)
            std::swap(from, to);
        if (fbOn)
        {
            if (!fFbActive)
            {
                fFbRing.clear();
                std::memset(fFbState, 0, sizeof(fFbState));
                fFbActive = true;
            }
            fFbRing.read(kChunk, n, fFbL, fFbR);
            float* ch[2] = { fFbL, fFbR };
            for (int c = 0; c < 2; ++c)
            {
                double* st = fFbState[c]; // dc x1, dc y1, low cut x1, low cut y1, high cut y1
                for (uint32_t i = 0; i < n; ++i)
                {
                    const double x = ch[c][i];
                    const double dc = x - st[0] + fFbDc * st[1];
                    st[0] = x;
                    st[1] = dc;
                    const double lc = fFbLc * (st[3] + dc - st[2]);
                    st[2] = dc;
                    st[3] = lc;
                    st[4] = (1.0 - fFbHc) * lc + fFbHc * st[4];
                    ch[c][i] = float(std::tanh(double(fb) * st[4]));
                }
                for (int k = 0; k < 5; ++k)
                    if (std::fabs(st[k]) < 1e-30)
                        st[k] = 0.0;
            }
        }
        else
            fFbActive = false;

        uint32_t lat4[kLanes] = { 0, 0, 0, 0 };
        for (uint32_t s = 0; s < kSlots; ++s)
        {
            const int k = lanes ? fLaneOf[s] : kLaneA;
            float* bl = bufL[k];
            float* br = bufR[k];
            uint32_t& lat = lat4[k];
            if (fbOn && int(s) == from)
                for (uint32_t i = 0; i < n; ++i)
                {
                    bl[i] += fFbL[i];
                    br[i] += fFbR[i];
                }
            if (fSlot[s].desc)
            {
                const uint32_t l = processSlot(s, bl, br, n, mt, lat);
                lat += l;
            }
            follow(s, bl, br, n);
            if (fbOn && int(s) == to)
                fFbRing.write(bl, br, n);
        }
        if (fbOn)
            fFbRing.advance(n);
        if (!lanes)
        {
            fLanesActive = false;
            return lat4[kLaneA];
        }

        // line the lanes up (delay the shorter ones) and sum them with their weights
        uint32_t total = 0, nUsed = 0;
        for (uint32_t k = 0; k < kLanes; ++k)
            if (used[k])
            {
                total = std::max(total, lat4[k]);
                ++nUsed;
            }
        DelayLine* align[kLanes] = { &fAlignA, &fAlignB, &fAlignC, &fAlignD };
        uint32_t dl[kLanes];
        for (uint32_t k = 0; k < kLanes; ++k)
            dl[k] = std::min(total - lat4[k], align[k]->maxDelay());
        if (!fLanesActive)
        {
            for (uint32_t k = 0; k < kLanes; ++k)
                align[k]->clearRecent(dl[k] + 1);
            fLanesActive = true;
        }
        for (uint32_t k = 1; k < kLanes; ++k)
            if (!used[k] && fLaneWasUsed[k])
                align[k]->clearRecent(dl[k] + 1); // a lane that comes back starts from silence
        const float m = clamp01(param(kLaneMix) / 100.0f);
        bool solo = false;
        for (uint32_t k = 0; k < kLanes; ++k)
            solo = solo || (used[k] && param(kLaneSolo1 + k) >= 0.5f);
        float wl[kLanes], wr[kLanes];
        for (uint32_t k = 0; k < kLanes; ++k)
        {
            fLaneWasUsed[k] = used[k];
            float w;
            if (k == kLaneA)
                w = used[kLaneB] ? (1.0f - m) * 2.0f / float(nUsed) : 1.0f / float(nUsed);
            else if (k == kLaneB)
                w = m * 2.0f / float(nUsed);
            else
                w = 1.0f / float(nUsed);
            if (!used[k] || param(kLaneMute1 + k) >= 0.5f || (solo && param(kLaneSolo1 + k) < 0.5f))
                w = 0.0f;
            const float gdb = param(kLaneGain1 + k);
            if (gdb != 0.0f)
                w *= float(std::pow(10.0, double(gdb) / 20.0));
            const float pan = clamp(param(kLanePan1 + k) / 100.0f, -1.0f, 1.0f);
            wl[k] = pan > 0.0f ? w * (1.0f - pan) : w;
            wr[k] = pan < 0.0f ? w * (1.0f + pan) : w;
        }
        for (uint32_t i = 0; i < n; ++i)
        {
            float ol = 0.0f, orr = 0.0f;
            for (uint32_t k = 0; k < kLanes; ++k)
            {
                if (!used[k])
                    continue;
                float al, ar;
                align[k]->process(bufL[k][i], bufR[k][i], dl[k], al, ar);
                ol += al * wl[k];
                orr += ar * wr[k];
            }
            xl[i] = ol;
            xr[i] = orr;
        }
        return total;
    }

    // runs slot s on x in place; returns its latency. keyDelay: the latency of the slots before
    // it in its lane (what a keyed module's key is delayed by)
    uint32_t processSlot(uint32_t s, float* xl, float* xr, uint32_t n, const nulljsfx::ModuleTime& mt, uint32_t keyDelay)
    {
        Slot& sl = fSlot[s];
        const float mix = clamp01((fSceneOn && fSceneSlot[s] ? fSceneVal[s][0] : param(slotParam(s, kSlotMix))) / 100.0f);
        const int band = int(std::lround(param(slotParam(s, kSlotBand))));
        const int chan = int(std::lround(param(slotParam(s, kSlotChannel))));
        // 4.0: a split band (1..Split Bands; above it, the top band) takes the place of Band
        const int sb = int(std::min<long>(std::lround(param(splitParam(s))), long(fSplitN)));
        const bool on = param(slotParam(s, kSlotOn)) >= 0.5f && !(sb > 0 && param(kBandBypass1 + uint32_t(sb - 1)) >= 0.5f);
        const uint32_t lat = std::min(sl.mod->latency(), sl.dry.maxDelay());
        sl.latency.store(lat, std::memory_order_relaxed);

        // the module's input c (stereo, or one component on both sides) and what passes (p)
        float* cl = fCL;
        float* cr = fCR;
        float* pl = fPL;
        float* pr = fPR;
        const bool split = sb <= 0 && band >= kBandLow && band <= kBandHigh;
        const bool hasPass = split || sb > 0 || chan != kChanStereo;
        for (uint32_t i = 0; i < n; ++i)
        {
            float bl = xl[i], br = xr[i], rl = 0.0f, rr = 0.0f;
            if (sb > 0)
            {
                double b0[kMaxBands], b1[kMaxBands];
                sl.split5[0].process(xl[i], b0);
                sl.split5[1].process(xr[i], b1);
                double s0 = 0.0, s1 = 0.0;
                for (uint32_t k = 0; k < fSplitN; ++k)
                    if (int(k) != sb - 1)
                    {
                        s0 += b0[k];
                        s1 += b1[k];
                    }
                bl = float(b0[sb - 1]);
                br = float(b1[sb - 1]);
                rl = float(s0);
                rr = float(s1);
            }
            else if (split)
            {
                double lo, mi, hi, lo2, mi2, hi2;
                sl.split[0].process(xl[i], lo, mi, hi);
                sl.split[1].process(xr[i], lo2, mi2, hi2);
                const double b0 = band == kBandLow ? lo : band == kBandMid ? mi : hi;
                const double b1 = band == kBandLow ? lo2 : band == kBandMid ? mi2 : hi2;
                bl = float(b0);
                br = float(b1);
                rl = float(lo + mi + hi - b0);
                rr = float(lo2 + mi2 + hi2 - b1);
            }
            switch (chan)
            {
            case kChanMid:
            {
                const float m = (bl + br) * 0.5f, sd = (bl - br) * 0.5f;
                cl[i] = cr[i] = m;
                pl[i] = sd + rl;
                pr[i] = rr - sd;
                break;
            }
            case kChanSide:
            {
                const float m = (bl + br) * 0.5f, sd = (bl - br) * 0.5f;
                cl[i] = cr[i] = sd;
                pl[i] = m + rl;
                pr[i] = m + rr;
                break;
            }
            case kChanLeft:
                cl[i] = cr[i] = bl;
                pl[i] = rl;
                pr[i] = br + rr;
                break;
            case kChanRight:
                cl[i] = cr[i] = br;
                pl[i] = bl + rl;
                pr[i] = rr;
                break;
            default:
                cl[i] = bl;
                cr[i] = br;
                pl[i] = rl;
                pr[i] = rr;
                break;
            }
        }

        float* ol = fOL;
        float* orr = fOR;
        if (on)
        {
            if (sl.keyed)
            {
                fKey.read(std::min(keyDelay, fKey.maxDelay(kChunk)), n, fKL, fKR);
                sl.keyed->setKey(fKL, fKR);
            }
            sl.mod->process(cl, cr, ol, orr, n, mt);
        }

        for (uint32_t i = 0; i < n; ++i)
        {
            float dl, dr, wl, wr;
            sl.dry.process(cl[i], cr[i], lat, dl, dr);
            if (!on)
            {
                wl = dl;
                wr = dr;
            }
            else if (mix >= 1.0f)
            {
                wl = ol[i];
                wr = orr[i];
            }
            else
            {
                wl = ol[i] * mix + dl * (1.0f - mix);
                wr = orr[i] * mix + dr * (1.0f - mix);
            }
            if (!hasPass)
            {
                xl[i] = wl;
                xr[i] = wr;
                continue;
            }
            float ql, qr;
            sl.pass.process(pl[i], pr[i], lat, ql, qr);
            const float w = chan == kChanStereo ? 0.0f : (wl + wr) * 0.5f;
            switch (chan)
            {
            case kChanMid:   xl[i] = w + ql; xr[i] = w + qr; break;
            case kChanSide:  xl[i] = ql + w; xr[i] = qr - w; break;
            case kChanLeft:  xl[i] = w + ql; xr[i] = qr; break;
            case kChanRight: xl[i] = ql; xr[i] = w + qr; break;
            default:         xl[i] = wl + ql; xr[i] = wr + qr; break;
            }
        }
        return lat;
    }

    const nulljsfx::ModuleDesc* const* fModules;
    const uint32_t fNumModules;

    SpinLock fLock;
    double fSampleRate = 44100.0;
    std::atomic<float> fParams[kNumParams];
    float fMin[kNumParams], fMax[kNumParams], fDef[kNumParams]; // the ranges, for setParam
    bool fLog[kNumParams] = {};
    Slot fSlot[kSlots];
    std::string fPendingData[kSlots]; // 4.2: setModuleData for the next setSlots (main thread)
    Route fRoutes[kMaxRoutes];
    uint32_t fNumRoutes = 0;
    std::string fPresetName = "Init";

    DelayLine fRackDry;

    // Compare's loudness of the chain and of the input: K-weighting (BS.1770, the Loudness
    // Meter's filters) and a running mean square of both channels
    struct KFollow {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, c1 = 0, c2 = 0;
        double z[2][4] = {}, ms = 0.0;
        void set(double sr)
        {
            const double pi = 3.141592653589793;
            double k = std::tan(pi * 1681.974450955533 / sr);
            const double vh = std::pow(10.0, 3.999843853973347 / 20.0);
            const double vb = std::pow(vh, 0.4996667741545416);
            double q = 0.7071752369554196;
            const double a0 = 1.0 + k / q + k * k;
            b0 = (vh + vb * k / q + k * k) / a0;
            b1 = 2.0 * (k * k - vh) / a0;
            b2 = (vh - vb * k / q + k * k) / a0;
            a1 = 2.0 * (k * k - 1.0) / a0;
            a2 = (1.0 - k / q + k * k) / a0;
            k = std::tan(pi * 38.13547087602444 / sr);
            q = 0.5003270373238773;
            const double c0 = 1.0 + k / q + k * k;
            c1 = 2.0 * (k * k - 1.0) / c0;
            c2 = (1.0 - k / q + k * k) / c0;
            reset();
        }
        void reset()
        {
            std::memset(z, 0, sizeof(z));
            ms = 0.0;
        }
        double kw(double x, double* s) const
        {
            const double y = b0 * x + s[0];
            s[0] = b1 * x - a1 * y + s[1];
            s[1] = b2 * x - a2 * y;
            const double o = y + s[2];
            s[2] = -2.0 * y - c1 * o + s[3];
            s[3] = y - c2 * o;
            return o;
        }
        double step(float l, float r, double coef)
        {
            const double kl = kw(double(l), z[0]), kr = kw(double(r), z[1]);
            ms += (kl * kl + kr * kr - ms) * coef;
            if (std::fabs(ms) < 1e-30)
                ms = 0.0;
            return ms;
        }
    };
    KFollow fCmpWet, fCmpDry;
    double fCmpGain = 1.0, fCmpMix = 0.0, fCmpCoef = 0.0, fCmpFade = 0.0;
    bool fCmpWas = false, fCmpRef = false;
    const float* fRefL = nullptr; // the sidechain of this process() call (setReference)
    const float* fRefR = nullptr;
    uint32_t fRefOff = 0;         // the chunk's first frame in this process() call
    float fXLow = -1.0f, fXHigh = -1.0f;
    // added in 4.0: the split into up to 5 bands (its crossovers, and the output's split for Solo)
    double fSplitKey = -1.0;
    double fSplitF[kMaxBands - 1] = {};
    uint32_t fSplitN = kMaxBands;
    Split5 fOutSplit[2];
    bool fSplitUsed = false; // the output's split ran in the last chunk
    // added in 4.0: the scenes
    Scene fScenes[kScenes];
    bool fSceneOn = false;
    bool fSceneSlot[kSlots] = {};
    float fSceneVal[kSlots][kSceneSlotVals] = {};
    float fSceneMacro[8] = {};
    // added in 4.0: the new modulators and the moved modulator settings
    float fModOff[kNumModTargets] = {};
    double fRandPhase = 0.0, fRandFrom = 0.0, fRandTo = 0.0, fRandSeed = 4242.0;
    float fFollowBuf[kChunk] = {};
    uint32_t fFollowN = 0;
    double fFollowEnv = 0.0;
    double fAdsrLevel = 0.0, fAdsrValue = 0.0, fAdsrRelFrom = 0.0;
    int fAdsrStage = 0;
    bool fAdsrGate = false, fAdsrAudioGate = false;
    static constexpr uint32_t kPitchWin = 512, kPitchLen = 1024, kPitchHop = 256;
    double fPitchBuf[kPitchLen] = {}, fPitchWork[kPitchLen] = {}, fPitchDiff[kPitchWin] = {};
    uint32_t fPitchPos = 0, fPitchHop = 0, fPitchAccN = 0, fPitchDec = 4;
    double fPitchAcc = 0.0, fPitchTarget = 0.0, fPitchOut = 0.0;
    // added in 4.0: the MIDI input (written and read on the audio thread only)
    const MidiEvent* fMidiEvents = nullptr;
    uint32_t fMidiCount = 0;
    uint8_t fHeld[16] = {};      // the held notes, oldest first (last note priority)
    uint32_t fNumHeld = 0;
    bool fNoteOn[128] = {};
    int fLastNote = -1;
    double fVelocity = 0.0;
    double fMidiTarget[4] = {};  // mod wheel, pressure, bend, CC (raw)
    double fMidiValue[4] = {};   // the same, smoothed (10 ms)
    double fNoteSeen = 0.0;      // note-ons counted, for the ADSR's retrigger
    double fNoteUsed = 0.0;

    float fSrc[kNumSources] = {};
    double fEnv = 0.0;
    double fLfoPhase[2] = { 0.0, 0.0 };
    long long fLfoCycle[2] = { -1, -1 };
    double fLfoHeld[2] = { 0.0, 0.0 };
    double fSeed[2] = { 1.0, 7.0 };
    const float fPeakFall = 0.93f;

    std::atomic<float> fSourceValue[kNumSources];
    std::atomic<float> fLfoPhaseOut[2] { { 0.0f }, { 0.0f } };
    std::atomic<int> fSeqStepOut { 0 };
    double fSeqPos = 0.0;

    // added after 2.1: lanes, feedback, keys
    DelayLine fAlignA, fAlignB, fAlignC, fAlignD;
    int fLaneOf[kSlots] = {};
    bool fLaneWasUsed[kLanes] = { true, false, false, false };
    float fLaneCL[kChunk], fLaneCR[kChunk], fLaneDL[kChunk], fLaneDR[kChunk];
    ChunkRing fKey, fFbRing;
    bool fLanesActive = false, fFbActive = false;
    double fFbDc = 0.0, fFbLc = 0.0, fFbHc = 0.0;
    double fFbState[2][5] = {};
    float fLaneL[kChunk], fLaneR[kChunk], fFbL[kChunk], fFbR[kChunk], fKL[kChunk], fKR[kChunk];
    std::atomic<float> fInPeak { 0.0f }, fOutPeak { 0.0f };
    std::atomic<uint32_t> fLatency { 0 };
    std::atomic<uint32_t> fVersion { 0 };

    float fBufL[kChunk], fBufR[kChunk];
    float fCL[kChunk], fCR[kChunk], fPL[kChunk], fPR[kChunk], fOL[kChunk], fOR[kChunk];
};

} // namespace rack
