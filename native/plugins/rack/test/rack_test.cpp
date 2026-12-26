/*
 * NULL JSFX - Rack engine tests (RackEngine directly, no plugin framework)
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 *   presets     every factory preset loads (modules, slider names, ranges, sources, globals) and
 *               renders 4 s at 44.1 and 96 kHz: finite, peak < 4, not silent. Presets whose
 *               modules this build lacks are skipped (and listed), except in a full build.
 *   exact       one Full/Stereo slot at Mix 100% equals the module alone, bit for bit (tilt, delay)
 *   bands       Low/Mid/High with an identity module (with and without latency) sum flat (0.01 dB)
 *   channels    Left/Right leave the other side bit-exact; Mid/Side leave the other component
 *               (within float rounding of the M/S matrix)
 *   modulation  an LFO route moves its target; a macro at 0, or a route of depth 0, changes nothing
 *   threads     swapping modules and routes while audio runs
 *   state       routes and slots strings round-trip
 *
 * Added with the lanes, the feedback loop, the step sequencer and the keyed modules:
 *   identity    every factory preset that uses none of them renders bit for bit like the 2.1
 *               engine (test/RackEngineV1.hpp, a frozen copy), at 44.1 and 96 kHz, host blocks of
 *               512 (transport playing, Macro 1 sweeping) and 300 (stopped), and again with the new
 *               parameters moved to values that must not change anything (Lane Mix, Feedback
 *               From/To, the sequencer, lane B on empty slots)
 *   lanes       two lanes with different latencies line up (impulse), Lane Mix blends them;
 *               (4.0) lanes A, C and D share the output equally, Mute, Solo, Gain and Pan act,
 *               and lane A's levels do nothing while it runs alone
 *   split bands (4.0) 2..5 bands sum flat with a module on any band (also with latency), a muted
 *               module takes only its band, Bypass brings the band back, Solo keeps only its band
 *               and does nothing without a slot on a split band
 *   modulators  (4.0) Smooth Random's range and smoothness, the Follower after a slot, the pitch
 *               follower on sines, the ADSR's stages, a route to a modulator setting (LFO 1 Rate)
 *               and the Remap curve; the 4.0 routes strings round-trip
 *   scenes      (4.0) the scenes string round-trips, Morph moves values and macros through the
 *               stored scenes (a gap skipped), slots with another module keep their values, a
 *               preset clears the scenes
 *   feedback    the loop repeats every kChunk samples and decays; 95 % on noise stays bounded
 *   sequencer   the steps, Steps, sync to the host beat and Glide
 *   keyed       Sidechain Ducker keys on the rack input delayed by the latency before it
 *
 * Added with 4.2:
 *   module data the "noiseprofiles" state: Noise Reduction's learnt profile comes back in its slot
 *               whether the state sets it before the slots (DPF's key order) or after them, and
 *               follows a reorder; a new module and the other slots have none; the profile
 *               reduces the noise in the rack
 *
 * Added with 4.3:
 *   module data Room Tone's learnt profile goes through the same state and comes back in its slot;
 *               a damaged string loads nothing
 */

#include <functional>

#include "NullModules.hpp"
#include "RackEngine.hpp"
#include "RackEngineV1.hpp"
#include "../../loudness_meter/LoudnessMeterDSP.hpp"

#include <atomic>
#include <cmath>
#include <complex>
#include <cstdio>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using rack::RackEngine;

static int gFailures = 0;

#define CHECK(cond, ...)                                    \
    do {                                                    \
        if (!(cond)) {                                      \
            std::printf("  FAIL: " __VA_ARGS__);            \
            std::printf("\n");                              \
            ++gFailures;                                    \
        }                                                   \
    } while (0)

// ---- an identity module (optionally a pure delay that reports it as latency) -----------------

namespace identity {

static const DISTRHO::SliderInfo kSliders[] = {
    { "Latency", "latency", 0.0f, 4000.0f, 0.0f, "smp", 1.0f },
    { "Mute", "mute", 0.0f, 1.0f, 0.0f, "", 1.0f },
};

class IdentityModule final : public nulljsfx::Module {
public:
    void setSampleRate(double) override { std::fill(fL, fL + kLen, 0.0f); std::fill(fR, fR + kLen, 0.0f); }
    void setValue(uint32_t i, float v) override
    {
        if (i == 0)
            fLat = uint32_t(v);
        if (i == 1)
            fGain = v >= 0.5f ? 0.0f : 1.0f;
    }
    void process(const float* inL, const float* inR, float* outL, float* outR, uint32_t n,
                 const nulljsfx::ModuleTime&) override
    {
        for (uint32_t i = 0; i < n; ++i)
        {
            fL[fPos] = inL[i];
            fR[fPos] = inR[i];
            const uint32_t k = (fPos + kLen - fLat) % kLen;
            outL[i] = fL[k] * fGain;
            outR[i] = fR[k] * fGain;
            fPos = (fPos + 1) % kLen;
        }
    }
    uint32_t latency() const override { return fLat; }

private:
    static constexpr uint32_t kLen = 8192;
    float fL[kLen] = {}, fR[kLen] = {};
    uint32_t fPos = 0, fLat = 0;
    float fGain = 1.0f;
};

inline nulljsfx::Module* create() { return new IdentityModule(); }
static const nulljsfx::ModuleDesc kDesc = { "identity", "Identity", "Test", kSliders, 2, create };

} // namespace identity

static std::vector<const nulljsfx::ModuleDesc*> allModules(bool withIdentity)
{
    std::vector<const nulljsfx::ModuleDesc*> v(nullrack::kModules, nullrack::kModules + nullrack::kNumModules);
    if (withIdentity)
        v.push_back(&identity::kDesc);
    return v;
}

// ---- signals ---------------------------------------------------------------------------------

struct Stereo {
    std::vector<float> l, r;
};

// music-like test signal: tones, filtered noise and decaying bursts on every beat, about -12 dBFS
static Stereo testSignal(double sr, double seconds)
{
    const size_t n = size_t(sr * seconds);
    Stereo s;
    s.l.resize(n);
    s.r.resize(n);
    uint32_t seed = 12345;
    double lp = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        const double t = double(i) / sr;
        seed = seed * 1664525u + 1013904223u;
        const double noise = (double(seed >> 8) / double(1u << 24)) * 2.0 - 1.0;
        lp += 0.2 * (noise - lp);
        const double beat = std::fmod(t, 0.5);
        const double burst = std::exp(-beat * 30.0) * std::sin(2.0 * M_PI * 60.0 * beat);
        const double tone = 0.15 * std::sin(2.0 * M_PI * 220.0 * t) + 0.08 * std::sin(2.0 * M_PI * 1760.0 * t);
        s.l[i] = float(0.25 * burst + tone + 0.08 * lp);
        s.r[i] = float(0.25 * burst + 0.9 * tone + 0.08 * noise * 0.5 + 0.04 * lp);
    }
    return s;
}

static void render(RackEngine& e, const Stereo& in, Stereo& out, uint32_t block, RackEngine::Time t = {},
                   void (*perBlock)(RackEngine&, size_t, size_t) = nullptr)
{
    const size_t n = in.l.size();
    out.l.assign(n, 0.0f);
    out.r.assign(n, 0.0f);
    for (size_t pos = 0; pos < n; pos += block)
    {
        const uint32_t k = uint32_t(std::min<size_t>(block, n - pos));
        if (perBlock)
            perBlock(e, pos, n);
        e.process(in.l.data() + pos, in.r.data() + pos, out.l.data() + pos, out.r.data() + pos, k, t);
        if (t.playing)
            t.beat += double(k) / e.sampleRate() * t.tempo / 60.0;
    }
}

// ---- presets ---------------------------------------------------------------------------------

static bool strieq(const char* a, const char* b)
{
    for (; *a && *b; ++a, ++b)
        if (std::tolower((unsigned char)*a) != std::tolower((unsigned char)*b))
            return false;
    return *a == *b;
}

static void testPresets()
{
    std::printf("presets (%u)\n", rack::kNumPresets);
    auto mods = allModules(false);
    std::vector<std::string> skipped;
    for (uint32_t p = 0; p < rack::kNumPresets; ++p)
    {
        const rack::Preset& pr = rack::kPresets[p];
        std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
        std::string missing;
        for (uint32_t s = 0; s < pr.numSlots; ++s)
            if (!e->find(pr.slots[s].id))
                missing += std::string(missing.empty() ? "" : ", ") + pr.slots[s].id;
        if (!missing.empty())
        {
#ifdef RACK_FULL_BUILD
            CHECK(false, "%s: modules missing in a full build: %s", pr.name, missing.c_str());
#else
            skipped.push_back(std::string(pr.name) + " (" + missing + ")");
#endif
            continue;
        }
        // the generated slider names must be the modules' slider names
        for (uint32_t s = 0; s < pr.numSlots; ++s)
        {
            const nulljsfx::ModuleDesc* d = e->find(pr.slots[s].id);
            for (uint32_t k = 0; k < pr.slots[s].numValues; ++k)
            {
                const rack::PresetValue& v = pr.slots[s].values[k];
                CHECK(v.index < d->numSliders && strieq(d->sliders[v.index].name, v.name), "%s: %s slider %u is %s, not %s",
                      pr.name, d->id, unsigned(v.index) + 1, v.index < d->numSliders ? d->sliders[v.index].name : "-", v.name);
            }
        }
        for (uint32_t r = 0; r < pr.numRoutes; ++r)
        {
            const rack::PresetRoute& rt = pr.routes[r];
            const nulljsfx::ModuleDesc* d = rt.slot < pr.numSlots ? e->find(pr.slots[rt.slot].id) : nullptr;
            CHECK(d && rt.value < d->numSliders && strieq(d->sliders[rt.value].name, rt.name), "%s: route %u target %s",
                  pr.name, r + 1, rt.name);
        }
        double peak[2] = {}, rms[2] = {};
        for (int k = 0; k < 2; ++k)
        {
            const double sr = k ? 96000.0 : 44100.0;
            e->setSampleRate(sr);
            std::string err;
            CHECK(e->loadPreset(pr, &err), "%s: %s", pr.name, err.c_str());
            const Stereo in = testSignal(sr, 4.0);
            Stereo out;
            RackEngine::Time t;
            t.tempo = 120.0;
            t.playing = true;
            t.valid = true;
            // sweep Macro 1 from 0 to 100% over the render (the macro presets' main control)
            render(*e, in, out, 512, t, [](RackEngine& en, size_t pos, size_t n) {
                en.setParam(rack::kMacro1, 100.0f * float(pos) / float(n));
            });
            bool finite = true;
            double sum = 0.0;
            for (size_t i = 0; i < out.l.size(); ++i)
            {
                finite = finite && std::isfinite(out.l[i]) && std::isfinite(out.r[i]);
                peak[k] = std::max(peak[k], double(std::max(std::fabs(out.l[i]), std::fabs(out.r[i]))));
                if (i >= out.l.size() / 4)
                    sum += double(out.l[i]) * out.l[i] + double(out.r[i]) * out.r[i];
            }
            rms[k] = std::sqrt(sum / (out.l.size() * 1.5));
            CHECK(finite, "%s at %.0f Hz: not finite", pr.name, sr);
            CHECK(peak[k] < 4.0, "%s at %.0f Hz: peak %.2f", pr.name, sr, peak[k]);
            CHECK(rms[k] > 1e-3, "%s at %.0f Hz: silent (rms %.2g)", pr.name, sr, rms[k]);
        }
        std::printf("  %-22s %-8s %u slots %u routes  peak %.2f / %.2f  rms %.3f / %.3f  latency %u\n", pr.name,
                    pr.category, pr.numSlots, pr.numRoutes, peak[0], peak[1], rms[0], rms[1], e->latency());
        // 4.0: a preset with routes from the MIDI sources also plays with a note held (low, middle, high)
        bool midi = false;
        for (uint32_t r = 0; r < pr.numRoutes; ++r)
            midi = midi || rack::sourceFromSymbol(pr.routes[r].source) >= int(rack::kSrcNote);
        for (int note : { 36, 60, 84 })
        {
            if (!midi)
                break;
            const double sr = 48000.0;
            e->setSampleRate(sr);
            e->loadPreset(pr);
            RackEngine::MidiEvent on;
            on.frame = 0;
            on.size = 3;
            on.data[0] = 0x90;
            on.data[1] = uint8_t(note);
            on.data[2] = 127;
            e->setMidi(&on, 1);
            const Stereo in = testSignal(sr, 2.0);
            Stereo out;
            render(*e, in, out, 512);
            double pk = 0.0, sum = 0.0;
            bool finite = true;
            for (size_t i = 0; i < out.l.size(); ++i)
            {
                finite = finite && std::isfinite(out.l[i]) && std::isfinite(out.r[i]);
                pk = std::max(pk, double(std::max(std::fabs(out.l[i]), std::fabs(out.r[i]))));
                sum += double(out.l[i]) * out.l[i] + double(out.r[i]) * out.r[i];
            }
            CHECK(finite && pk < 4.0, "%s with note %d: peak %.2f", pr.name, note, pk);
            std::printf("    with note %d held (velocity 127): peak %.2f  rms %.3f\n", note, pk, std::sqrt(sum / (out.l.size() * 2.0)));
        }
    }
    for (const std::string& s : skipped)
        std::printf("  skipped (modules not in this build): %s\n", s.c_str());
}

// ---- one slot == the module alone ------------------------------------------------------------

static void testExact(const char* id, const std::vector<std::pair<uint32_t, float>>& norms)
{
    auto mods = allModules(false);
    std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
    const nulljsfx::ModuleDesc* d = e->find(id);
    if (!d)
    {
        std::printf("  %s: not in this build, skipped\n", id);
        return;
    }
    for (double sr : { 44100.0, 96000.0 })
    {
        e->setSampleRate(sr);
        e->setSlot(0, "");
        e->setSlot(0, id);
        std::unique_ptr<nulljsfx::Module> m(d->create());
        m->setSampleRate(sr);
        for (uint32_t v = 0; v < d->numSliders; ++v)
            m->setValue(v, d->sliders[v].def);
        for (auto& nv : norms)
        {
            e->setParam(rack::valueParam(0, nv.first), nv.second);
            m->setValue(nv.first, e->plainValue(0, nv.first, nv.second));
        }
        const Stereo in = testSignal(sr, 2.0);
        Stereo a, b;
        render(*e, in, a, 300); // host blocks of 300: the engine runs 128-sample chunks
        b.l.assign(in.l.size(), 0.0f);
        b.r.assign(in.l.size(), 0.0f);
        const nulljsfx::ModuleTime mt;
        size_t pos = 0;
        // the same chunks as the engine (128 within each 300-sample host block)
        while (pos < in.l.size())
        {
            const size_t blockEnd = std::min(in.l.size(), pos + 300);
            for (size_t p = pos; p < blockEnd; p += RackEngine::kChunk)
            {
                const uint32_t k = uint32_t(std::min<size_t>(RackEngine::kChunk, blockEnd - p));
                m->process(in.l.data() + p, in.r.data() + p, b.l.data() + p, b.r.data() + p, k, mt);
            }
            pos = blockEnd;
        }
        size_t diffs = 0;
        for (size_t i = 0; i < in.l.size(); ++i)
            diffs += (a.l[i] != b.l[i]) + (a.r[i] != b.r[i]);
        CHECK(diffs == 0, "%s at %.0f Hz: %zu samples differ from the module alone", id, sr, diffs);
        std::printf("  %-8s %6.0f Hz  bit-exact: %s\n", id, sr, diffs == 0 ? "yes" : "NO");
    }
}

// ---- bands -----------------------------------------------------------------------------------

static double magDb(const std::vector<float>& ir, double f, double sr)
{
    std::complex<double> h(0.0, 0.0);
    const double w = -2.0 * M_PI * f / sr;
    for (size_t i = 0; i < ir.size(); ++i)
        if (ir[i] != 0.0f)
            h += double(ir[i]) * std::polar(1.0, w * double(i));
    return 20.0 * std::log10(std::abs(h) + 1e-12);
}

static void testBands()
{
    auto mods = allModules(true);
    const double sr = 48000.0;
    for (float lat : { 0.0f, 333.0f })
        for (int band = rack::kBandLow; band <= rack::kBandHigh; ++band)
        {
            std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
            e->setSampleRate(sr);
            e->setSlot(0, "identity");
            e->setParam(rack::valueParam(0, 0), lat / 4000.0f);
            e->setParam(rack::slotParam(0, rack::kSlotBand), float(band));
            const size_t n = 16384;
            Stereo in, out;
            in.l.assign(n, 0.0f);
            in.r.assign(n, 0.0f);
            in.l[0] = in.r[0] = 1.0f;
            render(*e, in, out, 512);
            CHECK(e->latency() == uint32_t(lat), "latency %u, expected %.0f", e->latency(), lat);
            // magnitude response at 120 log-spaced frequencies, 20 Hz .. 20 kHz
            double worst = 0.0;
            for (int k = 0; k < 120; ++k)
                worst = std::max(worst, std::fabs(magDb(out.l, 20.0 * std::pow(1000.0, k / 119.0), sr)));
            CHECK(worst < 0.01, "band %s latency %.0f: %.4f dB off flat", rack::kBandOptions[band], lat, worst);
            // and the module really gets only its band: muted, that band is gone (crossovers 200 / 2500 Hz)
            e->setParam(rack::valueParam(0, 1), 1.0f);
            render(*e, in, out, 512);
            const double fIn = band == rack::kBandLow ? 50.0 : band == rack::kBandMid ? 700.0 : 10000.0;
            const double fOut = band == rack::kBandHigh ? 50.0 : 10000.0;
            const double gIn = magDb(out.l, fIn, sr), gOut = magDb(out.l, fOut, sr);
            CHECK(gIn < -20.0 && std::fabs(gOut) < 0.1, "band %s muted: %.1f dB in band, %.2f dB outside", rack::kBandOptions[band], gIn, gOut);
            std::printf("  band %-4s latency %3.0f: max deviation %.5f dB; muted %.1f dB at %.0f Hz, %.2f dB at %.0f Hz\n",
                        rack::kBandOptions[band], lat, worst, gIn, fIn, gOut, fOut);
        }
}

// 4.0: the split into 2..5 bands sums flat; a muted module takes only its band; Bypass and Solo
static void testSplitBands()
{
    auto mods = allModules(true);
    const double sr = 48000.0;
    const size_t n = 16384;
    Stereo in, out;
    in.l.assign(n, 0.0f);
    in.r.assign(n, 0.0f);
    in.l[0] = in.r[0] = 1.0f;
    // the centre of band b of 5 at the defaults 100 / 400 / 1600 / 6400 Hz
    const double centre[5] = { 30.0, 200.0, 800.0, 3200.0, 15000.0 };
    for (int nb = 2; nb <= 5; ++nb)
        for (int b = 1; b <= nb; ++b)
        {
            std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
            e->setSampleRate(sr);
            e->setSlot(0, "identity");
            e->setParam(rack::valueParam(0, 0), (b == 2 ? 333.0f : 0.0f) / 4000.0f);
            e->setParam(rack::kSplitBands, float(nb));
            e->setParam(rack::splitParam(0), float(b));
            render(*e, in, out, 512);
            double worst = 0.0;
            for (int k = 0; k < 120; ++k)
                worst = std::max(worst, std::fabs(magDb(out.l, 20.0 * std::pow(1000.0, k / 119.0), sr)));
            CHECK(worst < 0.01, "%d bands, band %d: %.4f dB off flat", nb, b, worst);
            // muted: band b is gone, a band far from it stays (for nb < 5 the top band runs from Split nb-1)
            e->setParam(rack::valueParam(0, 1), 1.0f);
            render(*e, in, out, 512);
            const double fIn = b == nb ? (nb == 5 ? 15000.0 : centre[4]) : centre[b - 1];
            const double fOut = b <= nb / 2 ? 15000.0 : 30.0;
            const double gIn = magDb(out.l, fIn, sr), gOut = magDb(out.l, fOut, sr);
            // (a two-octave band between LR4 slopes is down by about 19 dB at its centre)
            CHECK(gIn < (b == 1 || b == nb ? -20.0 : -15.0) && std::fabs(gOut) < 0.1, "%d bands, band %d muted: %.1f dB in band, %.2f dB outside", nb, b, gIn, gOut);
            // Bypass of that band: the muted module does not run, the sum is flat again
            e->setParam(rack::kBandBypass1 + uint32_t(b - 1), 1.0f);
            render(*e, in, out, 512);
            double worstB = 0.0;
            for (int k = 0; k < 120; ++k)
                worstB = std::max(worstB, std::fabs(magDb(out.l, 20.0 * std::pow(1000.0, k / 119.0), sr)));
            CHECK(worstB < 0.01, "%d bands, band %d bypassed: %.4f dB off flat", nb, b, worstB);
            if (nb == 5 || nb == 2)
                std::printf("  %d bands, band %d: max deviation %.5f dB; muted %.1f dB at %.0f Hz, %.2f dB at %.0f Hz; bypassed %.5f dB\n",
                            nb, b, worst, gIn, fIn, gOut, fOut, worstB);
        }
    // Solo of band 1 (5 bands, a slot on band 3): only the lows are left
    {
        std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
        e->setSampleRate(sr);
        e->setSlot(0, "identity");
        e->setParam(rack::splitParam(0), 3.0f);
        e->setParam(rack::kBandSolo1, 1.0f);
        render(*e, in, out, 512);
        const double lo = magDb(out.l, 30.0, sr), hi = magDb(out.l, 3200.0, sr);
        CHECK(std::fabs(lo) < 0.1 && hi < -30.0, "band 1 solo: %.2f dB at 30 Hz, %.1f dB at 3.2 kHz", lo, hi);
        // no slot on a split band: Solo does nothing (bit for bit the input)
        e->setParam(rack::splitParam(0), 0.0f);
        render(*e, in, out, 512);
        bool same = true;
        for (size_t i = 0; i < n; ++i)
            same = same && out.l[i] == in.l[i] && out.r[i] == in.r[i];
        CHECK(same, "band solo without a split slot changed the sound");
        std::printf("  band 1 solo: %.2f dB at 30 Hz, %.1f dB at 3.2 kHz; without a split slot it does nothing\n", lo, hi);
    }
}

// ---- channels --------------------------------------------------------------------------------

static void testChannels()
{
    auto mods = allModules(true);
    const double sr = 44100.0;
    const Stereo in = testSignal(sr, 1.0);
    for (const char* id : { "identity", "tilt" })
        for (int ch = rack::kChanMid; ch <= rack::kChanRight; ++ch)
        {
            std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
            if (!e->find(id))
                continue;
            e->setSampleRate(sr);
            e->setSlot(0, id);
            if (std::string(id) == "tilt")
                e->setParam(rack::valueParam(0, 0), 0.9f); // Amount +80: a strong tilt
            e->setParam(rack::slotParam(0, rack::kSlotChannel), float(ch));
            Stereo out;
            render(*e, in, out, 512);
            double err = 0.0, moved = 0.0;
            for (size_t i = 0; i < in.l.size(); ++i)
            {
                double keep, keepIn, proc, procIn;
                switch (ch)
                {
                case rack::kChanMid:  keep = (out.l[i] - double(out.r[i])) * 0.5; keepIn = (in.l[i] - double(in.r[i])) * 0.5;
                                      proc = (out.l[i] + double(out.r[i])) * 0.5; procIn = (in.l[i] + double(in.r[i])) * 0.5; break;
                case rack::kChanSide: keep = (out.l[i] + double(out.r[i])) * 0.5; keepIn = (in.l[i] + double(in.r[i])) * 0.5;
                                      proc = (out.l[i] - double(out.r[i])) * 0.5; procIn = (in.l[i] - double(in.r[i])) * 0.5; break;
                case rack::kChanLeft: keep = out.r[i]; keepIn = in.r[i]; proc = out.l[i]; procIn = in.l[i]; break;
                default:              keep = out.l[i]; keepIn = in.l[i]; proc = out.r[i]; procIn = in.r[i]; break;
                }
                err = std::max(err, std::fabs(keep - keepIn));
                moved = std::max(moved, std::fabs(proc - procIn));
            }
            const bool lr = ch == rack::kChanLeft || ch == rack::kChanRight;
            const double tol = lr ? 0.0 : 1e-6; // M/S: the matrix rounds in float
            CHECK(err <= tol, "%s on %s: untouched component off by %.3g", id, rack::kChannelOptions[ch], err);
            if (std::string(id) == "tilt")
                CHECK(moved > 1e-3, "tilt on %s: processed component unchanged", rack::kChannelOptions[ch]);
            std::printf("  %-8s on %-5s untouched component max error %.3g%s, processed changed by %.3g\n", id,
                        rack::kChannelOptions[ch], err, lr ? " (bit-exact required)" : "", moved);
        }
}

// ---- modulation ------------------------------------------------------------------------------

static void testModulation()
{
    auto mods = allModules(false);
    const double sr = 44100.0;
    const Stereo in = testSignal(sr, 2.0);
    if (!RackEngine(mods.data(), uint32_t(mods.size())).find("tilt"))
    {
        std::printf("  tilt not in this build, skipped\n");
        return;
    }
    {
        std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
        e->setSampleRate(sr);
        e->setSlot(0, "tilt");
        e->setParam(rack::kLfo1Rate, 2.0f);
        rack::Route r;
        r.source = rack::kSrcLfo1;
        r.slot = 0;
        r.value = 0;
        r.depth = 0.5f;
        e->setRoutes(&r, 1);
        float lo = 1.0f, hi = 0.0f;
        Stereo out;
        out.l.resize(512);
        out.r.resize(512);
        for (size_t pos = 0; pos + 512 <= in.l.size(); pos += 512)
        {
            e->process(in.l.data() + pos, in.r.data() + pos, out.l.data(), out.r.data(), 512, {});
            lo = std::min(lo, e->effective(0, 0));
            hi = std::max(hi, e->effective(0, 0));
        }
        CHECK(hi - lo > 0.9f, "LFO route moved the value only %.3f..%.3f", lo, hi);
        std::printf("  LFO 1 -> tilt amount, depth 0.5: effective value %.3f .. %.3f\n", lo, hi);
    }
    for (int k = 0; k < 2; ++k)
    {
        // a: no routes; b: macro 1 at 0 with depth 0.7 (k = 0) or macro at 80% with depth 0 (k = 1)
        Stereo a, b;
        for (int pass = 0; pass < 2; ++pass)
        {
            std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
            e->setSampleRate(sr);
            e->setSlot(0, "tilt");
            e->setParam(rack::valueParam(0, 0), 0.3f);
            if (pass)
            {
                rack::Route r;
                r.source = rack::kSrcMacro1;
                r.depth = k ? 0.0f : 0.7f;
                e->setParam(rack::kMacro1, k ? 80.0f : 0.0f);
                e->setRoutes(&r, 1);
            }
            render(*e, in, pass ? b : a, 512);
        }
        size_t diffs = 0;
        for (size_t i = 0; i < a.l.size(); ++i)
            diffs += (a.l[i] != b.l[i]) + (a.r[i] != b.r[i]);
        CHECK(diffs == 0, "%s changed %zu samples", k ? "macro 80% depth 0" : "macro 0 depth 0.7", diffs);
        std::printf("  %s: %s\n", k ? "macro at 80%, depth 0  " : "macro at 0, depth 0.7   ", diffs ? "CHANGED" : "no change");
    }
}

// ---- the 4.0 modulators ----------------------------------------------------------------------

static void testModulators()
{
    auto mods = allModules(true);
    const double sr = 48000.0;
    // runs e over n samples of in (blocks of 128), calling f after each block
    auto run = [&](RackEngine& e, const Stereo& in, const std::function<void(size_t)>& f) {
        std::vector<float> ol(128), orr(128);
        for (size_t pos = 0; pos + 128 <= in.l.size(); pos += 128)
        {
            e.process(in.l.data() + pos, in.r.data() + pos, ol.data(), orr.data(), 128, {});
            f(pos);
        }
    };
    auto sine = [&](double hz, double amp, double secs) {
        Stereo s;
        const size_t n = size_t(secs * sr);
        s.l.resize(n);
        s.r.resize(n);
        for (size_t i = 0; i < n; ++i)
            s.l[i] = s.r[i] = float(amp * std::sin(2.0 * M_PI * hz * double(i) / sr));
        return s;
    };
    auto route = [](int src, int slot, int value, float depth, float curve = 0.0f) {
        rack::Route r;
        r.source = src; r.slot = slot; r.value = value; r.depth = depth; r.curve = curve;
        return r;
    };
    std::string ids[rack::kSlots] = { "identity" };

    // Smooth Random: 0..1, new values at Rate, smooth at 100 %, steps at 0 %
    for (float smooth : { 100.0f, 0.0f })
    {
        std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
        e->setSampleRate(sr);
        e->setParam(rack::kRandRate, 4.0f);
        e->setParam(rack::kRandSmooth, smooth);
        float lo = 1.0f, hi = 0.0f, prev = -1.0f, jump = 0.0f;
        const Stereo in = sine(100.0, 0.1, 4.0);
        run(*e, in, [&](size_t) {
            const float v = e->sourceValue(rack::kSrcRand);
            lo = std::min(lo, v);
            hi = std::max(hi, v);
            if (prev >= 0.0f)
                jump = std::max(jump, std::fabs(v - prev));
            prev = v;
        });
        CHECK(lo >= 0.0f && hi <= 1.0f && hi - lo > 0.3f, "random, smooth %.0f: %.3f .. %.3f", smooth, lo, hi);
        CHECK(smooth > 0.0f ? jump < 0.06f : jump > 0.1f, "random, smooth %.0f: largest step %.3f", smooth, jump);
        std::printf("  random 4 Hz, smooth %3.0f%%: %.3f .. %.3f, largest step between chunks %.3f\n", smooth, lo, hi, jump);
    }

    // Follower: the level after slot 1; a muted module there leaves nothing
    for (int muted = 0; muted < 2; ++muted)
    {
        std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
        e->setSampleRate(sr);
        e->setSlots(ids);
        e->setParam(rack::valueParam(0, 1), float(muted));
        e->setParam(rack::kFollowSlot, 1.0f);
        e->setParam(rack::kFollowGain, 0.0f);
        float last = 0.0f;
        run(*e, sine(200.0, 0.5, 1.0), [&](size_t) { last = e->sourceValue(rack::kSrcFollow); });
        CHECK(muted ? last == 0.0f : std::fabs(last - 0.5f) < 0.05f, "follower after slot 1%s: %.3f", muted ? " (muted)" : "", last);
        std::printf("  follower after slot 1%s: %.3f\n", muted ? " (muted)" : "        ", last);
    }

    // Pitch: a 220 Hz sine between 80 Hz and 1 kHz is at log(220/80)/log(1000/80)
    for (double hz : { 110.0, 220.0, 660.0 })
    {
        std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
        e->setSampleRate(sr);
        e->setSlots(ids);
        const rack::Route r = route(rack::kSrcPitch, 0, 1, 0.0f); // listens, moves nothing
        e->setRoutes(&r, 1);
        float last = 0.0f;
        run(*e, sine(hz, 0.3, 1.0), [&](size_t) { last = e->sourceValue(rack::kSrcPitch); });
        const double want = std::log(hz / 80.0) / std::log(1000.0 / 80.0);
        CHECK(std::fabs(last - want) < 0.01, "pitch of %.0f Hz: %.4f, expected %.4f", hz, last, want);
        std::printf("  pitch of %3.0f Hz: %.4f (expected %.4f)\n", hz, last, want);
    }

    // ADSR: input above -30 dB opens it (attack 10 ms to 1, decay 200 ms to 60 %), silence releases it
    {
        std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
        e->setSampleRate(sr);
        Stereo in = sine(300.0, 0.5, 2.0);
        for (size_t i = in.l.size() / 2; i < in.l.size(); ++i)
            in.l[i] = in.r[i] = 0.0f;
        float peak = 0.0f, atHalf = 0.0f, last = 1.0f;
        run(*e, in, [&](size_t pos) {
            const float v = e->sourceValue(rack::kSrcAdsr);
            if (pos < size_t(0.1 * sr))
                peak = std::max(peak, v);
            if (pos + 128 >= in.l.size() / 2 && pos < in.l.size() / 2)
                atHalf = v;
            last = v;
        });
        CHECK(peak == 1.0f && std::fabs(atHalf - 0.6f) < 1e-6f && last == 0.0f, "adsr: peak %.3f, sustain %.3f, end %.3f", peak, atHalf, last);
        std::printf("  adsr: peak %.2f in the first 100 ms, sustain %.2f at 1 s, %.2f after the release\n", peak, atHalf, last);
    }

    // a route to a modulator setting: Macro 1 at 100 % moves LFO 1 Rate (1 Hz) to the top (20 Hz)
    for (int moved = 0; moved < 2; ++moved)
    {
        std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
        e->setSampleRate(sr);
        e->setParam(rack::kMacro1, 100.0f);
        const rack::Route r = route(rack::kSrcMacro1, rack::kModSlot, 0, moved ? 1.0f : 0.0f);
        e->setRoutes(&r, 1);
        int flips = 0;
        float prev = 0.0f;
        run(*e, sine(100.0, 0.1, 1.0), [&](size_t) {
            const float v = e->sourceValue(rack::kSrcLfo1);
            flips += (v >= 0.0f) != (prev >= 0.0f);
            prev = v;
        });
        CHECK(moved ? flips >= 38 && flips <= 41 : flips >= 1 && flips <= 3, "LFO 1 rate %s: %d sign changes in 1 s", moved ? "moved" : "kept", flips);
        std::printf("  LFO 1 Rate %s: %d sign changes in 1 s\n", moved ? "moved to 20 Hz by Macro 1" : "at 1 Hz                 ", flips);
    }

    // Remap: Macro 1 at 50 % through curve +1 reaches 0.5^0.25 of the depth
    {
        std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
        e->setSampleRate(sr);
        e->setSlots(ids);
        e->setParam(rack::kMacro1, 50.0f);
        const rack::Route r = route(rack::kSrcMacro1, 0, 0, 1.0f, 1.0f);
        e->setRoutes(&r, 1);
        float eff = 0.0f;
        run(*e, sine(100.0, 0.1, 0.1), [&](size_t) { eff = e->effective(0, 0); });
        const float want = float(std::pow(0.5, 0.25));
        CHECK(std::fabs(eff - want) < 1e-6f && rack::remap(-0.5f, -1.0f) == -0.0625f && rack::remap(0.3f, 0.0f) == 0.3f,
              "remap: %.6f, expected %.6f", eff, want);
        std::printf("  remap +1: macro 50%% -> %.4f (0.5^0.25)\n", eff);
    }
}

// ---- the MIDI input (4.0) ------------------------------------------------------------------------

static void testMidi()
{
    auto mods = allModules(true);
    const double sr = 48000.0;
    using Ev = RackEngine::MidiEvent;
    std::vector<float> zl(128, 0.0f), zr(128, 0.0f), ol(128), orr(128);
    // one block of silence with these events
    auto block = [&](RackEngine& e, std::vector<Ev> ev) {
        e.setMidi(ev.empty() ? nullptr : ev.data(), uint32_t(ev.size()));
        e.process(zl.data(), zr.data(), ol.data(), orr.data(), 128, {});
    };
    auto ev = [](uint32_t f, uint8_t a, uint8_t b, uint8_t c) { Ev x; x.frame = f; x.size = 3; x.data[0] = a; x.data[1] = b; x.data[2] = c; return x; };
    auto near = [](float a, double b) { return std::fabs(double(a) - b) < 1e-6; };

    // notes: last note priority, the velocity of the last note-on, the gate; the note is held after the release
    {
        std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
        e->setSampleRate(sr);
        block(*e, { ev(10, 0x90, 60, 100) });
        const bool a = near(e->sourceValue(rack::kSrcNote), 60.0 / 127.0) && near(e->sourceValue(rack::kSrcVelocity), 100.0 / 127.0) &&
                       e->sourceValue(rack::kSrcGate) == 1.0f;
        block(*e, { ev(0, 0x90, 72, 50) });
        const bool b = near(e->sourceValue(rack::kSrcNote), 72.0 / 127.0) && near(e->sourceValue(rack::kSrcVelocity), 50.0 / 127.0);
        block(*e, { ev(0, 0x80, 72, 0) });
        const bool c = near(e->sourceValue(rack::kSrcNote), 60.0 / 127.0) && e->sourceValue(rack::kSrcGate) == 1.0f;
        block(*e, { ev(5, 0x90, 60, 0) }); // velocity 0 = note-off
        const bool d = near(e->sourceValue(rack::kSrcNote), 60.0 / 127.0) && e->sourceValue(rack::kSrcGate) == 0.0f;
        CHECK(a && b && c && d, "midi notes: %d %d %d %d", a, b, c, d);
        // an event late in a long host block reaches the chunk it falls in
        std::vector<float> l(512, 0.0f), r(512, 0.0f), o1(512), o2(512);
        std::vector<Ev> late = { ev(400, 0x90, 64, 127) };
        e->setMidi(late.data(), 1);
        e->process(l.data(), r.data(), o1.data(), o2.data(), 512, {});
        CHECK(near(e->sourceValue(rack::kSrcNote), 64.0 / 127.0), "midi note at frame 400 of 512");
        std::printf("  notes: last note priority, velocity, gate, a note at frame 400 of a 512 block: ok\n");
    }

    // the channel: MIDI Channel 2 ignores channel 1
    {
        std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
        e->setSampleRate(sr);
        e->setParam(rack::kMidiChannel, 2.0f);
        block(*e, { ev(0, 0x90, 60, 100) });
        const bool ignored = e->sourceValue(rack::kSrcGate) == 0.0f;
        block(*e, { ev(0, 0x91, 61, 100) });
        CHECK(ignored && near(e->sourceValue(rack::kSrcNote), 61.0 / 127.0), "midi channel 2");
    }

    // mod wheel, CC 74, pressure and bend glide to their values over 10 ms
    {
        std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
        e->setSampleRate(sr);
        block(*e, { ev(0, 0xB0, 1, 127), ev(1, 0xB0, 74, 64), ev(2, 0xD0, 32, 0), ev(3, 0xE0, 0x7F, 0x7F) });
        const float first = e->sourceValue(rack::kSrcModWheel);
        for (int i = 0; i < 100; ++i)
            block(*e, {});
        const bool v = near(e->sourceValue(rack::kSrcModWheel), 1.0) && near(e->sourceValue(rack::kSrcCC), 64.0 / 127.0) &&
                       near(e->sourceValue(rack::kSrcPressure), 32.0 / 127.0) && near(e->sourceValue(rack::kSrcBend), 1.0);
        block(*e, { ev(0, 0xE0, 0, 0x40) });
        for (int i = 0; i < 100; ++i)
            block(*e, {});
        CHECK(first > 0.1f && first < 0.5f && v && e->sourceValue(rack::kSrcBend) == 0.0f,
              "midi controllers: first %.3f, glided %d, bend centre %.4f", first, v, e->sourceValue(rack::kSrcBend));
        std::printf("  controllers: mod wheel %.3f after one chunk, then 1; CC 74, pressure, bend up and centre: ok\n", first);
    }

    // the ADSR: Trigger Audio (the default) ignores notes; Trigger MIDI opens with a note and
    // releases with its note-off; a new note starts the attack again
    for (int trig = 0; trig < 2; ++trig)
    {
        std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
        e->setSampleRate(sr);
        e->setParam(rack::kAdsrTrigger, float(trig));
        block(*e, { ev(0, 0x90, 60, 100) });
        float peak = 0.0f;
        for (int i = 0; i < 150; ++i) // 400 ms: attack 10 ms, decay 200 ms to 60 %
        {
            block(*e, {});
            peak = std::max(peak, e->sourceValue(rack::kSrcAdsr));
        }
        const float sus = e->sourceValue(rack::kSrcAdsr);
        block(*e, { ev(0, 0x90, 62, 100) });
        for (int i = 0; i < 2; ++i)
            block(*e, {});
        const float again = e->sourceValue(rack::kSrcAdsr);
        block(*e, { ev(0, 0x80, 60, 0), ev(1, 0x80, 62, 0) });
        for (int i = 0; i < 200; ++i)
            block(*e, {});
        const float end = e->sourceValue(rack::kSrcAdsr);
        if (trig)
            CHECK(peak == 1.0f && near(sus, 0.6) && again > 0.7f && end == 0.0f, "adsr by midi: peak %.3f sustain %.3f again %.3f end %.3f", peak, sus, again, end);
        else
            CHECK(peak == 0.0f && end == 0.0f, "adsr trigger audio ignores notes: %.3f", peak);
        if (trig)
            std::printf("  adsr by MIDI: peak %.2f, sustain %.2f, a new note %.2f, %.2f after the release\n", peak, sus, again, end);
    }

    // a route from Note: the identity module's value 1 follows the note
    {
        std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
        e->setSampleRate(sr);
        std::string ids[rack::kSlots] = { "identity" };
        e->setSlots(ids);
        rack::Route r;
        r.source = rack::kSrcNote; r.slot = 0; r.value = 0; r.depth = 1.0f;
        e->setRoutes(&r, 1);
        block(*e, { ev(0, 0x90, 96, 100) });
        block(*e, {});
        CHECK(near(e->effective(0, 0), 96.0 / 127.0), "route from note: %.4f", e->effective(0, 0));
    }
}

// ---- module data (4.2) ---------------------------------------------------------------------------

static void testModuleData()
{
    auto mods = allModules(false);
    const double sr = 48000.0;
    RackEngine probe(mods.data(), uint32_t(mods.size()));
    const nulljsfx::ModuleDesc* nr = probe.find("noise_reduction");
    if (!nr)
    {
        std::printf("  noise_reduction not in this build, skipped\n");
        return;
    }
    // a steady noise; Learn on it for 1 s in a module of its own
    Stereo noise;
    const size_t n = size_t(sr * 2.0);
    noise.l.resize(n);
    noise.r.resize(n);
    uint32_t seed = 777;
    double lp = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        seed = seed * 1664525u + 1013904223u;
        const double x = (double(seed >> 8) / double(1u << 24)) * 2.0 - 1.0;
        lp += 0.1 * (x - lp);
        noise.l[i] = noise.r[i] = float(0.05 * lp + 0.01 * x);
    }
    std::unique_ptr<nulljsfx::Module> m(nr->create());
    m->setSampleRate(sr);
    for (uint32_t v = 0; v < nr->numSliders; ++v)
        m->setValue(v, nr->sliders[v].def);
    CHECK(m->saveData().empty(), "a new Noise Reduction has data");
    std::vector<float> ol(512), orr(512);
    nulljsfx::ModuleTime mt;
    m->setValue(0, 1.0f);
    for (size_t pos = 0; pos + 512 <= size_t(sr); pos += 512)
        m->process(noise.l.data() + pos, noise.r.data() + pos, ol.data(), orr.data(), 512, mt);
    m->setValue(0, 0.0f);
    m->process(noise.l.data(), noise.r.data(), ol.data(), orr.data(), 512, mt);
    const std::string prof = m->saveData();
    CHECK(prof.size() > 1000, "no profile after Learn (%zu characters)", prof.size());

    std::string data[rack::kSlots], ids[rack::kSlots], back[rack::kSlots];
    data[2] = prof;
    ids[2] = "noise_reduction";
    ids[5] = "noise_reduction";
    // the state's order: "noiseprofiles" before "slots"
    {
        RackEngine e(mods.data(), uint32_t(mods.size()));
        e.setSampleRate(sr);
        e.setModuleData(data);
        e.setSlots(ids);
        Stereo out;
        render(e, noise, out, 512); // the profile reaches the audio thread
        for (uint32_t i = 0; i < rack::kSlots; ++i)
            back[i] = e.moduleData(i);
        CHECK(back[2] == prof && back[5].empty() && rack::formatSlots(back) == ",," + prof + ",,,,,",
              "noiseprofiles before slots: slot 3 %s", back[2] == prof ? "ok" : "lost");
        // the next change of slots brings nothing back
        ids[6] = "noise_reduction";
        e.setSlots(ids);
        CHECK(e.moduleData(6).empty() && e.moduleData(2) == prof, "a later new module got a profile");
        ids[6].clear();
        // a reorder carries the profile with the module
        std::string ro[rack::kSlots];
        ro[0] = "noise_reduction";
        ro[5] = "noise_reduction";
        e.setSlots(ro);
        render(e, noise, out, 512);
        CHECK(e.moduleData(0) == prof, "the profile did not follow a reorder");
    }
    // ... and after the slots, into an engine that had other modules
    {
        RackEngine e(mods.data(), uint32_t(mods.size()));
        e.setSampleRate(sr);
        std::string first[rack::kSlots];
        first[2] = "tilt";
        e.setSlots(first);
        e.setSlots(ids);
        e.setModuleData(data);
        Stereo out, plain;
        render(e, noise, out, 512);
        CHECK(e.moduleData(2) == prof && e.moduleData(0).empty(), "noiseprofiles after slots");
        // the profile works in the rack: the noise comes down against the same rack without it
        RackEngine f(mods.data(), uint32_t(mods.size()));
        f.setSampleRate(sr);
        f.setSlots(ids);
        render(f, noise, plain, 512);
        double a = 0.0, b = 0.0;
        for (size_t i = size_t(sr); i < n; ++i)
        {
            a += double(out.l[i]) * out.l[i];
            b += double(plain.l[i]) * plain.l[i];
        }
        CHECK(a < 0.5 * b, "the loaded profile does not reduce the noise (%.3g vs %.3g)", a, b);
        std::printf("  noiseprofiles: %zu characters for one profile, the noise %.1f dB lower with it\n",
                    rack::formatSlots(back).size(), 10.0 * std::log10(a / b));
    }
    // a damaged entry changes nothing
    {
        RackEngine e(mods.data(), uint32_t(mods.size()));
        e.setSampleRate(sr);
        std::string bad[rack::kSlots];
        bad[2] = "AQ==";
        e.setModuleData(bad);
        e.setSlots(ids);
        CHECK(e.moduleData(2).empty(), "a damaged profile was loaded");
    }
}

// ---- module data of Room Tone (4.3) --------------------------------------------------------------

static void testRoomToneData()
{
    auto mods = allModules(false);
    const double sr = 48000.0;
    RackEngine probe(mods.data(), uint32_t(mods.size()));
    const nulljsfx::ModuleDesc* rt = probe.find("room_tone");
    if (!rt)
    {
        std::printf("  room_tone not in this build, skipped\n");
        return;
    }
    Stereo noise;
    const size_t n = size_t(sr * 2.0);
    noise.l.resize(n);
    noise.r.resize(n);
    uint32_t seed = 555;
    double lp = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        seed = seed * 1664525u + 1013904223u;
        const double x = (double(seed >> 8) / double(1u << 24)) * 2.0 - 1.0;
        lp += 0.1 * (x - lp);
        noise.l[i] = float(0.05 * lp);
        noise.r[i] = float(0.04 * lp + 0.01 * x);
    }
    // Learn on it for 1 s in a module of its own
    std::unique_ptr<nulljsfx::Module> m(rt->create());
    m->setSampleRate(sr);
    for (uint32_t v = 0; v < rt->numSliders; ++v)
        m->setValue(v, rt->sliders[v].def);
    CHECK(m->saveData().empty(), "a new Room Tone has data");
    std::vector<float> ol(512), orr(512);
    nulljsfx::ModuleTime mt;
    m->setValue(0, 1.0f);
    for (size_t pos = 0; pos + 512 <= size_t(sr); pos += 512)
        m->process(noise.l.data() + pos, noise.r.data() + pos, ol.data(), orr.data(), 512, mt);
    m->setValue(0, 0.0f);
    m->process(noise.l.data(), noise.r.data(), ol.data(), orr.data(), 512, mt);
    const std::string prof = m->saveData();
    CHECK(prof.size() > 10000, "Room Tone: no profile after Learn (%zu characters)", prof.size());

    // the profile in the rack's "noiseprofiles" state comes back in its slot and fills the bed
    std::string data[rack::kSlots], ids[rack::kSlots];
    data[1] = prof;
    ids[1] = "room_tone";
    RackEngine e(mods.data(), uint32_t(mods.size()));
    e.setSampleRate(sr);
    e.setModuleData(data);
    e.setSlots(ids);
    Stereo silence, out;
    silence.l.assign(size_t(sr), 0.0f);
    silence.r.assign(size_t(sr), 0.0f);
    render(e, silence, out, 512); // the profile reaches the audio thread
    CHECK(e.moduleData(1) == prof, "Room Tone: the profile did not come back in its slot");
    // a damaged string loads nothing
    std::unique_ptr<nulljsfx::Module> b(rt->create());
    b->setSampleRate(sr);
    b->loadData("AQ==");
    b->process(noise.l.data(), noise.r.data(), ol.data(), orr.data(), 512, mt);
    CHECK(b->saveData().empty(), "Room Tone: a damaged profile was loaded");
}

// ---- scenes (4.0) --------------------------------------------------------------------------------

static void testScenes()
{
    auto mods = allModules(true);
    const double sr = 48000.0;
    if (!RackEngine(mods.data(), uint32_t(mods.size())).find("tilt"))
    {
        std::printf("  tilt not in this build, skipped\n");
        return;
    }
    // the state string round-trips; malformed scenes are skipped
    std::unique_ptr<rack::Scene[]> sc(new rack::Scene[rack::kScenes]), back(new rack::Scene[rack::kScenes]);
    sc[0].used = true;
    sc[0].ids[0] = "tilt";
    sc[0].vals[0][0] = 100.0f;
    sc[0].vals[0][1] = 0.2f;
    sc[0].macros[0] = 10.0f;
    sc[2] = sc[0];
    sc[2].vals[0][1] = 0.8f;
    sc[2].vals[0][0] = 50.0f;
    sc[2].macros[0] = 90.0f;
    const std::string str = rack::formatScenes(sc.get());
    rack::parseScenes(str.c_str(), back.get());
    CHECK(rack::formatScenes(back.get()) == str && back[2].used && !back[1].used && back[2].vals[0][1] == 0.8f, "scenes round trip");
    rack::parseScenes("9/a,,,,,,,/1/2|x/,,,,,,,/1/2|2/,,,,,,,/1,2/3", back.get());
    CHECK(!back[0].used && !back[1].used, "bad scenes accepted");
    std::printf("  scenes string round-trips (%zu characters for 2 scenes)\n", str.size());

    std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
    e->setSampleRate(sr);
    e->setSlot(0, "tilt");
    e->setParam(rack::valueParam(0, 0), 0.4f);
    rack::parseScenes(str.c_str(), sc.get());
    e->setScenes(sc.get());
    Stereo in = testSignal(sr, 0.05), out;
    auto at = [&](float scenesOn, float morph, float wantV, float wantMacro, const char* what) {
        e->setParam(rack::kScenesOn, scenesOn);
        e->setParam(rack::kSceneMorph, morph);
        render(*e, in, out, 512);
        const float v = e->effective(0, 0), m = e->sourceValue(rack::kSrcMacro1);
        CHECK(std::fabs(v - wantV) < 1e-6f && std::fabs(m - wantMacro) < 1e-6f, "scenes, %s: value %.4f macro %.4f", what, v, m);
        std::printf("  scenes, %-22s value %.3f, macro 1 %.3f\n", what, v, m);
    };
    at(0.0f, 50.0f, 0.4f, 0.0f, "off:");
    at(1.0f, 0.0f, 0.2f, 0.1f, "morph 0 (scene 1):");
    at(1.0f, 50.0f, 0.5f, 0.5f, "morph 50:");
    at(1.0f, 100.0f, 0.8f, 0.9f, "morph 100 (scene 3):");
    // other modules than the scenes hold: the slots keep their own values (the macros still morph)
    std::string ids[rack::kSlots] = { "identity", "tilt" };
    e->setSlots(ids);
    e->setParam(rack::valueParam(1, 0), 0.3f);
    render(*e, in, out, 512);
    CHECK(std::fabs(e->effective(1, 0) - 0.3f) < 1e-6f && std::fabs(e->sourceValue(rack::kSrcMacro1) - 0.9f) < 1e-6f, // Morph still at 100
          "scenes with other modules: value %.4f", e->effective(1, 0));
    // a preset clears the scenes
    e->loadPreset(rack::kPresets[0]);
    e->scenes(back.get());
    CHECK(!back[0].used && !back[2].used, "a preset kept the scenes");
    std::printf("  scenes with other modules in the slots: their own values; a preset clears the scenes\n");

    // a preset with scenes (Scene Morph Build): each scene is the preset with its changes
    for (uint32_t p = 0; p < rack::kNumPresets; ++p)
    {
        const rack::Preset& pr = rack::kPresets[p];
        if (!pr.numScenes)
            continue;
        std::unique_ptr<RackEngine> f(new RackEngine(mods.data(), uint32_t(mods.size())));
        bool have = true;
        for (uint32_t s = 0; s < pr.numSlots; ++s)
            have = have && f->find(pr.slots[s].id);
        if (!have)
        {
            std::printf("  %s: modules not in this build, skipped\n", pr.name);
            continue;
        }
        f->setSampleRate(sr);
        std::string err;
        CHECK(f->loadPreset(pr, &err), "%s: %s", pr.name, err.c_str());
        f->scenes(back.get());
        uint32_t used = 0;
        for (uint32_t k = 0; k < rack::kScenes; ++k)
            used += back[k].used;
        CHECK(used == pr.numScenes, "%s: %u scenes, not %u", pr.name, used, pr.numScenes);
        for (uint32_t j = 0; j < pr.numSceneValues; ++j)
        {
            const rack::PresetSceneValue& v = pr.sceneValues[j];
            if (v.slot >= rack::kSlots || v.value < 0)
                continue;
            const nulljsfx::ModuleDesc* d = f->find(back[v.scene].ids[v.slot].c_str());
            CHECK(d && strieq(d->sliders[v.value].name, v.name), "%s: scene value %s", pr.name, v.name);
            const float want = rack::plainToValue(d->sliders[v.value], rack::isLogSlider(d->id, uint32_t(v.value)), v.plain);
            CHECK(back[v.scene].vals[v.slot][1 + v.value] == want, "%s: scene %u %s", pr.name, unsigned(v.scene) + 1, v.name);
        }
        // Morph 0 plays scene 1, 100 the last one
        const rack::PresetSceneValue& v0 = pr.sceneValues[0];
        for (float morph : { 0.0f, 100.0f })
        {
            f->setParam(rack::kSceneMorph, morph);
            render(*f, in, out, 512);
            const uint32_t k = morph > 0.0f ? pr.numScenes - 1 : 0;
            const float want = back[k].vals[v0.slot][1 + v0.value];
            CHECK(std::fabs(f->effective(v0.slot, uint32_t(v0.value)) - want) < 1e-6f, "%s: morph %.0f", pr.name, morph);
        }
        std::printf("  %s: %u scenes, %u changed values, Morph 0 and 100 play the first and the last\n", pr.name,
                    pr.numScenes, pr.numSceneValues);
    }
}

// ---- threads ---------------------------------------------------------------------------------

static void testThreads()
{
    auto mods = allModules(false);
    std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
    e->setSampleRate(48000.0);
    std::atomic<bool> stop { false };
    std::thread audio([&] {
        std::vector<float> l(256, 0.1f), r(256, -0.1f), ol(256), orr(256);
        while (!stop.load())
            e->process(l.data(), r.data(), ol.data(), orr.data(), 256, {});
    });
    const char* ids[] = { "tilt", "delay", "" };
    for (int i = 0; i < 300; ++i)
    {
        e->setSlot(uint32_t(i % 8), ids[i % 3]);
        rack::Route r;
        r.source = i % rack::kNumSources;
        r.slot = i % 8;
        r.value = 0;
        r.depth = 0.25f;
        e->setRoutes(&r, 1);
    }
    stop = true;
    audio.join();
    std::printf("  300 module swaps while processing: ok\n");
}

// ---- state strings ---------------------------------------------------------------------------

static void testState()
{
    rack::Route r[4];
    r[0].source = rack::kSrcLfo1; r[0].slot = 1; r[0].value = 0; r[0].depth = -0.25f;
    r[1].source = rack::kSrcEnv; r[1].slot = 7; r[1].value = 24; r[1].depth = 1.0f;
    r[2].source = rack::kSrcMacro1 + 7; r[2].slot = 0; r[2].value = 3; r[2].depth = 0.5f;
    r[3].source = rack::kSrcSeq; r[3].slot = 2; r[3].value = 0; r[3].depth = 0.75f;
    const std::string s = rack::formatRoutes(r, 4);
    rack::Route back[rack::kMaxRoutes];
    const uint32_t n = rack::parseRoutes(s.c_str(), back);
    CHECK(n == 4 && rack::formatRoutes(back, n) == s, "routes round trip: %s", s.c_str());
    // a 2.1 routes string means the same
    CHECK(rack::parseRoutes("lfo1>2.1:-0.25;macro8>1.4:0.5", back) == 2 && back[0].source == rack::kSrcLfo1 &&
          back[1].source == rack::kSrcMacro1 + 7 && back[1].value == 3, "2.1 routes string");
    // the 2.1 parameters keep their indices and symbols; the new ones come after them
    {
        char nm[32], sy[32];
        CHECK(rack::kExtFirst == 254 && std::string(rack::paramInfo(253, nm, 32, sy, 32).symbol) == "s8_v25" &&
              std::string(rack::paramInfo(rack::kSeqStep1 + 15, nm, 32, sy, 32).symbol) == "seq_step16" &&
              std::string(rack::paramInfo(rack::laneParam(7), nm, 32, sy, 32).symbol) == "s8_lane" &&
              rack::kSlotLaneX1 == 286 && rack::kSlotSplit1 == 310 && rack::kRandRate == 333 && rack::kSceneMorph == 346 && rack::kMidiChannel == 348 && rack::kAdsrTrigger == 350 && rack::kCompare == 351 && rack::kNumParams == 352, "parameter layout");
        CHECK(std::string(rack::paramInfo(rack::laneXParam(7), nm, 32, sy, 32).symbol) == "s8_lanex" &&
              std::string(rack::paramInfo(rack::kLaneGain1, nm, 32, sy, 32).symbol) == "lanea_gain" &&
              std::string(rack::paramInfo(rack::kLaneSolo1 + 3, nm, 32, sy, 32).symbol) == "laned_solo" &&
              std::string(nm) == "Lane D Solo" &&
              std::string(rack::paramInfo(rack::splitParam(2), nm, 32, sy, 32).symbol) == "s3_split" &&
              std::string(rack::paramInfo(rack::kSplitFreq1 + 3, nm, 32, sy, 32).symbol) == "split_f4" &&
              rack::paramInfo(rack::kSplitFreq1 + 3, nm, 32, sy, 32).def == 6400.0f &&
              std::string(rack::paramInfo(rack::kBandBypass1 + 4, nm, 32, sy, 32).symbol) == "band5_bypass" &&
              std::string(rack::paramInfo(rack::kRandRate, nm, 32, sy, 32).symbol) == "rand_rate" &&
              std::string(rack::paramInfo(rack::kAdsrThreshold, nm, 32, sy, 32).symbol) == "adsr_threshold" &&
              rack::globalFromSymbol("follow_slot") == int(rack::kFollowSlot) &&
              rack::globalFromSymbol("midi_cc") == int(rack::kMidiCC) &&
              rack::globalFromSymbol("adsr_trigger") == int(rack::kAdsrTrigger) &&
              rack::sourceFromSymbol("note") == rack::kSrcNote && rack::sourceFromSymbol("cc") == rack::kSrcCC &&
              rack::kNumSources == 23 && rack::kModTargets[10] == rack::kSceneMorph, "4.0 parameter symbols");
        // 4.0 routes: to a modulator setting ("m.") and with a Remap curve ("~"); a straight route's text is as before
        rack::Route m[2];
        m[0].source = rack::kSrcRand; m[0].slot = rack::kModSlot; m[0].value = 0; m[0].depth = 0.5f;
        m[1].source = rack::kSrcPitch; m[1].slot = 2; m[1].value = 4; m[1].depth = -0.25f; m[1].curve = 0.75f;
        const std::string ms = rack::formatRoutes(m, 2);
        rack::Route mb[rack::kMaxRoutes];
        CHECK(ms == "rand>m.1:0.5000;pitch>3.5:-0.2500~0.7500" && rack::parseRoutes(ms.c_str(), mb) == 2 &&
              mb[0].slot == rack::kModSlot && mb[1].curve == 0.75f && rack::formatRoutes(mb, 2) == ms, "4.0 routes: %s", ms.c_str());
        CHECK(rack::parseRoutes("lfo1>m.12:0.5;lfo1>1.1:0.5~x;lfo1>1.1:0.5~", mb) == 0, "bad 4.0 routes accepted");
        CHECK(rack::globalFromSymbol("feedback") == int(rack::kFeedback) && rack::globalFromSymbol("seq_step3") == int(rack::kSeqStep1 + 2) &&
              rack::globalFromSymbol("env_gain") == int(rack::kEnvGain) && rack::globalFromSymbol("s1_lane") < 0 &&
              rack::globalFromSymbol("s1_lanex") < 0 && rack::globalFromSymbol("lanec_pan") == int(rack::kLanePan1 + 2) &&
              rack::globalFromSymbol("laned_solo") == int(rack::kLaneSolo1 + 3) && rack::globalFromSymbol("s2_split") < 0 &&
              rack::globalFromSymbol("split_bands") == int(rack::kSplitBands) &&
              rack::globalFromSymbol("band2_solo") == int(rack::kBandSolo1 + 1), "global symbols");
    }
    CHECK(rack::parseRoutes("bogus;lfo1>9.1:0.5;env>1.26:0.5;lfo2>1.1:x", back) == 0, "bad routes accepted");
    std::string ids[rack::kSlots] = { "tilt", "", "delay" };
    std::string ids2[rack::kSlots];
    rack::parseSlots(rack::formatSlots(ids).c_str(), ids2);
    bool same = true;
    for (uint32_t i = 0; i < rack::kSlots; ++i)
        same = same && ids[i] == ids2[i];
    CHECK(same, "slots round trip");
    std::printf("  routes \"%s\" and slots round-trip\n", s.c_str());

    // a reorder moves the module instances with their slot parameters
    auto mods = allModules(false);
    std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
    if (e->find("tilt") && e->find("delay"))
    {
        e->setSlots(ids);
        e->setParam(rack::valueParam(0, 0), 0.8f);
        e->setParam(rack::valueParam(2, 1), 0.6f);
        e->setParam(rack::laneParam(0), 1.0f);
        std::string swapped[rack::kSlots] = { "delay", "", "tilt" };
        e->setSlots(swapped);
        CHECK(e->param(rack::valueParam(2, 0)) == 0.8f && e->param(rack::valueParam(0, 1)) == 0.6f,
              "reorder lost the values");
        CHECK(e->param(rack::laneParam(2)) == 1.0f && e->param(rack::laneParam(0)) == 0.0f, "reorder lost the lane");
        // a new module resets its values to the defaults
        e->setSlot(2, "delay");
        CHECK(std::fabs(e->plainValue(2, 0, e->param(rack::valueParam(2, 0))) - 250.0f) < 0.5f, "new module not at defaults");
        std::printf("  reorder keeps values, a new module starts at its defaults\n");
    }
}

// ---- identity: with the new features off, bit for bit the 2.1 engine -------------------------

// renders with any engine (RackEngine or rack_v1::RackEngine); neutral() changes the new
// parameters in ways that must not change the sound (RackEngine only)
template <class Engine>
static void renderAny(Engine& e, const Stereo& in, Stereo& out, uint32_t block, bool playing)
{
    typename Engine::Time t;
    t.tempo = 120.0;
    t.playing = playing;
    t.valid = playing;
    const size_t n = in.l.size();
    out.l.assign(n, 0.0f);
    out.r.assign(n, 0.0f);
    for (size_t pos = 0; pos < n; pos += block)
    {
        const uint32_t k = uint32_t(std::min<size_t>(block, n - pos));
        e.setParam(rack::kMacro1, 100.0f * float(pos) / float(n));
        e.process(in.l.data() + pos, in.r.data() + pos, out.l.data() + pos, out.r.data() + pos, k, t);
        if (t.playing)
            t.beat += double(k) / e.sampleRate() * t.tempo / 60.0;
    }
}

static void neutral(RackEngine& e, const RackEngine::PresetState& st)
{
    e.setParam(rack::kLaneMix, 100.0f);    // no slot on lane B: Lane Mix does nothing
    e.setParam(rack::kFbFrom, 6.0f);       // feedback 0: the loop does nothing
    e.setParam(rack::kFbTo, 2.0f);
    e.setParam(rack::kSeqLength, 5.0f);    // no seq route: the sequencer moves nothing
    e.setParam(rack::kSeqSync, 0.0f);
    e.setParam(rack::kSeqRate, 13.0f);
    e.setParam(rack::kSeqGlide, 70.0f);
    e.setParam(rack::kSeqStep1 + 3, 0.9f);
    for (uint32_t s = 0; s < rack::kSlots; ++s)
        if (st.ids[s].empty())
        {
            e.setParam(rack::laneParam(s), 1.0f);  // lane B on an empty slot: no lane B
            e.setParam(rack::laneXParam(s), 2.0f); // lane D on an empty slot: no lane D
            e.setParam(rack::splitParam(s), 2.0f); // a split band on an empty slot: no split
        }
    // one lane: the lane levels do nothing
    e.setParam(rack::kLaneGain1, -6.0f);
    e.setParam(rack::kLanePan1 + 1, 50.0f);
    e.setParam(rack::kLaneMute1, 1.0f);
    e.setParam(rack::kLaneSolo1 + 2, 1.0f);
    // no slot on a split band: the split's settings do nothing
    e.setParam(rack::kSplitBands, 3.0f);
    e.setParam(rack::kSplitFreq1, 300.0f);
    e.setParam(rack::kBandSolo1 + 1, 1.0f);
    e.setParam(rack::kBandBypass1, 1.0f);
    // no route from them: the 4.0 modulators' settings do nothing
    e.setParam(rack::kRandRate, 7.0f);
    e.setParam(rack::kFollowSlot, 2.0f);
    e.setParam(rack::kPitchLow, 200.0f);
    e.setParam(rack::kAdsrThreshold, -50.0f);
    // no scene stored: Scenes on and Scene Morph do nothing
    e.setParam(rack::kSceneMorph, 70.0f);
    e.setParam(rack::kScenesOn, 1.0f);
}

static bool usesNewFeatures(const RackEngine::PresetState& st)
{
    if (st.params[rack::kFeedback] > 0.0f || st.params[rack::kScenesOn] >= 0.5f)
        return true;
    for (uint32_t s = 0; s < rack::kSlots; ++s)
        if (!st.ids[s].empty() && (st.params[rack::laneParam(s)] >= 0.5f || st.params[rack::laneXParam(s)] >= 0.5f ||
                                   st.params[rack::splitParam(s)] >= 0.5f))
            return true;
    for (uint32_t r = 0; r < st.numRoutes; ++r)
        if (st.routes[r].source >= rack_v1::kNumSources)
            return true;
    return false;
}

static void testIdentity()
{
    auto mods = allModules(false);
    uint32_t compared = 0, skipped = 0;
    size_t samples = 0;
    for (uint32_t p = 0; p < rack::kNumPresets; ++p)
    {
        const rack::Preset& pr = rack::kPresets[p];
        std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
        std::unique_ptr<RackEngine::PresetState> st(new RackEngine::PresetState());
        bool have = true;
        for (uint32_t s = 0; s < pr.numSlots; ++s)
            have = have && e->find(pr.slots[s].id);
        e->resolvePreset(pr, *st);
        if (!have || usesNewFeatures(*st))
        {
            ++skipped;
            continue;
        }
        size_t diffs = 0;
        // pass: 0 = 44.1 kHz, blocks of 512, playing; 1 = 96 kHz, 512, playing; 2 = 44.1 kHz,
        // 300, stopped; 3 = as 0 with the neutral changes
        for (int pass = 0; pass < 4; ++pass)
        {
            const double sr = pass == 1 ? 96000.0 : 44100.0;
            const uint32_t block = pass == 2 ? 300 : 512;
            std::unique_ptr<rack_v1::RackEngine> v1(new rack_v1::RackEngine(mods.data(), uint32_t(mods.size())));
            e.reset(new RackEngine(mods.data(), uint32_t(mods.size())));
            v1->setSampleRate(sr);
            e->setSampleRate(sr);
            v1->loadPreset(pr);
            e->loadPreset(pr);
            if (pass == 3)
                neutral(*e, *st);
            const Stereo in = testSignal(sr, 3.0);
            Stereo a, b;
            renderAny(*v1, in, a, block, pass != 2);
            renderAny(*e, in, b, block, pass != 2);
            for (size_t i = 0; i < in.l.size(); ++i)
                diffs += (a.l[i] != b.l[i]) + (a.r[i] != b.r[i]);
            samples += 2 * in.l.size();
            CHECK(e->latency() == v1->latency(), "%s: latency %u, 2.1 %u", pr.name, e->latency(), v1->latency());
        }
        CHECK(diffs == 0, "%s: %zu samples differ from the 2.1 engine", pr.name, diffs);
        ++compared;
    }
    std::printf("  %u presets bit-identical to the 2.1 engine (%zu samples, 4 passes each); %u skipped "
                "(they use the new features or modules not in this build)\n", compared, samples, skipped);
#ifdef RACK_FULL_BUILD
    CHECK(compared >= 52, "only %u presets compared", compared);
#endif
}

// ---- lanes -----------------------------------------------------------------------------------

static void testLanes()
{
    auto mods = allModules(true);
    const double sr = 48000.0;
    const size_t n = 4096;
    Stereo in, out;
    in.l.assign(n, 0.0f);
    in.r.assign(n, 0.0f);
    in.l[0] = 1.0f;
    in.r[0] = 0.5f;
    for (float mixB : { 0.0f, 50.0f, 100.0f })
    {
        std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
        e->setSampleRate(sr);
        std::string ids[rack::kSlots] = { "identity", "identity", "identity" };
        e->setSlots(ids);
        e->setParam(rack::valueParam(0, 0), 100.0f / 4000.0f); // lane A: 100 + 0 samples
        e->setParam(rack::valueParam(1, 0), 333.0f / 4000.0f); // lane B: 333 + 50 samples
        e->setParam(rack::valueParam(2, 0), 50.0f / 4000.0f);
        e->setParam(rack::laneParam(1), 1.0f);
        e->setParam(rack::laneParam(2), 1.0f);
        e->setParam(rack::kLaneMix, mixB);
        render(*e, in, out, 512);
        // both lanes line up at the longer lane's 383 samples: A's part (1 - m) plus B's m
        size_t bad = 0;
        for (size_t i = 0; i < n; ++i)
        {
            const float wantL = i == 383 ? 1.0f : 0.0f, wantR = i == 383 ? 0.5f : 0.0f;
            bad += std::fabs(out.l[i] - wantL) > 1e-6f || std::fabs(out.r[i] - wantR) > 1e-6f;
        }
        CHECK(e->latency() == 383, "lanes: latency %u, expected 383", e->latency());
        CHECK(bad == 0, "lanes, mix %.0f: %zu samples off the aligned impulse", mixB, bad);
        // lane B muted: only A's share is left
        e->setParam(rack::valueParam(1, 1), 1.0f);
        render(*e, in, out, 512);
        CHECK(std::fabs(out.l[383] - (1.0f - mixB / 100.0f)) < 1e-6f, "lanes, mix %.0f, B muted: %.4f", mixB, out.l[383]);
        std::printf("  lane A 100 smp, lane B 383 smp, Lane Mix %3.0f: aligned at 383, latency %u; B muted leaves %.2f\n",
                    mixB, e->latency(), out.l[383]);
    }
}

// lanes A, C and D (no B): equal shares, aligned; Mute, Solo, Gain and Pan of a lane
static void testLanes4()
{
    auto mods = allModules(true);
    const double sr = 48000.0;
    const size_t n = 4096;
    Stereo in, out;
    in.l.assign(n, 0.0f);
    in.r.assign(n, 0.0f);
    in.l[0] = 1.0f;
    in.r[0] = 0.5f;
    std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
    e->setSampleRate(sr);
    std::string ids[rack::kSlots] = { "identity", "identity", "identity" };
    e->setSlots(ids);
    e->setParam(rack::valueParam(0, 0), 100.0f / 4000.0f); // lane A: 100 samples
    e->setParam(rack::valueParam(1, 0), 200.0f / 4000.0f); // lane C: 200
    e->setParam(rack::valueParam(2, 0), 300.0f / 4000.0f); // lane D: 300
    e->setParam(rack::laneXParam(1), 1.0f);
    e->setParam(rack::laneXParam(2), 2.0f);
    e->setParam(rack::kLaneMix, 80.0f);                     // no lane B: Lane Mix does nothing
    auto at = [&](size_t i, float wl, float wr, const char* what) {
        render(*e, in, out, 512);
        size_t bad = 0;
        for (size_t k = 0; k < n; ++k)
            bad += std::fabs(out.l[k] - (k == i ? wl : 0.0f)) > 1e-6f || std::fabs(out.r[k] - (k == i ? wr : 0.0f)) > 1e-6f;
        CHECK(bad == 0 && e->latency() == 300, "lanes A/C/D, %s: %zu samples off (%.4f %.4f at %zu, latency %u)", what, bad,
              out.l[i], out.r[i], i, e->latency());
        std::printf("  lanes A/C/D, %-14s %.4f %.4f at %zu\n", what, out.l[i], out.r[i], i);
    };
    const float third = 1.0f / 3.0f;
    at(300, 3.0f * third, 1.5f * third, "equal shares");
    e->setParam(rack::kLaneMute1 + 2, 1.0f);
    at(300, 2.0f * third, 1.0f * third, "C muted");
    e->setParam(rack::kLaneSolo1 + 3, 1.0f);
    at(300, third, 0.5f * third, "D solo");
    e->setParam(rack::kLaneGain1 + 3, 6.0f);
    const float g = float(std::pow(10.0, 6.0 / 20.0));
    at(300, third * g, 0.5f * third * g, "D +6 dB");
    e->setParam(rack::kLanePan1 + 3, -100.0f);
    at(300, third * g, 0.0f, "D panned left");
    // back to lane A alone: the levels of A act only with a second lane
    e->setParam(rack::laneXParam(1), 0.0f);
    e->setParam(rack::laneXParam(2), 0.0f);
    e->setParam(rack::kLaneMute1, 1.0f);
    render(*e, in, out, 512);
    CHECK(std::fabs(out.l[600] - 1.0f) < 1e-6f && e->latency() == 600, "one lane: lane A's Mute acted (%.4f, latency %u)",
          out.l[600], e->latency());
}

// ---- feedback --------------------------------------------------------------------------------

static void testFeedback()
{
    auto mods = allModules(true);
    const double sr = 48000.0;
    {
        std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
        e->setSampleRate(sr);
        e->setSlot(1, "identity");
        e->setParam(rack::valueParam(1, 0), 200.0f / 4000.0f); // a 200-sample "delay"
        e->setParam(rack::kFeedback, 50.0f);
        e->setParam(rack::kFbFrom, 2.0f);
        e->setParam(rack::kFbTo, 2.0f);
        const size_t n = 8192;
        Stereo in, out;
        in.l.assign(n, 0.0f);
        in.r.assign(n, 0.0f);
        for (size_t i = 0; i < 64; ++i) // a short 1 kHz burst (the loop cuts DC and lows)
            in.l[i] = in.r[i] = 0.5f * float(std::sin(2.0 * M_PI * 1000.0 * double(i) / sr));
        render(*e, in, out, 512);
        // repeats every 200 + kChunk samples, each quieter
        double prev = 1e9;
        bool decays = true;
        for (int k = 0; k < 4; ++k)
        {
            double pk = 0.0;
            const size_t at = 200 + size_t(k) * (200 + RackEngine::kChunk);
            for (size_t i = at; i < at + 64; ++i)
                pk = std::max(pk, double(std::fabs(out.l[i])));
            CHECK(pk > 1e-3, "feedback: repeat %d missing (peak %.4f)", k, pk);
            decays = decays && pk < prev;
            prev = pk;
            std::printf("  repeat %d at %4zu samples: peak %.4f\n", k, at, pk);
        }
        CHECK(decays, "feedback: the repeats do not decay");
        // nothing between the repeats
        double gap = 0.0;
        for (size_t i = 300; i < 328; ++i)
            gap = std::max(gap, double(std::fabs(out.l[i])));
        CHECK(gap < 1e-6, "feedback: signal between the repeats (%.3g)", gap);
    }
    {
        // 95 % around a chain with gain stays bounded
        std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
        if (e->find("saturation") && e->find("delay"))
        {
            e->setSampleRate(sr);
            std::string ids[rack::kSlots] = { "delay", "saturation" };
            e->setSlots(ids);
            e->setParam(rack::valueParam(0, 2), 1.0f); // delay Mix 100
            e->setParam(rack::valueParam(1, 0), 1.0f); // Drive 100
            e->setParam(rack::kFeedback, 95.0f);
            e->setParam(rack::kFbFrom, 1.0f);
            e->setParam(rack::kFbTo, 2.0f);
            const Stereo in = testSignal(sr, 4.0);
            Stereo out;
            render(*e, in, out, 333);
            double pk = 0.0;
            bool finite = true;
            for (size_t i = 0; i < out.l.size(); ++i)
            {
                finite = finite && std::isfinite(out.l[i]) && std::isfinite(out.r[i]);
                pk = std::max(pk, double(std::max(std::fabs(out.l[i]), std::fabs(out.r[i]))));
            }
            CHECK(finite && pk < 4.0, "feedback 95%%: peak %.2f%s", pk, finite ? "" : ", not finite");
            std::printf("  feedback 95%% around delay + saturation (drive 100): peak %.2f\n", pk);
        }
    }
}

// The feedback loop and the envelope follower read the slot they name even when it is an empty
// slot on a lane with no module (found with pluginval at strictness 10, 2026-12-07): that lane's
// buffer must hold the lane's input (the rack input), never what an earlier block left there.
static void testFeedbackUnusedLane()
{
    auto mods = allModules(true);
    const double sr = 48000.0;
    std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
    e->setSampleRate(sr);
    // slot 1 on lane A, slot 2 on lane B, slot 3 on lane C: every lane gets loud audio
    std::string ids[rack::kSlots] = { "identity", "identity", "identity" };
    e->setSlots(ids);
    e->setParam(rack::laneParam(1), 1.0f);
    e->setParam(rack::laneXParam(2), 1.0f);
    const Stereo loud = testSignal(sr, 0.1);
    Stereo out;
    render(*e, loud, out, 256);
    // slot 2 empties, still set to lane B: lane B has no module now. The loop runs from slot 1
    // (lane A) to slot 2 (the empty slot on lane B); the input is silence from here on.
    e->setSlot(1, "");
    e->setParam(rack::kFeedback, 90.0f);
    e->setParam(rack::kFbFrom, 1.0f);
    e->setParam(rack::kFbTo, 2.0f);
    Stereo quiet, out2;
    quiet.l.assign(8192, 0.0f);
    quiet.r.assign(8192, 0.0f);
    render(*e, quiet, out2, 256);
    double pk = 0.0;
    bool finite = true;
    for (size_t i = 0; i < out2.l.size(); ++i)
    {
        finite = finite && std::isfinite(out2.l[i]) && std::isfinite(out2.r[i]);
        pk = std::max(pk, double(std::max(std::fabs(out2.l[i]), std::fabs(out2.r[i]))));
    }
    CHECK(finite && pk < 1e-6, "feedback from an empty slot on an unused lane: peak %.3g%s on silence", pk,
          finite ? "" : ", not finite");
    std::printf("  feedback to an empty slot on a lane with no module, silent input: peak %.3g\n", pk);
}

// ---- step sequencer --------------------------------------------------------------------------

static void testSequencer()
{
    auto mods = allModules(true);
    const double sr = 48000.0;
    std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
    e->setSampleRate(sr);
    e->setSlot(0, "identity");
    e->setParam(rack::valueParam(0, 0), 0.0f);
    rack::Route r;
    r.source = rack::kSrcSeq;
    r.slot = 0;
    r.value = 0;
    r.depth = 1.0f;
    e->setRoutes(&r, 1);
    const float pattern[4] = { 0.0f, 1.0f, 0.25f, 0.75f };
    for (int k = 0; k < 4; ++k)
        e->setParam(rack::kSeqStep1 + uint32_t(k), pattern[k]);
    e->setParam(rack::kSeqLength, 4.0f);
    std::vector<float> l(RackEngine::kChunk, 0.0f), r2(RackEngine::kChunk, 0.0f), ol(RackEngine::kChunk), orr(RackEngine::kChunk);

    // free at 37.5 steps/s = one step per 10 chunks of 128 samples at 48 kHz: the values in order
    e->setParam(rack::kSeqSync, 0.0f);
    e->setParam(rack::kSeqRate, 37.5f);
    int k0 = -1, changes = 0;
    bool valuesOk = true;
    for (int c = 0; c < 2000; ++c)
    {
        e->process(l.data(), r2.data(), ol.data(), orr.data(), RackEngine::kChunk, {});
        const int k = e->seqStep();
        valuesOk = valuesOk && k < 4 && std::fabs(e->sourceValue(rack::kSrcSeq) - pattern[k]) < 1e-6f &&
                   std::fabs(e->effective(0, 0) - pattern[k]) < 1e-6f;
        if (k != k0)
        {
            CHECK(k0 < 0 || k == (k0 + 1) % 4, "sequencer: step %d after %d", k, k0);
            k0 = k;
            ++changes;
        }
    }
    // 2000 chunks = 5.33 s at 37.5 steps/s: 200 steps
    CHECK(valuesOk, "sequencer: the source is not the current step's value");
    CHECK(changes >= 195 && changes <= 205, "sequencer: %d steps in 5.33 s at 37.5 steps/s", changes);
    std::printf("  free 37.5 steps/s, 4 steps: %d steps in 5.33 s, values follow the pattern\n", changes);

    // synced 1/16 at 120 bpm, playing: the step is the host's beat position
    e->setParam(rack::kSeqSync, 7.0f); // 1/16 = 0.25 beat a step
    bool syncOk = true;
    for (double beat : { 0.0, 0.26, 0.5, 0.8, 1.0, 3.9, 17.3 })
    {
        RackEngine::Time t;
        t.tempo = 120.0;
        t.playing = t.valid = true;
        t.beat = beat;
        e->process(l.data(), r2.data(), ol.data(), orr.data(), RackEngine::kChunk, t);
        const int want = int(std::floor(beat / 0.25)) % 4;
        syncOk = syncOk && e->seqStep() == want;
    }
    CHECK(syncOk, "sequencer: synced steps do not follow the beat");
    std::printf("  synced 1/16: the step follows the host beat: %s\n", syncOk ? "yes" : "NO");

    // glide 100 %: values between the steps appear
    e->setParam(rack::kSeqSync, 0.0f);
    e->setParam(rack::kSeqRate, 4.0f);
    e->setParam(rack::kSeqGlide, 100.0f);
    int between = 0;
    for (int c = 0; c < 400; ++c)
    {
        e->process(l.data(), r2.data(), ol.data(), orr.data(), RackEngine::kChunk, {});
        const float v = e->sourceValue(rack::kSrcSeq);
        bool onStep = false;
        for (float p : pattern)
            onStep = onStep || std::fabs(v - p) < 1e-4f;
        between += !onStep;
    }
    CHECK(between > 200, "sequencer: glide 100%% gave only %d in-between values of 400", between);
    std::printf("  glide 100%%: %d of 400 chunks between steps\n", between);
}

// ---- keyed modules ---------------------------------------------------------------------------

static void testKeyed()
{
    auto mods = allModules(true);
    std::unique_ptr<RackEngine> probe(new RackEngine(mods.data(), uint32_t(mods.size())));
    if (!probe->find("sidechain_ducker"))
    {
        std::printf("  sidechain_ducker not in this build, skipped\n");
        return;
    }
    // after a 333-sample delay, Key = SIDE (the rack input, delayed by the 333 samples before
    // it) must duck exactly like Key = MAIN (the module's own input)
    const double sr = 44100.0;
    const Stereo in = testSignal(sr, 2.0);
    Stereo out[2];
    for (int k = 0; k < 2; ++k)
    {
        std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
        e->setSampleRate(sr);
        std::string ids[rack::kSlots] = { "identity", "sidechain_ducker" };
        e->setSlots(ids);
        e->setParam(rack::valueParam(0, 0), 333.0f / 4000.0f);
        e->setParam(rack::valueParam(1, 5), k ? 1.0f : 0.0f); // Key: SIDE, MAIN
        e->setParam(rack::valueParam(1, 0), 0.6f);            // Threshold -24 dB
        render(*e, in, out[k], 512);
    }
    size_t diffs = 0;
    double moved = 0.0;
    for (size_t i = 0; i < in.l.size(); ++i)
    {
        diffs += (out[0].l[i] != out[1].l[i]) + (out[0].r[i] != out[1].r[i]);
        if (i >= 333)
            moved = std::max(moved, double(std::fabs(out[0].l[i] - in.l[i - 333])));
    }
    CHECK(diffs == 0, "keyed: Key SIDE after 333 samples of latency differs from Key MAIN in %zu samples", diffs);
    CHECK(moved > 1e-3, "keyed: the ducker did not duck");
    std::printf("  sidechain_ducker after 333 samples: key = rack input, aligned (%s), ducked by up to %.3f\n",
                diffs ? "NO" : "bit-exact", moved);
}

// ---- Compare (2026-12-08): the input at the chain's loudness ---------------------------------

static double integratedLufs(const Stereo& s, double sr, size_t from)
{
    std::unique_ptr<nullloud::LoudnessMeter> m(new nullloud::LoudnessMeter());
    std::unique_ptr<nullloud::View> v(new nullloud::View());
    m->setView(v.get());
    m->setSampleRate(sr);
    std::vector<float> ol(512), orr(512);
    for (size_t p = from; p < s.l.size(); p += 512)
    {
        const uint32_t k = uint32_t(std::min<size_t>(512, s.l.size() - p));
        m->process(s.l.data() + p, s.r.data() + p, ol.data(), orr.data(), k, false);
    }
    return v->integrated.load();
}

static void testCompare()
{
    using namespace rack;
    const double sr = 48000.0;
    const Stereo in = testSignal(sr, 12.0);
    const std::vector<const nulljsfx::ModuleDesc*> mods = allModules(false);
    const Preset* pr = nullptr;
    for (uint32_t p = 0; p < kNumPresets; ++p)
        if (std::strcmp(kPresets[p].name, "Master -14 LUFS") == 0)
            pr = &kPresets[p];
    CHECK(pr != nullptr, "compare: preset Master -14 LUFS");
    if (!pr)
        return;
    auto make = [&]() {
        std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
        e->setSampleRate(sr);
        e->loadPreset(*pr);
        return e;
    };
    Stereo off, on, toggled, dry;
    std::unique_ptr<RackEngine> a = make(), b = make(), c = make();
    render(*a, in, off, 256);
    b->setParam(kCompare, 1.0f);
    render(*b, in, on, 256);
    static size_t sHalf;
    sHalf = in.l.size() / 3;
    c->setParam(kCompare, 1.0f);
    render(*c, in, toggled, 256, {}, [](RackEngine& e, size_t pos, size_t) {
        if (pos >= sHalf)
            e.setParam(kCompare, 0.0f);
    });
    const size_t from = size_t(sr * 6.0);
    const double lOff = integratedLufs(off, sr, from), lOn = integratedLufs(on, sr, from);
    const double lIn = integratedLufs(in, sr, from);
    std::printf("  compare: input %.2f LUFS, chain %.2f, compare %.2f\n", lIn, lOff, lOn);
    CHECK(std::fabs(lOn - lOff) < 1.0, "compare: the input at the chain's loudness (%.2f vs %.2f LUFS)", lOn, lOff);
    CHECK(std::fabs(lOff - lIn) > 2.0, "compare: the chain changes the loudness (%.2f vs %.2f)", lOff, lIn);
    // on, it is the input (delayed by the chain's latency) times one gain
    const uint32_t lat = b->latency();
    double num = 0.0, den = 0.0, err = 0.0;
    for (size_t i = from; i < in.l.size(); ++i)
    {
        num += double(on.l[i]) * double(in.l[i - lat]);
        den += double(in.l[i - lat]) * double(in.l[i - lat]);
    }
    const double g = den > 0.0 ? num / den : 0.0;
    for (size_t i = from; i < in.l.size(); ++i)
        err = std::max(err, std::fabs(double(on.l[i]) - g * double(in.l[i - lat])));
    CHECK(err < 0.02, "compare: the delayed input times a gain (error %g)", err);
    // off again, the chain bit for bit once the 20 ms fade is over
    bool same = true;
    for (size_t i = sHalf + size_t(sr * 0.5); i < in.l.size(); ++i)
        same = same && toggled.l[i] == off.l[i] && toggled.r[i] == off.r[i];
    CHECK(same, "compare: off again, the chain bit for bit");
    // Reference: the sidechain song at the chain's loudness (a quieter, different signal)
    {
        Stereo ref;
        ref.l.resize(in.l.size());
        ref.r.resize(in.l.size());
        for (size_t i = 0; i < in.l.size(); ++i)
        {
            ref.l[i] = 0.1f * float(std::sin(2.0 * M_PI * 330.0 * double(i) / sr));
            ref.r[i] = 0.1f * float(std::sin(2.0 * M_PI * 440.0 * double(i) / sr));
        }
        std::unique_ptr<RackEngine> r = make();
        r->setParam(kCompare, 2.0f);
        Stereo outR;
        outR.l.assign(in.l.size(), 0.0f);
        outR.r.assign(in.l.size(), 0.0f);
        RackEngine::Time t;
        for (size_t pos = 0; pos < in.l.size(); pos += 512)
        {
            const uint32_t k = uint32_t(std::min<size_t>(512, in.l.size() - pos));
            r->setReference(ref.l.data() + pos, ref.r.data() + pos);
            r->process(in.l.data() + pos, in.r.data() + pos, outR.l.data() + pos, outR.r.data() + pos, k, t);
        }
        const double lRef = integratedLufs(ref, sr, from), lOut = integratedLufs(outR, sr, from);
        std::printf("  reference: song %.2f LUFS, played at %.2f (chain %.2f)\n", lRef, lOut, lOff);
        CHECK(std::fabs(lOut - lOff) < 1.0, "reference: at the chain's loudness (%.2f vs %.2f LUFS)", lOut, lOff);
        double rn = 0.0, rd = 0.0, e2 = 0.0;
        for (size_t i = from; i < in.l.size(); ++i)
        {
            rn += double(outR.l[i]) * double(ref.l[i]);
            rd += double(ref.l[i]) * double(ref.l[i]);
        }
        const double g2 = rd > 0.0 ? rn / rd : 0.0;
        for (size_t i = from; i < in.l.size(); ++i)
            e2 = std::max(e2, std::fabs(double(outR.l[i]) - g2 * double(ref.l[i])));
        CHECK(e2 < 0.02, "reference: the song itself, not delayed, times a gain (error %g)", e2);
    }
    (void)dry;
}

// ---- macro names (2026-12-25, P11) ----------------------------------------------------------

static uint32_t gSweepMask = 0; // the macros testMacroNames sweeps together

static double rmsOf(const Stereo& s)
{
    double sum = 0.0;
    for (size_t i = 0; i < s.l.size(); ++i)
        sum += double(s.l[i]) * s.l[i] + double(s.r[i]) * s.r[i];
    return std::sqrt(sum / double(2 * s.l.size() + 1));
}

// Preset.macroNames: the split, every named macro moves the sound on its own, and all of them at
// once from 0 to 100% stay finite and in range
static void testMacroNames()
{
    std::printf("macro names\n");
    rack::Preset t {};
    t.macroNames = "Warmth||Space";
    CHECK(rack::presetMacroName(t, 0) == "Warmth" && rack::presetMacroName(t, 1).empty() &&
              rack::presetMacroName(t, 2) == "Space" && rack::presetMacroName(t, 3).empty() &&
              rack::presetMacroName(t, 7).empty(), "presetMacroName splits \"Warmth||Space\" wrong");
    t.macroNames = nullptr;
    CHECK(rack::presetMacroName(t, 0).empty(), "presetMacroName without names");
    auto mods = allModules(false);
    uint32_t named = 0;
    for (uint32_t p = 0; p < rack::kNumPresets; ++p)
    {
        const rack::Preset& pr = rack::kPresets[p];
        if (!pr.macroNames)
            continue;
        std::unique_ptr<RackEngine> e(new RackEngine(mods.data(), uint32_t(mods.size())));
        bool have = true;
        for (uint32_t s = 0; s < pr.numSlots; ++s)
            have = have && e->find(pr.slots[s].id);
        if (!have)
            continue; // testPresets says which modules this build lacks
        ++named;
        const double sr = 48000.0;
        e->setSampleRate(sr);
        const Stereo in = testSignal(sr, 1.5);
        uint32_t mask = 0;
        std::string line;
        for (uint32_t m = 0; m < 8; ++m)
        {
            const std::string n = rack::presetMacroName(pr, m);
            if (n.empty())
                continue;
            mask |= 1u << m;
            line += (line.empty() ? "" : ", ") + n;
            bool routed = false;
            for (uint32_t r = 0; r < pr.numRoutes; ++r)
                routed = routed || rack::sourceFromSymbol(pr.routes[r].source) == int(rack::kSrcMacro1 + m);
            CHECK(routed, "%s: macro %u (%s) has no route", pr.name, m + 1, n.c_str());
            // the macro on its own, at 0 and at 100%: the sound moves
            Stereo out[2];
            for (int k = 0; k < 2; ++k)
            {
                CHECK(e->loadPreset(pr), "%s: does not load", pr.name);
                e->setParam(rack::kMacro1 + m, k ? 100.0f : 0.0f);
                render(*e, in, out[k], 512);
            }
            Stereo diff;
            diff.l.resize(out[0].l.size());
            diff.r.resize(out[0].r.size());
            for (size_t i = 0; i < diff.l.size(); ++i)
            {
                diff.l[i] = out[1].l[i] - out[0].l[i];
                diff.r[i] = out[1].r[i] - out[0].r[i];
            }
            CHECK(rmsOf(diff) > 1e-3 * std::max(rmsOf(out[0]), 1e-3), "%s: macro %u (%s) from 0 to 100%% changes nothing",
                  pr.name, m + 1, n.c_str());
        }
        // all named macros together, 0 to 100% over the render
        CHECK(e->loadPreset(pr), "%s: does not load", pr.name);
        gSweepMask = mask;
        Stereo out;
        RackEngine::Time tm;
        tm.tempo = 120.0;
        tm.playing = true;
        tm.valid = true;
        render(*e, in, out, 512, tm, [](RackEngine& en, size_t pos, size_t n) {
            for (uint32_t m = 0; m < 8; ++m)
                if (gSweepMask & (1u << m))
                    en.setParam(rack::kMacro1 + m, 100.0f * float(pos) / float(n));
        });
        double peak = 0.0;
        bool finite = true;
        for (size_t i = 0; i < out.l.size(); ++i)
        {
            finite = finite && std::isfinite(out.l[i]) && std::isfinite(out.r[i]);
            peak = std::max(peak, double(std::max(std::fabs(out.l[i]), std::fabs(out.r[i]))));
        }
        CHECK(finite && peak < 4.0 && rmsOf(out) > 1e-3, "%s: all macros swept: finite %d, peak %.2f, rms %.2g", pr.name,
              int(finite), peak, rmsOf(out));
        std::printf("  %-26s %s  (all swept: peak %.2f)\n", pr.name, line.c_str(), peak);
    }
#ifdef RACK_FULL_BUILD
    CHECK(named >= 21, "only %u presets name their macros", named);
#endif
}

int main()
{
    std::printf("Rack engine test, %u modules in this build\n", nullrack::kNumModules);
    testState();
    std::printf("exact\n");
    testExact("tilt", { { 0, 0.8f } });
    testExact("delay", { { 0, 0.2f }, { 1, 0.5f }, { 2, 1.0f }, { 5, 1.0f }, { 7, 0.6f }, { 8, 0.4f } });
    testExact("sidechain_ducker", { { 0, 0.7f }, { 1, 0.2f }, { 6, 0.3f } });
    testExact("convolution", { { 0, 0.25f }, { 1, 0.5f }, { 2, 0.1f } });
    std::printf("identity\n");
    testIdentity();
    std::printf("lanes\n");
    testLanes();
    testLanes4();
    std::printf("feedback\n");
    testFeedback();
    testFeedbackUnusedLane();
    std::printf("sequencer\n");
    testSequencer();
    std::printf("keyed\n");
    testKeyed();
    std::printf("bands\n");
    testBands();
    testSplitBands();
    std::printf("channels\n");
    testChannels();
    std::printf("modulation\n");
    testModulation();
    std::printf("modulators\n");
    testModulators();
    std::printf("scenes\n");
    testScenes();
    std::printf("midi\n");
    testMidi();
    std::printf("module data\n");
    testModuleData();
    testRoomToneData();
    std::printf("threads\n");
    testThreads();
    std::printf("compare\n");
    testCompare();
    testPresets();
    testMacroNames();
    std::printf("%s (%d failure%s)\n", gFailures ? "FAIL" : "PASS", gFailures, gFailures == 1 ? "" : "s");
    return gFailures ? 1 : 0;
}
