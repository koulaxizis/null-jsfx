/*
 * NULL JSFX - Rack (VST3/CLAP), interface
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * 960 x 680 design units, resizable. Header; top bar (preset, meters, crossovers, input, output,
 * mix); the chain (8 slots) on the left, with the feedback loop's range drawn beside it; the
 * selected module's controls (built from its SliderInfo: knobs for numbers, selectors for enums,
 * rows of 6, pages past 3 rows; lane, band, channel and mix in its header) or the modulation
 * routes on the right; macros, LFO 1, LFO 2 and the envelope along the bottom, then the step
 * sequencer (16 bars to draw on) and the lanes and feedback loop below them.
 * The module chooser and the preset list open over the window.
 *
 * Slots, routes and the preset name are plugin state (setState); everything else is a
 * parameter. The interface reads the engine directly (direct access) for module names, the
 * modulated values, the sources and the meters.
 */

#include "NullUI.hpp"
#include "RackPlugin.hpp"

#include <chrono>
#include <string>
#include <vector>

START_NAMESPACE_DISTRHO

using namespace rack;

namespace {

constexpr uint32_t kSelFill = 0x2d2b28; // selected tab / row (as NullKnobsUI's tabs)

// what a click area does
enum HitKind {
    kHitNone = 0,
    kHitKnob,        // a: parameter
    kHitSelect,      // a: parameter (left half steps down, right half up)
    kHitSlot,        // a: slot (select, drag to reorder)
    kHitSlotOn,      // a: slot
    kHitSlotUp,      // a: slot
    kHitSlotDown,    // a: slot
    kHitAddModule,   // a: slot (opens the chooser)
    kHitPick,        // a: module index, -1 = remove
    kHitPickClose,
    kHitPresetPrev,
    kHitPresetNext,
    kHitPresetOpen,
    kHitPresetPick,  // a: preset index
    kHitTab,         // a: page
    kHitModView,     // toggles the routes view
    kHitRouteAdd,
    kHitRouteSource, // a: route
    kHitRouteSlot,   // a: route
    kHitRouteValue,  // a: route
    kHitRouteDepth,  // a: route
    kHitRouteDelete, // a: route
    kHitModuleView,  // back to the module
    kHitPopupBack,   // the panel of a popup (swallows clicks)
    kHitSeqBars,     // the step sequencer's bars (click / drag to draw)
    kHitLane,        // a: slot (left half steps down, right half up: A, B, C, D)
    kHitLanesOpen,   // opens the lane levels
    kHitToggle,      // a: parameter (0 / 1)
    kHitBand,        // a: slot (left half steps down, right half up: Full, Low, Mid, High, 1..N)
    kHitBandsOpen,   // opens the split bands
    kHitRouteCurve,  // a: route (Remap: left half bends down, right half up)
    kHitModsOpen,    // opens the 4.0 modulators
    kHitScenesOpen,  // opens the scenes
    kHitSceneStore,  // a: scene
    kHitSceneRecall, // a: scene
    kHitSceneClear,  // a: scene
    kHitLufsTarget,  // the loudness target (left half steps down, right half up; 2026-12-05)
    kHitLufsReset,   // starts the integrated loudness, LRA and true peak again
    kHitAssist,      // the Master Assistant: listens, then sets the Maximizer's Input Gain (2026-12-08)
    kHitCompare,     // Compare: the input at the chain's loudness (parameter kCompare = Input)
    kHitReference,   // Compare: the reference song on the sidechain at the chain's loudness (= Reference)
};

struct Hit {
    float x, y, w, h;
    int kind, a;
    bool contains(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

} // namespace

class UIRack : public NullUI
{
public:
    UIRack()
        : NullUI(960, 680)
    {
        fHits.reserve(512);
        for (uint32_t i = 0; i < kNumParams; ++i)
        {
            char n[32], s[32];
            fParam[i] = paramInfo(i, n, sizeof(n), s, sizeof(s)).def;
        }
        syncFromPlugin(true);
    }

protected:
    // ---- plugin access -----------------------------------------------------------------------

    RackPluginBase* plugin() const { return static_cast<RackPluginBase*>(getPluginInstancePointer()); }
    RackEngine* engine() const
    {
        RackPluginBase* p = plugin();
        return p ? &p->engine() : nullptr;
    }

    const nulljsfx::ModuleDesc* slotDesc(uint32_t s) const
    {
        RackEngine* e = engine();
        return e && s < kSlots ? e->find(fIds[s].c_str()) : nullptr;
    }

    void syncFromPlugin(bool force)
    {
        RackPluginBase* p = plugin();
        if (!p)
            return;
        RackEngine& e = p->engine();
        if (force || p->stateVersion() != fSeenVersion)
        {
            fSeenVersion = p->stateVersion();
            for (uint32_t i = 0; i < kSlots; ++i)
                fIds[i] = e.slotId(i);
            fNumRoutes = e.routes(fRoutes);
            e.scenes(fScenes);
            fPresetName = e.presetName();
        }
        const uint32_t now = fFrame;
        for (uint32_t i = 0; i < kNumParams; ++i)
            if (force || now - fEditFrame[i] > 20)
                fParam[i] = e.param(i);
    }

    void parameterChanged(uint32_t index, float v) override
    {
        if (index < kNumParams)
        {
            fParam[index] = v;
            repaint();
        }
    }

    void programLoaded(uint32_t) override
    {
        syncFromPlugin(true);
        repaint();
    }

    void stateChanged(const char*, const char*) override { repaint(); }

    void uiIdle() override
    {
        ++fFrame;
        syncFromPlugin(false);
        assistIdle();
        repaint();
    }

    // ---- parameter info, mapping and text ----------------------------------------------------

    bool isSlotValue(uint32_t p, uint32_t* slot = nullptr, uint32_t* v = nullptr) const
    {
        if (p < kNumGlobals || p >= kExtFirst)
            return false;
        const uint32_t k = p - kNumGlobals;
        if (k % kSlotParams < kSlotValue1)
            return false;
        if (slot)
            *slot = k / kSlotParams;
        if (v)
            *v = k % kSlotParams - kSlotValue1;
        return true;
    }

    // the slider behind a parameter: the module's for slot values, else the parameter's own
    SliderInfo info(uint32_t p, bool& log) const
    {
        uint32_t s, v;
        if (isSlotValue(p, &s, &v))
        {
            const nulljsfx::ModuleDesc* d = slotDesc(s);
            if (d && v < d->numSliders)
            {
                log = isLogSlider(d->id, v);
                return d->sliders[v];
            }
            log = false;
            return SliderInfo { "", "", 0.0f, 1.0f, 0.0f, "" };
        }
        char n[32], sy[32];
        return paramInfo(p, n, sizeof(n), sy, sizeof(sy), &log);
    }

    // knob position 0..1 for the current value, and the value for a knob position
    float knobPos(uint32_t p) const
    {
        if (isSlotValue(p))
            return fParam[p];
        bool log;
        const SliderInfo in = info(p, log);
        return plainToValue(in, log, fParam[p]);
    }
    float fromKnobPos(uint32_t p, float t) const
    {
        bool log;
        const SliderInfo in = info(p, log);
        if (isSlotValue(p))
            return plainToValue(in, log, valueToPlain(in, log, t));
        return valueToPlain(in, log, t);
    }
    float plainOf(uint32_t p) const
    {
        if (!isSlotValue(p))
            return fParam[p];
        bool log;
        const SliderInfo in = info(p, log);
        return valueToPlain(in, log, fParam[p]);
    }
    float defaultOf(uint32_t p) const
    {
        bool log;
        const SliderInfo in = info(p, log);
        return isSlotValue(p) ? plainToValue(in, log, in.def) : in.def;
    }
    bool bipolar(uint32_t p) const
    {
        bool log;
        const SliderInfo in = info(p, log);
        return in.min < 0.0f && in.max > 0.0f && std::fabs(in.min + in.max) < 1e-3f;
    }

    static void formatPlain(const SliderInfo& in, float v, char* buf, size_t n)
    {
        if (in.options)
        {
            const int k = std::max(0, std::min(int(in.max - in.min + 0.5f), int(std::lround(v - in.min))));
            std::snprintf(buf, n, "%s", in.options[k]);
            return;
        }
        const char* unit = in.unit ? in.unit : "";
        double x = v;
        if (std::strcmp(unit, "Hz") == 0 && std::fabs(x) >= 1000.0)
        {
            x /= 1000.0;
            unit = "kHz";
            std::snprintf(buf, n, std::fabs(x) >= 10.0 ? "%.1f kHz" : "%.2f kHz", x);
            return;
        }
        if (std::strcmp(unit, "ms") == 0 && std::fabs(x) >= 1000.0)
        {
            std::snprintf(buf, n, "%.2f s", x / 1000.0);
            return;
        }
        const char* sep = (unit[0] && std::strcmp(unit, "%") != 0) ? " " : "";
        const bool plus = in.min < 0.0f && x > 0.0;
        int dec = 0;
        const float range = in.max - in.min;
        if (in.step > 0.0f && in.step < 1.0f)
            dec = in.step < 0.0999f ? 2 : 1;
        else if (in.step <= 0.0f)
        {
            // continuous: whole numbers for 0..100-like amounts, else by size
            if (range >= 100.0f && (!in.unit[0] || std::strcmp(in.unit, "%") == 0))
                dec = 0;
            else if (range <= 2.0f || std::fabs(x) < 1.0)
                dec = 2;
            else if (std::fabs(x) < 10.0)
                dec = 1;
        }
        if (dec == 0 && in.step <= 0.0f)
            x = std::round(x);
        if (std::fabs(x) < 0.5 * std::pow(10.0, -dec))
            x = 0.0;
        std::snprintf(buf, n, plus ? "+%.*f%s%s" : "%.*f%s%s", dec, x, sep, unit);
    }

    void formatParam(uint32_t p, char* buf, size_t n) const
    {
        bool log;
        const SliderInfo in = info(p, log);
        formatPlain(in, plainOf(p), buf, n);
    }

    static void upper(const char* in, char* out, size_t n)
    {
        size_t i = 0;
        for (; in[i] && i + 1 < n; ++i)
            out[i] = char(std::toupper((unsigned char)in[i]));
        out[i] = '\0';
    }

    // the label of macro m (0..7): the name the loaded preset gives it (P11, Preset.macroNames),
    // also with the preset edited (" *"), else "MACRO <m + 1>"
    void macroLabel(int m, char* out, size_t n) const
    {
        const int p = presetIndex();
        const std::string name = p >= 0 ? presetMacroName(kPresets[p], uint32_t(m)) : std::string();
        if (name.empty())
            std::snprintf(out, n, "MACRO %d", m + 1);
        else
            upper(name.c_str(), out, n);
    }

    // ---- parameter edits ---------------------------------------------------------------------

    void setParam(uint32_t p, float v)
    {
        if (p >= kNumParams)
            return;
        fEditFrame[p] = fFrame;
        if (v == fParam[p])
            return;
        fParam[p] = v;
        setParameterValue(p, v);
        repaint();
    }

    void setParamGesture(uint32_t p, float v)
    {
        editParameter(p, true);
        setParam(p, v);
        editParameter(p, false);
    }

    void stepParam(uint32_t p, int dir, bool wrap)
    {
        bool log;
        const SliderInfo in = info(p, log);
        if (in.options || in.step >= 1.0f)
        {
            float plain = std::round(plainOf(p)) + float(dir) * (in.step >= 1.0f ? in.step : 1.0f);
            if (wrap && plain > in.max + 0.01f)
                plain = in.min;
            else if (wrap && plain < in.min - 0.01f)
                plain = in.max;
            plain = clampf(plain, in.min, in.max);
            if (!in.options && log)
            {
                // integer log sliders: 1% of the knob per step
                setParamGesture(p, fromKnobPos(p, clampf(knobPos(p) + float(dir) * 0.01f, 0.0f, 1.0f)));
                return;
            }
            setParamGesture(p, isSlotValue(p) ? plainToValue(in, log, plain) : plain);
            return;
        }
        setParamGesture(p, fromKnobPos(p, clampf(knobPos(p) + float(dir) * 0.01f, 0.0f, 1.0f)));
    }

    // ---- state edits -------------------------------------------------------------------------

    void sendSlots()
    {
        setState("slots", formatSlots(fIds).c_str());
    }

    void sendRoutes()
    {
        setState("routes", formatRoutes(fRoutes, fNumRoutes).c_str());
    }

    // ---- scenes (4.0) --------------------------------------------------------------------------

    void sendScenes()
    {
        setState("scenes", formatScenes(fScenes).c_str());
    }

    // scene k := the slots, their Mix and values and the macros as they are now
    void storeScene(uint32_t k)
    {
        Scene& sc = fScenes[k];
        sc.used = true;
        for (uint32_t i = 0; i < kSlots; ++i)
        {
            sc.ids[i] = fIds[i];
            sc.vals[i][0] = fParam[slotParam(i, kSlotMix)];
            for (uint32_t v = 0; v < kValues; ++v)
                sc.vals[i][1 + v] = fParam[valueParam(i, v)];
        }
        for (uint32_t m = 0; m < 8; ++m)
            sc.macros[m] = fParam[kMacro1 + m];
        sendScenes();
        markEdited();
    }

    // the parameters := scene k (the slots that hold the scene's module, and the macros)
    void recallScene(uint32_t k)
    {
        const Scene& sc = fScenes[k];
        if (!sc.used)
            return;
        for (uint32_t i = 0; i < kSlots; ++i)
        {
            if (fIds[i].empty() || sc.ids[i] != fIds[i])
                continue;
            setParamGesture(slotParam(i, kSlotMix), sc.vals[i][0]);
            for (uint32_t v = 0; v < kValues; ++v)
                setParamGesture(valueParam(i, v), sc.vals[i][1 + v]);
        }
        for (uint32_t m = 0; m < 8; ++m)
            setParamGesture(kMacro1 + m, sc.macros[m]);
        markEdited();
    }

    void clearScene(uint32_t k)
    {
        fScenes[k] = Scene();
        sendScenes();
        markEdited();
    }

    void markEdited()
    {
        if (fPresetName.empty() || fPresetName.back() != '*')
        {
            fPresetName += fPresetName.empty() ? "" : " *";
            setState("preset", fPresetName.c_str());
        }
    }

    void setModule(uint32_t s, const char* id)
    {
        if (s >= kSlots || fIds[s] == id)
            return;
        fIds[s] = id;
        sendSlots();
        // the plugin reset the slot's values to the module's defaults: tell the host
        const nulljsfx::ModuleDesc* d = slotDesc(s);
        for (uint32_t v = 0; v < kValues; ++v)
        {
            const float def = d && v < d->numSliders ? plainToValue(d->sliders[v], isLogSlider(d->id, v), d->sliders[v].def) : 0.0f;
            fParam[valueParam(s, v)] = -1.0f;
            setParamGesture(valueParam(s, v), def);
        }
        // routes to the old module's values no longer mean anything
        uint32_t n = 0;
        for (uint32_t i = 0; i < fNumRoutes; ++i)
            if (fRoutes[i].slot != int(s))
                fRoutes[n++] = fRoutes[i];
        if (n != fNumRoutes)
        {
            fNumRoutes = n;
            sendRoutes();
        }
        markEdited();
    }

    // moves slot a to position b (the others shift)
    void moveSlot(uint32_t a, uint32_t b)
    {
        if (a >= kSlots || b >= kSlots || a == b)
            return;
        int order[kSlots]; // new position i takes old slot order[i]
        int k = 0;
        for (int i = 0; i < int(kSlots); ++i)
            if (i != int(a))
                order[k++] = i;
        for (int i = int(kSlots) - 1; i > int(b); --i)
            order[i] = order[i - 1];
        order[b] = int(a);
        std::string ids[kSlots];
        float vals[kSlots][kSlotParams], lanes[kSlots], lanesX[kSlots], splits[kSlots];
        for (uint32_t i = 0; i < kSlots; ++i)
        {
            ids[i] = fIds[order[i]];
            for (uint32_t p = 0; p < kSlotParams; ++p)
                vals[i][p] = fParam[slotParam(uint32_t(order[i]), p)];
            lanes[i] = fParam[laneParam(uint32_t(order[i]))];
            lanesX[i] = fParam[laneXParam(uint32_t(order[i]))];
            splits[i] = fParam[splitParam(uint32_t(order[i]))];
        }
        for (uint32_t i = 0; i < kSlots; ++i)
            fIds[i] = ids[i];
        sendSlots();
        // the engine moved the instances with their parameters; the host learns them here
        for (uint32_t i = 0; i < kSlots; ++i)
            if (order[i] != int(i))
            {
                for (uint32_t p = 0; p < kSlotParams; ++p)
                {
                    fParam[slotParam(i, p)] = -1.0f;
                    setParamGesture(slotParam(i, p), vals[i][p]);
                }
                fParam[laneParam(i)] = -1.0f;
                setParamGesture(laneParam(i), lanes[i]);
                fParam[laneXParam(i)] = -1.0f;
                setParamGesture(laneXParam(i), lanesX[i]);
                fParam[splitParam(i)] = -1.0f;
                setParamGesture(splitParam(i), splits[i]);
            }
        int where[kSlots];
        for (int i = 0; i < int(kSlots); ++i)
            where[order[i]] = i;
        for (uint32_t i = 0; i < fNumRoutes; ++i)
            if (fRoutes[i].slot < int(kSlots))
                fRoutes[i].slot = where[fRoutes[i].slot];
        if (fNumRoutes)
            sendRoutes();
        // the feedback loop's ends follow their slots
        for (uint32_t p : { uint32_t(kFbFrom), uint32_t(kFbTo) })
        {
            const int s = std::max(0, std::min(int(kSlots) - 1, int(std::lround(fParam[p])) - 1));
            if (where[s] != s)
                setParamGesture(p, float(where[s] + 1));
        }
        if (fSel == int(a))
            fSel = int(b);
        else
            fSel = where[fSel];
        markEdited();
    }

    int presetIndex() const
    {
        std::string n = fPresetName;
        if (n.size() > 2 && n.compare(n.size() - 2, 2, " *") == 0)
            n.resize(n.size() - 2);
        for (uint32_t i = 0; i < kNumPresets; ++i)
            if (n == kPresets[i].name)
                return int(i);
        return -1;
    }

    void applyPreset(uint32_t index)
    {
        RackEngine* e = engine();
        if (!e || index >= kNumPresets)
            return;
        std::unique_ptr<RackEngine::PresetState> st(new RackEngine::PresetState());
        e->resolvePreset(kPresets[index], *st);
        std::string none[kSlots];
        setState("slots", formatSlots(none).c_str()); // fresh modules everywhere
        for (uint32_t i = 0; i < kSlots; ++i)
            fIds[i] = st->ids[i];
        sendSlots();
        for (uint32_t i = 0; i < st->numRoutes; ++i)
            fRoutes[i] = st->routes[i];
        fNumRoutes = st->numRoutes;
        sendRoutes();
        e->presetScenes(kPresets[index], *st, fScenes); // 4.0: none for a preset without scenes
        sendScenes();
        fPresetName = kPresets[index].name;
        setState("preset", fPresetName.c_str());
        for (uint32_t i = 0; i < kNumParams; ++i)
        {
            fParam[i] = st->params[i] + 1.0f; // force the send
            setParamGesture(i, st->params[i]);
        }
        fSel = 0;
        for (uint32_t i = 0; i < kSlots; ++i)
            if (!fIds[i].empty())
            {
                fSel = int(i);
                break;
            }
        fPage = 0;
        fRouteScroll = 0;
    }

    // ---- lanes and the feedback loop ---------------------------------------------------------

    // the lane slot i runs on (kLaneA .. kLaneD)
    int laneOf(uint32_t i) const { return slotLane(fParam[laneParam(i)], fParam[laneXParam(i)]); }

    // a slot with a module off lane A: the rack runs more than one lane
    bool anyLanes() const
    {
        for (uint32_t i = 0; i < kSlots; ++i)
            if (!fIds[i].empty() && laneOf(i) != kLaneA)
                return true;
        return false;
    }

    // the number of split bands (Split Bands, 2..5)
    int splitBands() const { return std::max(2, std::min(int(kMaxBands), int(std::lround(fParam[kSplitBands])))); }

    // the band choice of slot s: 0..3 = Full, Low, Mid, High (Band), 4.. = split band 1.. (Split Band)
    int bandOf(uint32_t s) const
    {
        const int sb = std::min(splitBands(), int(std::lround(fParam[splitParam(s)])));
        return sb > 0 ? 3 + sb : int(std::lround(fParam[slotParam(s, kSlotBand)]));
    }

    void setBand(uint32_t s, int b)
    {
        b = std::max(0, std::min(3 + splitBands(), b));
        setParamGesture(slotParam(s, kSlotBand), b < 4 ? float(b) : 0.0f);
        setParamGesture(splitParam(s), b < 4 ? 0.0f : float(b - 3));
    }

    // puts slot s on lane l (A, B: Lane; C, D: Lane C/D, with Lane back at A)
    void setLane(uint32_t s, int l)
    {
        l = std::max(0, std::min(int(kLanes) - 1, l));
        setParamGesture(laneParam(s), l == kLaneB ? 1.0f : 0.0f);
        setParamGesture(laneXParam(s), l == kLaneC ? 1.0f : l == kLaneD ? 2.0f : 0.0f);
    }

    // the loop's slots (0-based, from <= to), as the engine reads them
    void fbRange(int& from, int& to) const
    {
        from = std::max(0, std::min(int(kSlots) - 1, int(std::lround(fParam[kFbFrom])) - 1));
        to = std::max(0, std::min(int(kSlots) - 1, int(std::lround(fParam[kFbTo])) - 1));
        if (from > to)
            std::swap(from, to);
    }

    // ---- routes ------------------------------------------------------------------------------

    int nextModuleSlot(int from, int dir) const
    {
        for (int k = 1; k <= int(kSlots); ++k)
        {
            const int s = ((from + dir * k) % int(kSlots) + int(kSlots)) % int(kSlots);
            if (slotDesc(uint32_t(s)))
                return s;
        }
        return -1;
    }

    void addRoute()
    {
        if (fNumRoutes >= kMaxRoutes)
            return;
        int s = fSel >= 0 && slotDesc(uint32_t(fSel)) ? fSel : nextModuleSlot(-1, 1);
        if (s < 0)
            return;
        Route r;
        r.source = kSrcMacro1;
        r.slot = s;
        r.value = 0;
        r.depth = 0.5f;
        fRoutes[fNumRoutes++] = r;
        sendRoutes();
        markEdited();
    }

    void deleteRoute(int i)
    {
        if (i < 0 || i >= int(fNumRoutes))
            return;
        for (uint32_t k = uint32_t(i); k + 1 < fNumRoutes; ++k)
            fRoutes[k] = fRoutes[k + 1];
        --fNumRoutes;
        sendRoutes();
        markEdited();
    }

    // the modulation range of a slot value: lowest and highest the routes can push it to
    bool modRange(uint32_t slot, uint32_t v, float& lo, float& hi) const
    {
        lo = hi = 0.0f;
        bool any = false;
        for (uint32_t i = 0; i < fNumRoutes; ++i)
        {
            const Route& r = fRoutes[i];
            if (r.slot != int(slot) || r.value != int(v))
                continue;
            any = true;
            const float smin = r.source == kSrcLfo1 || r.source == kSrcLfo2 ? -1.0f : 0.0f;
            lo += std::fmin(r.depth * smin, r.depth);
            hi += std::fmax(r.depth * smin, r.depth);
        }
        return any;
    }

    // ---- drawing helpers ---------------------------------------------------------------------

    void addHit(float x, float y, float w, float h, int kind, int a = 0)
    {
        fHits.push_back({ x, y, w, h, kind, a });
    }

    bool hovered(int kind, int a) const
    {
        return fHover >= 0 && fHover < int(fHits.size()) && fHits[fHover].kind == kind && fHits[fHover].a == a;
    }

    float textWidth(const char* s, float size, float spacing, bool bold)
    {
        if (bold)
            fontFace("noto-bold");
        fontSize(size * kNotoLineToEm);
        textLetterSpacing(spacing);
        Rectangle<float> b;
        const float w = textBounds(0, 0, s, nullptr, b);
        textLetterSpacing(0.0f);
        if (bold)
            fontFace("noto");
        return w;
    }

    // a label that shrinks its letter spacing, then its size, to fit maxW
    void fitLabel(float x, float y, int align, float size, float spacing, uint32_t rgb, const char* s, float maxW, bool bold = true)
    {
        float w = textWidth(s, size, spacing, bold);
        if (w > maxW && spacing > 0.0f)
        {
            spacing = 0.3f;
            w = textWidth(s, size, spacing, bold);
        }
        while (w > maxW && size > 5.5f)
        {
            size -= 0.5f;
            w = textWidth(s, size, spacing, bold);
        }
        label(x, y, align, size, spacing, rgb, s, bold);
    }

    // text cut with an ellipsis to fit maxW
    void clipLabel(float x, float y, int align, float size, float spacing, uint32_t rgb, const char* s, float maxW, bool bold)
    {
        char buf[96];
        std::snprintf(buf, sizeof(buf), "%s", s);
        size_t n = std::strlen(buf);
        while (n > 1 && textWidth(buf, size, spacing, bold) > maxW)
        {
            buf[--n] = '\0';
            if (n > 2)
            {
                buf[n - 1] = '.';
                buf[n - 2] = '.';
            }
        }
        label(x, y, align, size, spacing, rgb, buf, bold);
    }

    void panel(float x, float y, float w, float h, uint32_t fillRgb, uint32_t edge, float radius = 4.0f)
    {
        beginPath();
        roundedRect(x + 0.5f, y + 0.5f, w - 1.0f, h - 1.0f, radius);
        fillColor(col(fillRgb));
        fill();
        strokeColor(col(edge));
        strokeWidth(1.0f);
        stroke();
    }

    void hline(float x0, float x1, float y, uint32_t rgb, float alpha = 1.0f)
    {
        beginPath();
        moveTo(x0, std::round(y) + 0.5f);
        lineTo(x1, std::round(y) + 0.5f);
        strokeColor(col(rgb, alpha));
        strokeWidth(1.0f);
        stroke();
    }

    // knob with label above and value below (the NullKnobsUI cell), plus the modulation ring
    void knobCell(float cx, float top, uint32_t p, const char* name, float r = 14.0f, float cellW = 100.0f,
                  float labelDy = 10.0f, float knobDy = 44.0f, float valueDy = 77.0f, bool dim = false,
                  const char* valueText = nullptr)
    {
        const bool lit = hovered(kHitKnob, int(p)) || fDragParam == int(p);
        fitLabel(cx, top + labelDy, ALIGN_CENTER, 7.5f, 1.5f, theme::kMuted, name, cellW - 6.0f);
        const float ky = top + knobDy;
        if (dim)
            globalAlpha(0.45f);
        drawKnob(cx, ky, r, knobPos(p), bipolar(p), lit);
        globalAlpha(1.0f);
        uint32_t s, v;
        float lo, hi;
        if (isSlotValue(p, &s, &v) && modRange(s, v, lo, hi))
            modRing(cx, ky, r + 16.0f, fParam[p], lo, hi, engine() ? engine()->effective(s, v) : fParam[p]);
        char buf[48];
        formatParam(p, buf, sizeof(buf));
        fitLabel(cx, top + valueDy, ALIGN_CENTER, 8.5f, 0.0f, theme::kText, valueText ? valueText : buf, cellW - 4.0f, false);
        const float hr = r + 12.0f;
        addHit(cx - hr, ky - hr, hr * 2.0f, hr * 2.0f, kHitKnob, int(p));
    }

    // the arc of what modulation can reach (faint) and where it is now (bright dot)
    void modRing(float x, float y, float rr, float base, float lo, float hi, float eff)
    {
        const float amax = 0.75f * float(M_PI), off = -0.5f * float(M_PI);
        const float t0 = clampf(base + lo, 0.0f, 1.0f), t1 = clampf(base + hi, 0.0f, 1.0f);
        const float a0 = (t0 * 2.0f - 1.0f) * amax, a1 = (t1 * 2.0f - 1.0f) * amax;
        beginPath();
        arc(x, y, rr, -amax + off, amax + off, CW);
        strokeColor(col(theme::kBorder, 0.6f));
        strokeWidth(1.0f);
        stroke();
        if (a1 - a0 > 0.001f)
        {
            beginPath();
            arc(x, y, rr, a0 + off, a1 + off, CW);
            strokeColor(col(theme::kAccent, 0.45f));
            strokeWidth(2.0f);
            stroke();
        }
        const float ae = (clampf(eff, 0.0f, 1.0f) * 2.0f - 1.0f) * amax;
        beginPath();
        circle(x + std::sin(ae) * rr, y - std::cos(ae) * rr, 2.6f);
        fillColor(col(theme::kText));
        fill();
    }

    // selector pill with arrows (the NullKnobsUI selector)
    void selector(float cx, float cy, float w, uint32_t p, const char* text = nullptr, float h = 21.0f)
    {
        const bool lit = hovered(kHitSelect, int(p));
        panel(cx - w * 0.5f, cy - h * 0.5f, w, h, theme::kBackground, lit ? theme::kTrackHover : theme::kBorder);
        char buf[48];
        if (!text)
        {
            bool log;
            const SliderInfo in = info(p, log);
            formatPlain(in, plainOf(p), buf, sizeof(buf));
            char up[48];
            upper(buf, up, sizeof(up));
            std::snprintf(buf, sizeof(buf), "%s", up);
            text = buf;
        }
        fitLabel(cx, cy, ALIGN_CENTER, 8.0f, 0.5f, theme::kText, text, w - 26.0f);
        drawArrow(cx - w * 0.5f + 7.0f, cy, -1.0f);
        drawArrow(cx + w * 0.5f - 7.0f, cy, 1.0f);
        addHit(cx - w * 0.5f, cy - h * 0.5f, w, h, kHitSelect, int(p));
    }

    // the lane of slot s as one selector over A, B, C, D (two parameters underneath)
    void laneSelector(float cx, float cy, float w, uint32_t s, float h = 21.0f)
    {
        const bool lit = hovered(kHitLane, int(s));
        panel(cx - w * 0.5f, cy - h * 0.5f, w, h, theme::kBackground, lit ? theme::kTrackHover : theme::kBorder);
        static const char* const names[] = { "A", "B", "C", "D" };
        fitLabel(cx, cy, ALIGN_CENTER, 8.0f, 0.5f, theme::kText, names[laneOf(s)], w - 26.0f);
        drawArrow(cx - w * 0.5f + 7.0f, cy, -1.0f);
        drawArrow(cx + w * 0.5f - 7.0f, cy, 1.0f);
        addHit(cx - w * 0.5f, cy - h * 0.5f, w, h, kHitLane, int(s));
    }

    // the band of slot s as one selector over Full, Low, Mid, High and split bands 1..N
    void bandSelector(float cx, float cy, float w, uint32_t s, float h = 21.0f)
    {
        const bool lit = hovered(kHitBand, int(s));
        panel(cx - w * 0.5f, cy - h * 0.5f, w, h, theme::kBackground, lit ? theme::kTrackHover : theme::kBorder);
        static const char* const names[] = { "FULL", "LOW", "MID", "HIGH", "BAND 1", "BAND 2", "BAND 3", "BAND 4", "BAND 5" };
        fitLabel(cx, cy, ALIGN_CENTER, 8.0f, 0.5f, theme::kText, names[std::max(0, std::min(8, bandOf(s)))], w - 26.0f);
        drawArrow(cx - w * 0.5f + 7.0f, cy, -1.0f);
        drawArrow(cx + w * 0.5f - 7.0f, cy, 1.0f);
        addHit(cx - w * 0.5f, cy - h * 0.5f, w, h, kHitBand, int(s));
    }

    // compact knob: knob on the left, label and value on its right
    void compactKnob(float x, float cy, uint32_t p, const char* name, float w = 92.0f)
    {
        const bool lit = hovered(kHitKnob, int(p)) || fDragParam == int(p);
        drawKnob(x + 19.0f, cy + 1.0f, 8.0f, knobPos(p), bipolar(p), lit);
        fitLabel(x + 42.0f, cy - 7.0f, ALIGN_LEFT, 7.0f, 1.2f, theme::kMuted, name, w - 44.0f);
        char buf[48];
        formatParam(p, buf, sizeof(buf));
        fitLabel(x + 42.0f, cy + 8.0f, ALIGN_LEFT, 9.0f, 0.0f, theme::kText, buf, w - 44.0f, false);
        addHit(x, cy - 22.0f, w, 44.0f, kHitKnob, int(p));
    }

    void button(float x, float y, float w, float h, const char* text, int kind, int a, bool active = false)
    {
        const bool lit = hovered(kind, a);
        panel(x, y, w, h, active ? kSelFill : theme::kBackground, active || lit ? theme::kTrackHover : theme::kBorder);
        label(x + w * 0.5f, y + h * 0.5f, ALIGN_CENTER, 7.5f, 1.2f, active || lit ? theme::kText : theme::kMuted, text, true);
        addHit(x, y, w, h, kind, a);
    }

    // ---- the window --------------------------------------------------------------------------

    void onNanoDisplay() override
    {
        const float s = uiScale();
        scale(s, s);
        fHits.clear();

        beginPath();
        rect(0, 0, kWidth, kHeight);
        fillColor(col(theme::kBackground));
        fill();
        fontFace("noto");

        if (fSel < 0 || fSel >= int(kSlots))
            fSel = 0;

        drawHeader("RACK", "RACK");
        drawLoudness();
        drawTopBar();
        drawChain();
        if (fModView)
            drawRoutes();
        else
            drawModule();
        drawMacros();
        drawLfo(0, 446.0f);
        drawLfo(1, 614.0f);
        drawEnvelope();
        drawSeq();
        drawLanesLoop();

        if (fPopup == kPopupModules)
            drawModulePicker();
        else if (fPopup == kPopupPresets)
            drawPresetList();
        else if (fPopup == kPopupLanes)
            drawLanesPopup();
        else if (fPopup == kPopupBands)
            drawBandsPopup();
        else if (fPopup == kPopupMods)
            drawModsPopup();
        else if (fPopup == kPopupScenes)
            drawScenesPopup();
    }

    // ---- the loudness meter (2026-12-05), in the header -----------------------------------------
    // Short-term loudness as a bar (unlabelled since 2026-12-08, to make room for the buttons) (the momentary as a tick) against the target line, then
    // short-term, integrated, loudness range, the highest true peak and the target; RESET starts
    // integrated, LRA and true peak again (the transport's start does too). It reads the plugin
    // (RackPlugin.hpp); the sound never changes.

    static constexpr float kLufsTargets[] = { -23.0f, -18.0f, -16.0f, -14.0f, -12.0f, -11.0f, -10.0f, -9.0f };
    static constexpr uint32_t kNumLufsTargets = sizeof(kLufsTargets) / sizeof(kLufsTargets[0]);

    static void lufsText(char* buf, size_t n, float v)
    {
        if (v <= -70.0f || !std::isfinite(v)) // below the BS.1770 absolute gate: silence (or dither alone)
            std::snprintf(buf, n, "-");
        else
            std::snprintf(buf, n, "%.1f", double(v));
    }

    void drawLoudness()
    {
        RackPluginBase* p = plugin();
        if (!p)
            return;
        const nullloud::View& v = p->loudness();
        const float m = v.m.load(std::memory_order_relaxed), st = v.s.load(std::memory_order_relaxed);
        const float in = v.integrated.load(std::memory_order_relaxed), lra = v.lra.load(std::memory_order_relaxed);
        const float tp = v.tpMax.load(std::memory_order_relaxed);
        const float target = p->lufsTarget();

        // the bar: -36 .. -4 LUFS
        const float bx = 236.0f, bw = 100.0f, by = 24.0f, bh = 6.0f, lo = -36.0f, hi = -4.0f;
        auto at = [&](float l) { return bx + bw * clampf((l - lo) / (hi - lo), 0.0f, 1.0f); };
        label(bx, 15.0f, ALIGN_LEFT, 7.0f, 1.5f, theme::kMuted, "LOUDNESS", true);
        beginPath();
        rect(bx, by, bw, bh);
        fillColor(col(theme::kBorder));
        fill();
        if (st > lo)
        {
            beginPath();
            rect(bx, by, at(st) - bx, bh);
            fillColor(col(theme::kAccent));
            fill();
        }
        if (m > lo)
        {
            beginPath();
            rect(at(m) - 0.5f, by, 1.0f, bh);
            fillColor(col(theme::kText));
            fill();
        }
        beginPath();
        rect(at(target) - 0.75f, by - 3.0f, 1.5f, bh + 6.0f);
        fillColor(col(theme::kText));
        fill();

        // the readings
        char buf[24];
        const float x0 = 352.0f, dx = 54.0f, ly = 15.0f, vy = 29.0f;
        const char* names[] = { "SHORT", "INTEGR.", "LRA", "TRUE PK" };
        for (int i = 0; i < 4; ++i)
            label(x0 + dx * float(i), ly, ALIGN_LEFT, 6.5f, 1.2f, theme::kMuted, names[i], true);
        lufsText(buf, sizeof(buf), st);
        label(x0, vy, ALIGN_LEFT, 9.5f, 0.0f, theme::kText, buf);
        lufsText(buf, sizeof(buf), in);
        label(x0 + dx, vy, ALIGN_LEFT, 9.5f, 0.0f, theme::kText, buf, true);
        if (in > -70.0f)
            std::snprintf(buf, sizeof(buf), "%.1f LU", double(lra));
        else
            std::snprintf(buf, sizeof(buf), "-");
        label(x0 + dx * 2.0f, vy, ALIGN_LEFT, 9.5f, 0.0f, theme::kText, buf);
        if (tp > 3.2e-4f) // above -70 dB
            std::snprintf(buf, sizeof(buf), "%.1f", double(nulljsfx::toDb(tp)));
        else
            std::snprintf(buf, sizeof(buf), "-");
        label(x0 + dx * 3.0f, vy, ALIGN_LEFT, 9.5f, 0.0f, theme::kText, buf);

        // target: left half down, right half up
        const float tx = x0 + dx * 4.0f, tw = 62.0f;
        label(tx + tw * 0.5f, ly, ALIGN_CENTER, 6.5f, 1.2f, theme::kMuted, "TARGET", true);
        addHit(tx, 6.0f, tw, 32.0f, kHitLufsTarget);
        drawArrow(tx + 5.0f, vy, -1.0f);
        drawArrow(tx + tw - 5.0f, vy, 1.0f);
        std::snprintf(buf, sizeof(buf), "%g", double(target));
        label(tx + tw * 0.5f, vy, ALIGN_CENTER, 9.5f, 0.0f, theme::kText, buf);

        const float rx = tx + tw + 8.0f, rw = 40.0f, ry = 13.0f, rh = 18.0f;
        headerButton(rx, ry, rw, rh, "RESET", kHitLufsReset, false);

        // the Master Assistant: LISTEN while it measures, then what it did for a few seconds
        const double now = nowSeconds();
        const char* atext = "ASSIST";
        if (fAssistPass > 0)
        {
            std::snprintf(buf, sizeof(buf), "LISTEN %d", fAssistPass);
            atext = buf;
        }
        else if (now < fAssistMsgUntil)
            atext = fAssistMsg;
        headerButton(rx + rw + 6.0f, ry, 42.0f, rh, atext, kHitAssist, fAssistPass > 0);
        const int cmp = int(std::lround(fParam[kCompare]));
        headerButton(rx + rw + 54.0f, ry, 48.0f, rh, "COMPARE", kHitCompare, cmp == 1);
        headerButton(rx + rw + 108.0f, ry, 28.0f, rh, "REF", kHitReference, cmp == 2);
    }

    void headerButton(float x, float y, float w, float h, const char* text, int kind, bool active)
    {
        const bool lit = hovered(kind, 0);
        panel(x, y, w, h, active ? kSelFill : theme::kBackground, active || lit ? theme::kTrackHover : theme::kBorder, 4.0f);
        fitLabel(x + w * 0.5f, y + h * 0.5f, ALIGN_CENTER, 6.5f, 1.2f, active || lit ? theme::kText : theme::kMuted, text,
                 w - 4.0f, true);
        addHit(x, y, w, h, kind);
    }

    // ---- the Master Assistant (2026-12-08) --------------------------------------------------------
    // Fixed rules, no AI. Play the song (its loudest part at least) and press ASSIST: it starts
    // the loudness meter again, waits for 8 s of signal, reads the integrated loudness and moves
    // the Input Gain of the chain's last Maximizer by the difference to the target (within its
    // -12..+12 dB). The Maximizer's ceiling holds the true peak, so a limited song rises less than
    // the gain: it listens again and corrects by the slope it saw, up to 3 times, until it is
    // within 0.3 LU (GAIN AT MAX: a quiet mix needs the Loudness macro or more level). The
    // gain moves like a knob (one host edit), so undo and automation see it. Compare goes off
    // first, so it measures the chain. Pressing ASSIST again stops it.

    static double nowSeconds()
    {
        using namespace std::chrono;
        return duration<double>(steady_clock::now().time_since_epoch()).count();
    }

    int assistSlot() const
    {
        RackEngine* e = engine();
        if (!e)
            return -1;
        for (int s = int(kSlots) - 1; s >= 0; --s)
            if (std::strcmp(e->slotId(uint32_t(s)), "maximizer") == 0 && fParam[slotParam(uint32_t(s), kSlotOn)] >= 0.5f)
                return s;
        return -1;
    }

    void assistMessage(const char* text)
    {
        std::snprintf(fAssistMsg, sizeof(fAssistMsg), "%s", text);
        fAssistMsgUntil = nowSeconds() + 8.0;
    }

    void assistToggle()
    {
        RackPluginBase* p = plugin();
        if (!p)
            return;
        if (fAssistPass > 0)
        {
            fAssistPass = 0;
            assistMessage("STOPPED");
            return;
        }
        if (assistSlot() < 0)
        {
            assistMessage("NO MAXIMIZER");
            return;
        }
        if (fParam[kCompare] >= 0.5f)
            setParamGesture(kCompare, 0.0f);
        fAssistTotal = 0.0f;
        fAssistPass = 1;
        p->resetLoudness();
    }

    void assistIdle()
    {
        if (fAssistPass <= 0)
            return;
        RackPluginBase* p = plugin();
        RackEngine* e = engine();
        const int slot = assistSlot();
        if (!p || !e || slot < 0)
        {
            fAssistPass = 0;
            return;
        }
        const float in = p->loudness().integrated.load(std::memory_order_relaxed);
        if (p->loudSeconds() < 8.0f || !(in > -70.0f))
            return;
        const float target = p->lufsTarget(), delta = target - in;
        const uint32_t prm = valueParam(uint32_t(slot), 0);
        const nulljsfx::ModuleDesc* d = e->slotModule(uint32_t(slot));
        const float cur = e->plainValue(uint32_t(slot), 0, fParam[prm]);
        // the first correction assumes 1 dB of gain gives 1 LU; then the slope the last one showed,
        // kept within 0.4..1 (the limiter gives less than 1 LU per dB once it works)
        float slope = 1.0f;
        if (fAssistPass > 1 && std::fabs(cur - fAssistPrevGain) > 0.05f)
            slope = std::max(0.4f, std::min(1.0f, (in - fAssistPrevLufs) / (cur - fAssistPrevGain)));
        fAssistPrevGain = cur;
        fAssistPrevLufs = in;
        const float want = std::max(d->sliders[0].min, std::min(d->sliders[0].max, cur + delta / slope));
        char buf[16];
        if (std::fabs(delta) <= 0.3f || std::fabs(want - cur) < 0.05f)
        {
            fAssistPass = 0;
            if (std::fabs(delta) <= 0.3f)
                std::snprintf(buf, sizeof(buf), "%+.1f dB", double(fAssistTotal));
            else
                std::snprintf(buf, sizeof(buf), "%s", delta > 0.0f ? "GAIN AT MAX" : "GAIN AT MIN");
            assistMessage(buf);
            return;
        }
        // to a tenth of a dB, as the knob steps
        const float step = std::round(want * 10.0f) / 10.0f;
        setParamGesture(prm, plainToValue(d->sliders[0], isLogSlider(d->id, 0), step));
        fAssistTotal += step - cur;
        if (++fAssistPass > 3)
        {
            fAssistPass = 0;
            std::snprintf(buf, sizeof(buf), "%+.1f dB", double(fAssistTotal));
            assistMessage(buf);
            return;
        }
        p->resetLoudness();
    }

    void stepLufsTarget(int dir)
    {
        RackPluginBase* p = plugin();
        if (!p)
            return;
        const float cur = p->lufsTarget();
        int k = 0; // the nearest listed target
        for (uint32_t i = 1; i < kNumLufsTargets; ++i)
            if (std::fabs(kLufsTargets[i] - cur) < std::fabs(kLufsTargets[k] - cur))
                k = int(i);
        if (std::fabs(kLufsTargets[k] - cur) < 0.05f)
            k += dir;
        else if ((kLufsTargets[k] - cur) * float(dir) < 0.0f)
            k += dir; // between two listed targets: the next one in that direction
        k = std::max(0, std::min(int(kNumLufsTargets) - 1, k));
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%g", double(kLufsTargets[k]));
        setState("lufstarget", buf);
    }

    // preset, meters, crossovers, input, output, mix
    void drawTopBar()
    {
        card(14.0f, 54.0f, 932.0f, 56.0f);
        const float cy = 82.0f;

        // preset selector
        const float px = 24.0f, pw = 276.0f, ph = 30.0f, py = cy - ph * 0.5f;
        const bool lit = hovered(kHitPresetOpen, 0) || fPopup == kPopupPresets;
        panel(px, py, pw, ph, theme::kBackground, lit ? theme::kTrackHover : theme::kBorder, 5.0f);
        addHit(px, py, 26.0f, ph, kHitPresetPrev);
        addHit(px + pw - 26.0f, py, 26.0f, ph, kHitPresetNext);
        addHit(px + 26.0f, py, pw - 52.0f, ph, kHitPresetOpen);
        drawArrow(px + 13.0f, cy, -1.0f);
        drawArrow(px + pw - 13.0f, cy, 1.0f);
        beginPath();
        moveTo(px + 26.5f, py + 6.0f); lineTo(px + 26.5f, py + ph - 6.0f);
        moveTo(px + pw - 26.5f, py + 6.0f); lineTo(px + pw - 26.5f, py + ph - 6.0f);
        strokeColor(col(theme::kBorder));
        strokeWidth(1.0f);
        stroke();
        label(px + 36.0f, cy, ALIGN_LEFT, 7.0f, 1.5f, theme::kMuted, "PRESET", true);
        clipLabel(px + 86.0f, cy, ALIGN_LEFT, 10.0f, 0.3f, theme::kText, fPresetName.empty() ? "Init" : fPresetName.c_str(),
                  pw - 86.0f - 34.0f, true);

        // meters
        RackEngine* e = engine();
        const float in = e ? e->inputPeak() : 0.0f, out = e ? e->outputPeak() : 0.0f;
        meter(314.0f, cy - 8.0f, 112.0f, 5.0f, "IN", nulljsfx::toDb(in), nulljsfx::toDb(in), -60.0f);
        meter(314.0f, cy + 4.0f, 112.0f, 5.0f, "OUT", nulljsfx::toDb(out), nulljsfx::toDb(out), -60.0f);

        // latency
        char buf[48];
        const uint32_t lat = e ? e->latency() : 0;
        label(442.0f, cy - 7.0f, ALIGN_LEFT, 7.0f, 1.2f, theme::kMuted, "LATENCY", true);
        if (lat && e)
            std::snprintf(buf, sizeof(buf), "%.1f ms", 1000.0 * lat / e->sampleRate());
        else
            std::snprintf(buf, sizeof(buf), "0 ms");
        label(442.0f, cy + 8.0f, ALIGN_LEFT, 9.0f, 0.0f, theme::kText, buf);

        vline(510.0f, 64.0f, 100.0f);
        compactKnob(516.0f, cy, kXoverLow, "LOW-MID", 86.0f);
        compactKnob(602.0f, cy, kXoverHigh, "MID-HIGH", 86.0f);
        vline(690.0f, 64.0f, 100.0f);
        compactKnob(696.0f, cy, kInput, "INPUT", 84.0f);
        compactKnob(780.0f, cy, kOutput, "OUTPUT", 84.0f);
        compactKnob(864.0f, cy, kMix, "MIX", 76.0f);
    }

    void vline(float x, float y0, float y1)
    {
        beginPath();
        moveTo(std::round(x) + 0.5f, y0);
        lineTo(std::round(x) + 0.5f, y1);
        strokeColor(col(theme::kBorder));
        strokeWidth(1.0f);
        stroke();
    }

    // ---- the chain ---------------------------------------------------------------------------

    static constexpr float kChainX = 14.0f, kChainY = 118.0f, kChainW = 268.0f, kChainH = 318.0f;
    static constexpr float kRowX = 22.0f, kRowW = 252.0f, kRowY0 = 146.0f, kRowH = 35.0f;

    void drawChain()
    {
        card(kChainX, kChainY, kChainW, kChainH);
        label(kRowX + 4.0f, 132.0f, ALIGN_LEFT, 8.5f, 2.0f, theme::kMuted, "CHAIN", true);
        int used = 0;
        for (uint32_t i = 0; i < kSlots; ++i)
            used += slotDesc(i) ? 1 : 0;
        char buf[48];
        std::snprintf(buf, sizeof(buf), "%d / 8", used);
        label(kRowX + kRowW - 4.0f, 132.0f, ALIGN_RIGHT, 7.5f, 1.2f, theme::kMuted, buf, true);

        for (uint32_t i = 0; i < kSlots; ++i)
            drawSlotRow(i, kRowY0 + float(i) * kRowH);

        // the feedback loop: a bracket left of the rows, from the output of To back to From
        if (fParam[kFeedback] > 0.0f)
        {
            int from, to;
            fbRange(from, to);
            const float h = kRowH - 4.0f, x = kRowX - 4.5f;
            const float y0 = kRowY0 + float(from) * kRowH + h * 0.5f, y1 = kRowY0 + float(to) * kRowH + h * 0.5f;
            beginPath();
            moveTo(kRowX, y1);
            lineTo(x, y1);
            lineTo(x, y0);
            lineTo(kRowX, y0);
            strokeColor(col(theme::kAccent, 0.85f));
            strokeWidth(1.5f);
            lineJoin(ROUND);
            stroke();
            // arrowhead into From
            beginPath();
            moveTo(kRowX + 0.5f, y0);
            lineTo(kRowX - 3.0f, y0 - 2.5f);
            lineTo(kRowX - 3.0f, y0 + 2.5f);
            closePath();
            fillColor(col(theme::kAccent));
            fill();
        }

        if (fSlotDrag >= 0 && fSlotDragging)
        {
            // where the dragged slot will land
            const int to = dropIndex();
            const float y = kRowY0 + float(to) * kRowH + (to > fSlotDrag ? kRowH - 2.0f : -2.0f) + 0.5f;
            beginPath();
            moveTo(kRowX, std::round(y) + 0.5f);
            lineTo(kRowX + kRowW, std::round(y) + 0.5f);
            strokeColor(col(theme::kAccent));
            strokeWidth(2.0f);
            stroke();
        }
    }

    int dropIndex() const
    {
        const int k = int(std::floor((fSlotDragY - kRowY0) / kRowH));
        return std::max(0, std::min(int(kSlots) - 1, k));
    }

    void drawSlotRow(uint32_t i, float y)
    {
        const nulljsfx::ModuleDesc* d = slotDesc(i);
        const bool sel = int(i) == fSel && !fModView;
        const bool hov = hovered(kHitSlot, int(i)) || hovered(kHitSlotOn, int(i)) || hovered(kHitSlotUp, int(i)) ||
                         hovered(kHitSlotDown, int(i)) || hovered(kHitAddModule, int(i));
        const float h = kRowH - 4.0f;
        const bool dragged = fSlotDragging && fSlotDrag == int(i);
        if (dragged)
            globalAlpha(0.5f);
        panel(kRowX, y, kRowW, h, sel ? kSelFill : theme::kBackground, sel || hov ? theme::kTrackHover : theme::kBorder, 5.0f);
        addHit(kRowX, y, kRowW, h, d ? kHitSlot : kHitAddModule, int(i));
        const float cy = y + h * 0.5f;

        // number
        beginPath();
        circle(kRowX + 15.0f, cy, 8.5f);
        fillColor(col(sel ? theme::kTrackHover : theme::kCard));
        fill();
        strokeColor(col(d ? theme::kTrackHover : theme::kBorder));
        strokeWidth(1.0f);
        stroke();
        char buf[48];
        std::snprintf(buf, sizeof(buf), "%u", i + 1);
        label(kRowX + 15.0f, cy, ALIGN_CENTER, 7.5f, 0.0f, d ? theme::kText : theme::kMuted, buf, true);

        if (!d)
        {
            label(kRowX + 32.0f, cy, ALIGN_LEFT, 7.5f, 1.5f, hov ? theme::kText : theme::kMuted, "+ ADD", true);
            globalAlpha(1.0f);
            return;
        }

        const bool on = fParam[slotParam(i, kSlotOn)] >= 0.5f;
        char name[48];
        upper(d->name, name, sizeof(name));
        const float nameW = kRowW - 32.0f - (hov || sel ? 92.0f : 64.0f);
        clipLabel(kRowX + 32.0f, cy - 6.0f, ALIGN_LEFT, 8.5f, 1.0f, on ? theme::kText : theme::kMuted, name, nameW, true);

        // tags: band and channel, or the category
        const int bandSel = bandOf(i);
        const int band = bandSel < 4 ? bandSel : 0;
        const int chan = int(std::lround(fParam[slotParam(i, kSlotChannel)]));
        float tx = kRowX + 32.0f;
        if (anyLanes())
        {
            static const char* const laneTags[] = { "LANE A", "LANE B", "LANE C", "LANE D" };
            tx = tag(tx, cy + 7.0f, laneTags[laneOf(i)]);
        }
        if (band > 0 || bandSel >= 4 || chan > 0)
        {
            static const char* const splitTags[] = { "BAND 1", "BAND 2", "BAND 3", "BAND 4", "BAND 5" };
            if (bandSel >= 4)
                tx = tag(tx, cy + 7.0f, splitTags[bandSel - 4]);
            else if (band > 0)
                tx = tag(tx, cy + 7.0f, band == 1 ? "LOW" : band == 2 ? "MID" : "HIGH");
            if (chan > 0)
                tag(tx, cy + 7.0f, chan == 1 ? "MID" : chan == 2 ? "SIDE" : chan == 3 ? "LEFT" : "RIGHT");
        }
        else
        {
            char cat[24];
            upper(d->category, cat, sizeof(cat));
            label(tx, cy + 7.0f, ALIGN_LEFT, 6.0f, 1.2f, theme::kSlogan, cat, true);
        }

        // reorder arrows (hover / selected)
        float rx = kRowX + kRowW - 14.0f;
        // on toggle: a power glyph
        {
            const bool lit = hovered(kHitSlotOn, int(i));
            const uint32_t c = on ? theme::kText : (lit ? theme::kMuted : theme::kTrackHover);
            beginPath();
            arc(rx, cy + 0.5f, 5.5f, -0.5f * float(M_PI) + 0.7f, 1.5f * float(M_PI) - 0.7f, CW);
            strokeColor(col(c));
            strokeWidth(1.6f);
            lineCap(ROUND);
            stroke();
            beginPath();
            moveTo(rx, cy - 6.0f);
            lineTo(rx, cy - 0.5f);
            stroke();
            lineCap(BUTT);
            addHit(rx - 10.0f, y, 20.0f, h, kHitSlotOn, int(i));
        }
        rx -= 26.0f;
        // mix: a small arc like a knob's
        {
            const float mix = clampf(fParam[slotParam(i, kSlotMix)] / 100.0f, 0.0f, 1.0f);
            const float amax = 0.75f * float(M_PI), off = -0.5f * float(M_PI);
            beginPath();
            arc(rx, cy + 0.5f, 7.0f, -amax + off, amax + off, CW);
            strokeColor(col(theme::kBorder));
            strokeWidth(2.5f);
            stroke();
            if (mix > 0.001f)
            {
                beginPath();
                arc(rx, cy + 0.5f, 7.0f, -amax + off, -amax + off + mix * 2.0f * amax, CW);
                strokeColor(col(on ? theme::kAccent : theme::kMuted));
                stroke();
            }
            std::snprintf(buf, sizeof(buf), "%d", int(std::lround(mix * 100.0f)));
            if (mix < 0.995f)
                label(rx, cy + 1.0f, ALIGN_CENTER, 5.5f, 0.0f, theme::kMuted, buf, true);
        }
        if (hov || sel)
        {
            rx -= 24.0f;
            const bool lu = hovered(kHitSlotUp, int(i)), ld = hovered(kHitSlotDown, int(i));
            chevron(rx, cy - 5.0f, -1.0f, i > 0 ? (lu ? theme::kText : theme::kMuted) : theme::kBorder);
            chevron(rx, cy + 5.0f, 1.0f, i + 1 < kSlots ? (ld ? theme::kText : theme::kMuted) : theme::kBorder);
            addHit(rx - 9.0f, y, 18.0f, h * 0.5f, kHitSlotUp, int(i));
            addHit(rx - 9.0f, y + h * 0.5f, 18.0f, h * 0.5f, kHitSlotDown, int(i));
        }
        globalAlpha(1.0f);
    }

    // small tag pill; returns the x after it
    float tag(float x, float cy, const char* text)
    {
        const float w = textWidth(text, 6.0f, 1.0f, true) + 9.0f;
        panel(x, cy - 5.5f, w, 11.0f, theme::kCard, theme::kTrackHover, 3.0f);
        label(x + w * 0.5f, cy + 0.5f, ALIGN_CENTER, 6.0f, 1.0f, theme::kText, text, true);
        return x + w + 4.0f;
    }

    void chevron(float x, float y, float dir, uint32_t rgb)
    {
        beginPath();
        moveTo(x - 3.5f, y - dir * 1.75f);
        lineTo(x, y + dir * 1.75f);
        lineTo(x + 3.5f, y - dir * 1.75f);
        strokeColor(col(rgb));
        strokeWidth(1.2f);
        stroke();
    }

    // ---- the selected module -----------------------------------------------------------------

    static constexpr float kPanX = 290.0f, kPanY = 118.0f, kPanW = 656.0f, kPanH = 318.0f;

    void drawModule()
    {
        card(kPanX, kPanY, kPanW, kPanH);
        const uint32_t s = uint32_t(fSel);
        const nulljsfx::ModuleDesc* d = slotDesc(s);
        char buf[64];

        // header: slot and category above the name; band, channel and mix on the right
        const float hy = 138.0f;
        char cat[24] = "";
        if (d)
            upper(d->category, cat, sizeof(cat));
        std::snprintf(buf, sizeof(buf), d ? "SLOT %u  \xc2\xb7  %s" : "SLOT %u", s + 1, cat);
        label(kPanX + 14.0f, 129.0f, ALIGN_LEFT, 6.5f, 1.5f, theme::kMuted, buf, true);
        if (!d)
        {
            label(kPanX + 14.0f, 145.0f, ALIGN_LEFT, 13.0f, 1.5f, theme::kMuted, "EMPTY", true);
            hline(kPanX + 10.0f, kPanX + kPanW - 10.0f, 158.0f, theme::kBorder);
            label(kPanX + kPanW * 0.5f, 262.0f, ALIGN_CENTER, 8.5f, 2.0f, theme::kMuted, "EMPTY SLOT", true);
            button(kPanX + kPanW * 0.5f - 70.0f, 280.0f, 140.0f, 28.0f, "+ ADD MODULE", kHitAddModule, int(s));
            label(kPanX + kPanW * 0.5f, 330.0f, ALIGN_CENTER, 7.5f, 0.5f, theme::kSlogan,
                  "Modules run in series, top to bottom. Drag a slot to reorder.");
            return;
        }
        char name[48];
        upper(d->name, name, sizeof(name));
        const bool nameLit = hovered(kHitAddModule, int(s));
        fitLabel(kPanX + 14.0f, 145.0f, ALIGN_LEFT, 13.0f, 1.5f, theme::kText, name, 176.0f);
        const float nw = std::min(176.0f, textWidth(name, 13.0f, 1.5f, true));
        // the name opens the chooser
        chevron(kPanX + 14.0f + nw + 9.0f, 146.0f, 1.0f, nameLit ? theme::kText : theme::kMuted);
        addHit(kPanX + 10.0f, 120.0f, nw + 24.0f, 36.0f, kHitAddModule, int(s));

        label(kPanX + 240.0f, hy, ALIGN_RIGHT, 7.0f, 1.2f, theme::kMuted, "LANE", true);
        laneSelector(kPanX + 268.0f, hy, 48.0f, s);
        button(kPanX + 298.0f, hy - 10.5f, 40.0f, 21.0f, "SPLIT", kHitBandsOpen, 0, fPopup == kPopupBands);
        bandSelector(kPanX + 382.0f, hy, 82.0f, s);
        label(kPanX + 490.0f, hy, ALIGN_RIGHT, 7.0f, 1.2f, theme::kMuted, "CHANNEL", true);
        selector(kPanX + 536.0f, hy, 82.0f, slotParam(s, kSlotChannel));
        compactKnob(kPanX + 580.0f, hy, slotParam(s, kSlotMix), "MIX", 70.0f);
        hline(kPanX + 10.0f, kPanX + kPanW - 10.0f, 158.0f, theme::kBorder);

        // controls: rows of 6, 3 rows a page
        const uint32_t n = std::min<uint32_t>(d->numSliders, kValues);
        const uint32_t perPage = 18;
        const int pages = int((n + perPage - 1) / perPage);
        if (fPage >= pages)
            fPage = 0;
        float top = 164.0f;
        const float rowH = 84.0f;
        if (pages > 1)
        {
            const float tw = (kPanW - 20.0f - float(pages - 1) * 4.0f) / float(pages);
            for (int pg = 0; pg < pages; ++pg)
            {
                const float tx = kPanX + 10.0f + float(pg) * (tw + 4.0f);
                const bool act = pg == fPage, lit = hovered(kHitTab, pg);
                panel(tx, top, tw, 19.0f, act ? kSelFill : theme::kBackground, act || lit ? theme::kTrackHover : theme::kBorder);
                const uint32_t a = uint32_t(pg) * perPage, b = std::min(n, a + perPage) - 1;
                char t0[32], t1[32], tab[80];
                upper(d->sliders[a].name, t0, sizeof(t0));
                upper(d->sliders[b].name, t1, sizeof(t1));
                std::snprintf(tab, sizeof(tab), "%s - %s", t0, t1);
                fitLabel(tx + tw * 0.5f, top + 10.0f, ALIGN_CENTER, 7.0f, 1.2f, act ? theme::kText : theme::kMuted, tab, tw - 10.0f);
                addHit(tx, top, tw, 19.0f, kHitTab, pg);
            }
            top += 24.0f;
        }
        const uint32_t first = uint32_t(fPage) * perPage, last = std::min(n, first + perPage);
        const uint32_t count = last - first;
        const uint32_t rows = (count + 5) / 6;
        // with fewer rows, centre the block vertically
        top += std::max(0.0f, (432.0f - top - float(rows) * rowH) * 0.5f) * (pages > 1 ? 0.0f : 1.0f);
        const float cw = (kPanW - 20.0f) / 6.0f;
        for (uint32_t k = first; k < last; ++k)
        {
            const uint32_t idx = k - first, row = idx / 6, inRow = std::min<uint32_t>(6, count - row * 6);
            const float cx = kPanX + 10.0f + float(6 - inRow) * cw * 0.5f + (float(idx % 6) + 0.5f) * cw;
            const float ry = top + float(row) * rowH;
            const uint32_t p = valueParam(s, k);
            const SliderInfo& in = d->sliders[k];
            char lab[48];
            upper(in.name, lab, sizeof(lab));
            if (in.options)
            {
                fitLabel(cx, ry + 10.0f, ALIGN_CENTER, 7.5f, 1.5f, theme::kMuted, lab, cw - 6.0f);
                selector(cx, ry + 42.0f, cw - 12.0f, p);
                float lo, hi;
                if (modRange(s, k, lo, hi))
                    label(cx, ry + 66.0f, ALIGN_CENTER, 6.5f, 1.0f, theme::kMuted, "MODULATED", true);
            }
            else if (n == 1)
                knobCell(cx, ry - 14.0f, p, lab, 24.0f, cw * 2.0f, 6.0f, 52.0f, 98.0f); // a One Slider module: one big knob
            else
                knobCell(cx, ry, p, lab, 14.0f, cw, 10.0f, 42.0f, 72.0f);
        }
        if (rows < 3)
            label(kPanX + kPanW * 0.5f, kPanY + kPanH - 11.0f, ALIGN_CENTER, 6.5f, 1.2f, theme::kSlogan,
              "DOUBLE-CLICK RESETS  \xc2\xb7  CTRL OR SHIFT DRAGS FINE  \xc2\xb7  MOD ROUTES MACROS, LFOS, THE ENVELOPE AND THE STEP SEQ", true);
    }

    // ---- modulation routes -------------------------------------------------------------------

    void drawRoutes()
    {
        card(kPanX, kPanY, kPanW, kPanH);
        const float hy = 137.0f;
        label(kPanX + 14.0f, hy, ALIGN_LEFT, 13.0f, 1.5f, theme::kText, "MODULATION", true);
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%u / %u ROUTES", fNumRoutes, kMaxRoutes);
        label(kPanX + 160.0f, hy + 1.0f, ALIGN_LEFT, 7.0f, 1.5f, theme::kMuted, buf, true);
        button(kPanX + kPanW - 196.0f, hy - 11.0f, 88.0f, 22.0f, "+ ROUTE", kHitRouteAdd, 0);
        button(kPanX + kPanW - 100.0f, hy - 11.0f, 88.0f, 22.0f, "MODULE", kHitModuleView, 0);
        hline(kPanX + 10.0f, kPanX + kPanW - 10.0f, 158.0f, theme::kBorder);

        // column heads
        const float c0 = kPanX + 14.0f, c1 = kPanX + 130.0f, c2 = kPanX + 264.0f, c3 = kPanX + 392.0f, c4 = kPanX + 558.0f;
        label(c0, 170.0f, ALIGN_LEFT, 6.5f, 1.5f, theme::kSlogan, "SOURCE", true);
        label(c1, 170.0f, ALIGN_LEFT, 6.5f, 1.5f, theme::kSlogan, "SLOT", true);
        label(c2, 170.0f, ALIGN_LEFT, 6.5f, 1.5f, theme::kSlogan, "TARGET", true);
        label(c3, 170.0f, ALIGN_LEFT, 6.5f, 1.5f, theme::kSlogan, "DEPTH", true);
        label(c4, 170.0f, ALIGN_LEFT, 6.5f, 1.5f, theme::kSlogan, "CURVE", true);

        if (fNumRoutes == 0)
        {
            label(kPanX + kPanW * 0.5f, 270.0f, ALIGN_CENTER, 8.5f, 2.0f, theme::kMuted, "NO ROUTES", true);
            label(kPanX + kPanW * 0.5f, 290.0f, ALIGN_CENTER, 7.5f, 0.5f, theme::kSlogan,
                  "+ ROUTE sends a macro, an LFO, the envelope, the step sequencer or a modulator to any value of any slot.");
            return;
        }
        const float rowH = 26.0f, y0 = 180.0f;
        const int vis = 9;
        fRouteScroll = std::max(0, std::min(fRouteScroll, int(fNumRoutes) - vis));
        RackEngine* e = engine();
        for (int k = 0; k < vis && fRouteScroll + k < int(fNumRoutes); ++k)
        {
            const int i = fRouteScroll + k;
            const Route& r = fRoutes[i];
            const float y = y0 + float(k) * rowH, cy = y + 11.0f;
            const nulljsfx::ModuleDesc* d = r.slot < int(kSlots) ? slotDesc(uint32_t(r.slot)) : nullptr;

            // source pill with its live value
            char src[24];
            if (r.source >= kSrcMacro1 && r.source < kSrcMacro1 + 8)
                macroLabel(r.source - kSrcMacro1, src, sizeof(src));
            else
                upper(kSourceNames[r.source], src, sizeof(src));
            routePill(c0, cy, 112.0f, src, kHitRouteSource, i);
            const float sv = e ? e->sourceValue(r.source) : 0.0f;
            const bool bi = r.source == kSrcLfo1 || r.source == kSrcLfo2;
            miniBar(c0 + 112.0f - 38.0f, cy, 22.0f, bi ? sv * 0.5f + 0.5f : sv);

            // slot (or the modulator settings)
            char sl[64], mn[40];
            if (r.slot == kModSlot)
                std::snprintf(sl, sizeof(sl), "MODULATORS");
            else
            {
                upper(d ? d->name : "EMPTY", mn, sizeof(mn));
                std::snprintf(sl, sizeof(sl), "%d  %s", r.slot + 1, mn);
            }
            routePill(c1, cy, 128.0f, sl, kHitRouteSlot, i);

            // target value
            char tv[48] = "-";
            if (r.slot == kModSlot && uint32_t(r.value) < kNumModTargets)
                upper(kModTargetNames[r.value], tv, sizeof(tv));
            else if (d && uint32_t(r.value) < d->numSliders)
                upper(d->sliders[r.value].name, tv, sizeof(tv));
            routePill(c2, cy, 122.0f, tv, kHitRouteValue, i);

            // Remap curve
            char cv[16];
            if (r.curve == 0.0f)
                std::snprintf(cv, sizeof(cv), "LINEAR");
            else
                std::snprintf(cv, sizeof(cv), "%+.2f", double(r.curve));
            routePill(c4, cy, 76.0f, cv, kHitRouteCurve, i);

            // depth: a bipolar bar
            const float bx = c3 + 6.0f, bw = 104.0f;
            const bool lit = hovered(kHitRouteDepth, i) || fDragRoute == i;
            beginPath();
            roundedRect(bx, cy - 3.0f, bw, 6.0f, 3.0f);
            fillColor(col(lit ? theme::kTrackHover : theme::kBorder));
            fill();
            const float mid = bx + bw * 0.5f, tx = mid + r.depth * bw * 0.5f;
            if (std::fabs(tx - mid) > 0.25f)
            {
                beginPath();
                rect(std::fmin(mid, tx), cy - 3.0f, std::fabs(tx - mid), 6.0f);
                fillColor(col(theme::kAccent));
                fill();
            }
            beginPath();
            moveTo(mid + 0.5f, cy - 6.0f);
            lineTo(mid + 0.5f, cy - 4.0f);
            strokeColor(col(theme::kMuted));
            strokeWidth(1.0f);
            stroke();
            beginPath();
            circle(tx, cy, 5.0f);
            fillPaint(linearGradient(tx, cy - 5.0f, tx, cy + 5.0f, col(theme::kIconHi), col(theme::kIconLo)));
            fill();
            addHit(bx - 6.0f, y, bw + 12.0f, 22.0f, kHitRouteDepth, i);
            std::snprintf(buf, sizeof(buf), r.depth > 0.0005f ? "+%.0f%%" : "%.0f%%", double(r.depth * 100.0f));
            label(bx + bw + 46.0f, cy, ALIGN_RIGHT, 8.5f, 0.0f, theme::kText, buf);

            // delete
            const float dx = kPanX + kPanW - 24.0f;
            const bool ld = hovered(kHitRouteDelete, i);
            beginPath();
            moveTo(dx - 3.5f, cy - 3.5f); lineTo(dx + 3.5f, cy + 3.5f);
            moveTo(dx + 3.5f, cy - 3.5f); lineTo(dx - 3.5f, cy + 3.5f);
            strokeColor(col(ld ? theme::kText : theme::kMuted));
            strokeWidth(1.2f);
            stroke();
            addHit(dx - 9.0f, y, 18.0f, 22.0f, kHitRouteDelete, i);
        }
        if (int(fNumRoutes) > vis)
        {
            std::snprintf(buf, sizeof(buf), "%d-%d OF %u  (SCROLL)", fRouteScroll + 1, std::min(int(fNumRoutes), fRouteScroll + vis), fNumRoutes);
            label(kPanX + kPanW - 14.0f, 426.0f, ALIGN_RIGHT, 6.5f, 1.2f, theme::kMuted, buf, true);
        }
    }

    void routePill(float x, float cy, float w, const char* text, int kind, int a)
    {
        const bool lit = hovered(kind, a);
        panel(x, cy - 10.5f, w, 21.0f, theme::kBackground, lit ? theme::kTrackHover : theme::kBorder);
        clipLabel(x + 15.0f, cy, ALIGN_LEFT, 7.5f, 0.8f, theme::kText, text, w - 50.0f, true);
        drawArrow(x + 7.0f, cy, -1.0f);
        drawArrow(x + w - 7.0f, cy, 1.0f);
        addHit(x, cy - 10.5f, w, 21.0f, kind, a);
    }

    void miniBar(float x, float cy, float w, float v)
    {
        beginPath();
        rect(x, cy - 1.5f, w, 3.0f);
        fillColor(col(theme::kBorder));
        fill();
        beginPath();
        rect(x, cy - 1.5f, w * clampf(v, 0.0f, 1.0f), 3.0f);
        fillColor(col(theme::kAccent));
        fill();
    }

    // ---- bottom strip ------------------------------------------------------------------------

    static constexpr float kBotY = 444.0f, kBotH = 142.0f;

    int routesFrom(int src) const
    {
        int n = 0;
        for (uint32_t i = 0; i < fNumRoutes; ++i)
            n += fRoutes[i].source == src;
        return n;
    }

    void drawMacros()
    {
        card(14.0f, kBotY, 424.0f, kBotH);
        label(26.0f, kBotY + 15.0f, ALIGN_LEFT, 8.5f, 2.0f, theme::kMuted, "MACROS", true);
        char buf[48];
        std::snprintf(buf, sizeof(buf), "MOD  %u", fNumRoutes);
        button(346.0f, kBotY + 6.0f, 82.0f, 19.0f, buf, kHitModView, 0, fModView);
        button(256.0f, kBotY + 6.0f, 82.0f, 19.0f, fParam[kScenesOn] >= 0.5f ? "SCENES ON" : "SCENES", kHitScenesOpen, 0,
               fPopup == kPopupScenes);
        for (int m = 0; m < 8; ++m)
        {
            const float cx = 22.0f + 25.5f + float(m) * 51.0f;
            macroLabel(m, buf, sizeof(buf));
            knobCell(cx, kBotY + 26.0f, kMacro1 + uint32_t(m), buf, 12.0f, 50.0f, 6.0f, 46.0f, 80.0f);
            const int n = routesFrom(kSrcMacro1 + m);
            // one dot per route from this macro
            for (int k = 0; k < std::min(n, 5); ++k)
            {
                beginPath();
                circle(cx + (float(k) - float(std::min(n, 5) - 1) * 0.5f) * 6.0f, kBotY + 124.0f, 1.8f);
                fillColor(col(theme::kAccent));
                fill();
            }
        }
    }

    void drawLfo(int k, float x)
    {
        const float y = kBotY, w = 160.0f;
        card(x, y, w, kBotH);
        const uint32_t base = k ? kLfo2Rate : kLfo1Rate;
        label(x + 12.0f, y + 15.0f, ALIGN_LEFT, 8.5f, 2.0f, theme::kMuted, k ? "LFO 2" : "LFO 1", true);
        RackEngine* e = engine();
        const int src = k ? kSrcLfo2 : kSrcLfo1;
        const int n = routesFrom(src);
        if (n)
        {
            char buf[16];
            std::snprintf(buf, sizeof(buf), "%d ROUTE%s", n, n > 1 ? "S" : "");
            label(x + w - 12.0f, y + 15.0f, ALIGN_RIGHT, 6.5f, 1.2f, theme::kMuted, buf, true);
        }

        // the waveform with the current phase
        const float wx = x + 10.0f, wy = y + 26.0f, ww = w - 20.0f, wh = 32.0f;
        panel(wx, wy, ww, wh, theme::kBackground, theme::kBorder);
        const int shape = int(std::lround(fParam[base + 2]));
        beginPath();
        const int pts = 64;
        uint32_t seed = 7;
        float held = 0.0f;
        for (int i = 0; i <= pts; ++i)
        {
            const float ph = float(i) / float(pts);
            float v;
            switch (shape)
            {
            case 0: v = std::sin(2.0f * float(M_PI) * ph); break;
            case 1: v = ph < 0.25f ? 4.0f * ph : (ph < 0.75f ? 2.0f - 4.0f * ph : 4.0f * ph - 4.0f); break;
            case 2: v = 2.0f * ph - 1.0f; break;
            case 3: v = 1.0f - 2.0f * ph; break;
            case 4: v = ph < 0.5f ? 1.0f : -1.0f; break;
            default:
                if (i % 8 == 0)
                {
                    seed = seed * 1103515245u + 12345u;
                    held = float((seed >> 16) & 0x7fff) / 16383.5f - 1.0f;
                }
                v = held;
                break;
            }
            const float px = wx + 4.0f + ph * (ww - 8.0f), py = wy + wh * 0.5f - v * (wh * 0.5f - 5.0f);
            if (i == 0)
                moveTo(px, py);
            else
                lineTo(px, py);
        }
        strokeColor(col(theme::kAccent, 0.75f));
        strokeWidth(1.5f);
        lineJoin(ROUND);
        stroke();
        if (e)
        {
            const float ph = e->lfoPhase(k), v = e->sourceValue(src);
            const float px = wx + 4.0f + ph * (ww - 8.0f), py = wy + wh * 0.5f - v * (wh * 0.5f - 5.0f);
            beginPath();
            circle(px, py, 2.8f);
            fillColor(col(theme::kText));
            fill();
        }

        const bool synced = fParam[base + 1] >= 0.5f;
        const int sync = int(std::lround(fParam[base + 1]));
        knobCell(x + 36.0f, y + 64.0f, base, "RATE", 11.0f, 60.0f, 5.0f, 36.0f, 66.0f, synced,
                 synced && sync > 0 && sync < 16 ? kSyncOptions[sync] : nullptr);
        label(x + 108.0f, y + 70.0f, ALIGN_CENTER, 7.0f, 1.2f, theme::kMuted, "SYNC", true);
        selector(x + 108.0f, y + 85.0f, 80.0f, base + 1, nullptr, 19.0f);
        label(x + 108.0f, y + 107.0f, ALIGN_CENTER, 7.0f, 1.2f, theme::kMuted, "SHAPE", true);
        selector(x + 108.0f, y + 122.0f, 80.0f, base + 2, nullptr, 19.0f);
    }

    void drawEnvelope()
    {
        const float x = 782.0f, y = kBotY, w = 164.0f;
        card(x, y, w, kBotH);
        label(x + 12.0f, y + 15.0f, ALIGN_LEFT, 8.5f, 2.0f, theme::kMuted, "ENVELOPE", true);
        RackEngine* e = engine();
        const int n = routesFrom(kSrcEnv);
        if (n)
        {
            char buf[16];
            std::snprintf(buf, sizeof(buf), "%dR", n);
            label(x + w - 62.0f, y + 15.0f, ALIGN_RIGHT, 6.5f, 1.2f, theme::kMuted, buf, true);
        }
        // the 4.0 modulators open from here
        button(x + w - 56.0f, y + 6.0f, 44.0f, 18.0f, "MORE", kHitModsOpen, 0, fPopup == kPopupMods);
        // the follower's level (what the routes get, 0..1)
        const float v = e ? e->sourceValue(kSrcEnv) : 0.0f;
        const float bx = x + 12.0f, bw = w - 24.0f, by = y + 30.0f;
        beginPath();
        roundedRect(bx, by, bw, 6.0f, 3.0f);
        fillColor(col(theme::kBorder));
        fill();
        if (v > 0.002f)
        {
            beginPath();
            roundedRect(bx, by, bw * clampf(v, 0.0f, 1.0f), 6.0f, 3.0f);
            fillColor(col(theme::kAccent));
            fill();
        }
        label(bx, by + 15.0f, ALIGN_LEFT, 6.5f, 1.0f, theme::kSlogan, "INPUT LEVEL", true);
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%.0f%%", double(v * 100.0f));
        label(bx + bw, by + 15.0f, ALIGN_RIGHT, 6.5f, 0.5f, theme::kMuted, buf, true);

        const float cw = (w - 12.0f) / 3.0f;
        knobCell(x + 6.0f + cw * 0.5f, y + 54.0f, kEnvAttack, "ATTACK", 11.0f, cw, 6.0f, 40.0f, 72.0f);
        knobCell(x + 6.0f + cw * 1.5f, y + 54.0f, kEnvRelease, "RELEASE", 11.0f, cw, 6.0f, 40.0f, 72.0f);
        knobCell(x + 6.0f + cw * 2.5f, y + 54.0f, kEnvGain, "GAIN", 11.0f, cw, 6.0f, 40.0f, 72.0f);
    }

    // ---- second strip: step sequencer, lanes and the feedback loop ---------------------------

    static constexpr float kRow2Y = 594.0f, kRow2H = 72.0f;
    static constexpr float kBarsX = 104.0f, kBarsY = kRow2Y + 8.0f, kBarsW = 296.0f, kBarsH = 56.0f;

    void drawSeq()
    {
        const float x = 14.0f, y = kRow2Y, w = 600.0f;
        card(x, y, w, kRow2H);
        label(x + 12.0f, y + 15.0f, ALIGN_LEFT, 8.5f, 2.0f, theme::kMuted, "STEP SEQ", true);
        RackEngine* e = engine();
        char buf[32];
        const int nr = routesFrom(kSrcSeq);
        if (nr)
            std::snprintf(buf, sizeof(buf), "%d ROUTE%s", nr, nr > 1 ? "S" : "");
        else
            std::snprintf(buf, sizeof(buf), "NO ROUTES");
        label(x + 12.0f, y + 31.0f, ALIGN_LEFT, 6.5f, 1.2f, nr ? theme::kMuted : theme::kSlogan, buf, true);
        const int steps = std::max(1, std::min(int(kSeqSteps), int(std::lround(fParam[kSeqLength]))));
        const int cur = e ? e->seqStep() : 0;
        miniBar(x + 12.0f, y + 46.0f, 72.0f, e ? e->sourceValue(kSrcSeq) : 0.0f);
        std::snprintf(buf, sizeof(buf), "STEP %d / %d", std::min(cur, steps - 1) + 1, steps);
        label(x + 12.0f, y + 59.0f, ALIGN_LEFT, 6.5f, 1.0f, theme::kMuted, buf, true);

        // the bars: drawn and edited with the mouse
        const bool lit = hovered(kHitSeqBars, 0) || fSeqDraw;
        panel(kBarsX, kBarsY, kBarsW, kBarsH, theme::kBackground, lit ? theme::kTrackHover : theme::kBorder);
        const float sw = (kBarsW - 8.0f) / float(kSeqSteps), inner = kBarsH - 8.0f;
        for (uint32_t k = 0; k < kSeqSteps; ++k)
        {
            const float bx = kBarsX + 4.0f + float(k) * sw + 1.5f, bw = sw - 3.0f;
            const float v = clampf(fParam[kSeqStep1 + k], 0.0f, 1.0f);
            const bool active = int(k) < steps, now = active && int(k) == cur && e;
            // the slot's track, then the value
            beginPath();
            rect(bx, kBarsY + 4.0f, bw, inner);
            fillColor(col(theme::kCard, active ? 1.0f : 0.4f));
            fill();
            if (v > 0.002f)
            {
                beginPath();
                rect(bx, kBarsY + 4.0f + inner * (1.0f - v), bw, inner * v);
                fillColor(col(now ? theme::kText : theme::kAccent, active ? (now ? 0.95f : 0.7f) : 0.18f));
                fill();
            }
            if (k % 4 == 0 && k) // beat groups
                vline(bx - 2.0f, kBarsY + 4.0f, kBarsY + kBarsH - 4.0f);
        }
        addHit(kBarsX, kBarsY, kBarsW, kBarsH, kHitSeqBars, 0);

        // Steps, Rate (the note when synced), Glide, Sync
        const float top = y + 6.0f;
        knobCell(432.0f, top, kSeqLength, "STEPS", 9.0f, 46.0f, 6.0f, 30.0f, 54.0f);
        const int sync = int(std::lround(fParam[kSeqSync]));
        const bool synced = sync > 0 && sync < 16;
        knobCell(478.0f, top, kSeqRate, "RATE", 9.0f, 46.0f, 6.0f, 30.0f, 54.0f, synced, synced ? kSyncOptions[sync] : nullptr);
        knobCell(524.0f, top, kSeqGlide, "GLIDE", 9.0f, 46.0f, 6.0f, 30.0f, 54.0f);
        label(574.0f, y + 15.0f, ALIGN_CENTER, 7.0f, 1.2f, theme::kMuted, "SYNC", true);
        selector(574.0f, y + 38.0f, 66.0f, kSeqSync, nullptr, 19.0f);
    }

    // sets the step under x (and y) while drawing on the bars
    void drawStep(float x, float y)
    {
        const float sw = (kBarsW - 8.0f) / float(kSeqSteps), inner = kBarsH - 8.0f;
        const int k = int(std::floor((x - kBarsX - 4.0f) / sw));
        if (k < 0 || k >= int(kSeqSteps))
            return;
        const float v = clampf(1.0f - (y - kBarsY - 4.0f) / inner, 0.0f, 1.0f);
        const float q = std::round(v * 100.0f) / 100.0f;
        if (q != fParam[kSeqStep1 + uint32_t(k)])
        {
            setParamGesture(kSeqStep1 + uint32_t(k), q);
            fSeqEdited = true;
        }
    }

    void drawLanesLoop()
    {
        const float x = 622.0f, y = kRow2Y, w = 324.0f;
        card(x, y, w, kRow2H);
        char buf[32];

        // lanes: how many slots run on lane B (or how many lanes run), and the blend
        int onB = 0;
        bool used[kLanes] = {};
        for (uint32_t i = 0; i < kSlots; ++i)
            if (!fIds[i].empty())
            {
                onB += laneOf(i) == kLaneB;
                used[laneOf(i)] = true;
            }
        const int nLanes = 1 + int(used[kLaneB]) + int(used[kLaneC]) + int(used[kLaneD]);
        label(x + 12.0f, y + 15.0f, ALIGN_LEFT, 8.5f, 2.0f, theme::kMuted, "LANES", true);
        if (nLanes > 2 || used[kLaneC] || used[kLaneD])
            std::snprintf(buf, sizeof(buf), "%d LANES", nLanes);
        else if (onB)
            std::snprintf(buf, sizeof(buf), "%d ON B", onB);
        else
            std::snprintf(buf, sizeof(buf), "ONE LANE");
        label(x + 12.0f, y + 31.0f, ALIGN_LEFT, 6.5f, 1.2f, nLanes > 1 ? theme::kMuted : theme::kSlogan, buf, true);
        button(x + 10.0f, y + 42.0f, 58.0f, 18.0f, "LEVELS", kHitLanesOpen, 0, fPopup == kPopupLanes);
        // Lane Mix as how much of lane B is heard
        char mixText[24];
        std::snprintf(mixText, sizeof(mixText), "%d%% B", int(std::lround(fParam[kLaneMix])));
        knobCell(x + 90.0f, y + 6.0f, kLaneMix, "LANE MIX", 9.0f, 56.0f, 6.0f, 30.0f, 54.0f, onB == 0, mixText);
        vline(x + 126.0f, y + 10.0f, y + kRow2H - 10.0f);

        // the feedback loop
        const bool fbOn = fParam[kFeedback] > 0.0f;
        int from, to;
        fbRange(from, to);
        label(x + 138.0f, y + 15.0f, ALIGN_LEFT, 8.5f, 2.0f, theme::kMuted, "LOOP", true);
        if (fbOn)
            std::snprintf(buf, sizeof(buf), from == to ? "SLOT %d" : "SLOTS %d-%d", from + 1, to + 1);
        else
            std::snprintf(buf, sizeof(buf), "OFF");
        fitLabel(x + 138.0f, y + 31.0f, ALIGN_LEFT, 6.5f, 1.2f, fbOn ? theme::kMuted : theme::kSlogan, buf, 36.0f);
        knobCell(x + 206.0f, y + 6.0f, kFeedback, "FEEDBACK", 9.0f, 50.0f, 6.0f, 30.0f, 54.0f);
        std::snprintf(buf, sizeof(buf), "FROM %d", int(std::lround(fParam[kFbFrom])));
        selector(x + 274.0f, y + 22.0f, 84.0f, kFbFrom, buf, 19.0f);
        std::snprintf(buf, sizeof(buf), "TO %d", int(std::lround(fParam[kFbTo])));
        selector(x + 274.0f, y + 50.0f, 84.0f, kFbTo, buf, 19.0f);
    }

    // ---- popups ------------------------------------------------------------------------------

    // the scenes: Scenes on/off, Scene Morph, and Store, Recall, Clear for scenes 1..4
    void drawScenesPopup()
    {
        dim();
        const float w = 520.0f, h = 214.0f, x = (float(kWidth) - w) * 0.5f, y = 250.0f;
        beginPath();
        roundedRect(x + 0.5f, y + 4.0f, w - 1.0f, h - 1.0f, 8.0f);
        fillColor(Color(0, 0, 0, 0.4f));
        fill();
        panel(x, y, w, h, theme::kCard, theme::kTrackHover, 8.0f);
        fPopupHit0 = int(fHits.size());
        addHit(x, y, w, h, kHitPopupBack);
        label(x + 16.0f, y + 20.0f, ALIGN_LEFT, 8.5f, 2.0f, theme::kMuted, "SCENES", true);
        const bool on = fParam[kScenesOn] >= 0.5f;
        button(x + 100.0f, y + 10.0f, 60.0f, 20.0f, on ? "ON" : "OFF", kHitToggle, int(kScenesOn), on);
        button(x + w - 98.0f, y + 9.0f, 82.0f, 22.0f, "CLOSE", kHitPickClose, 0);
        int nu = 0;
        for (uint32_t k = 0; k < kScenes; ++k)
            nu += fScenes[k].used;
        label(x + 16.0f, y + 40.0f, ALIGN_LEFT, 6.5f, 1.2f, theme::kSlogan,
              nu == 0 ? "STORE A SCENE, THEN MORPH MOVES THROUGH THE STORED ONES IN ORDER"
                      : on ? "MORPH PLAYS THE STORED SCENES IN PLACE OF THE KNOBS" : "SCENES ARE OFF: THE KNOBS PLAY", true);
        knobCell(x + 60.0f, y + 60.0f, kSceneMorph, "MORPH", 16.0f, 90.0f, 6.0f, 52.0f, 92.0f, !(on && nu > 0));
        vline(x + 114.0f, y + 56.0f, y + 176.0f);
        const float colW = (w - 128.0f) / float(kScenes);
        // where Morph is: between which stored scenes
        const double pos = double(clampf(fParam[kSceneMorph] / 100.0f, 0.0f, 1.0f)) * double(std::max(0, nu - 1));
        int idx = 0;
        char buf[24];
        for (uint32_t k = 0; k < kScenes; ++k)
        {
            const float cx = x + 120.0f + colW * (float(k) + 0.5f);
            const bool used = fScenes[k].used;
            float weight = 0.0f;
            if (used)
            {
                weight = float(std::max(0.0, 1.0 - std::fabs(pos - double(idx))));
                ++idx;
            }
            std::snprintf(buf, sizeof(buf), "SCENE %u", k + 1);
            label(cx, y + 66.0f, ALIGN_CENTER, 8.0f, 1.5f, used ? theme::kText : theme::kMuted, buf, true);
            label(cx, y + 80.0f, ALIGN_CENTER, 6.0f, 1.2f, theme::kSlogan, used ? "STORED" : "EMPTY", true);
            miniBar(cx - 30.0f, y + 92.0f, 60.0f, on && used ? weight : 0.0f);
            button(cx - 34.0f, y + 104.0f, 68.0f, 20.0f, "STORE", kHitSceneStore, int(k));
            if (!used)
                globalAlpha(0.4f);
            button(cx - 34.0f, y + 128.0f, 68.0f, 20.0f, "RECALL", kHitSceneRecall, int(k));
            button(cx - 34.0f, y + 152.0f, 68.0f, 20.0f, "CLEAR", kHitSceneClear, int(k));
            globalAlpha(1.0f);
        }
        label(x + 16.0f, y + h - 18.0f, ALIGN_LEFT, 6.5f, 1.2f, theme::kSlogan,
              "A SCENE HOLDS EVERY SLOT'S MIX AND VALUES AND THE MACROS. RECALL COPIES ONE TO THE KNOBS.", true);
    }

    // the 4.0 modulators: Random, Follower, Pitch and ADSR, each with its live value
    void modHead(float x, float y, float w, int src, const char* title, const char* what)
    {
        RackEngine* e = engine();
        label(x, y, ALIGN_LEFT, 8.0f, 1.5f, theme::kText, title, true);
        const int n = routesFrom(src);
        char buf[24];
        if (n)
            std::snprintf(buf, sizeof(buf), "%d ROUTE%s", n, n > 1 ? "S" : "");
        else
            std::snprintf(buf, sizeof(buf), "NO ROUTES");
        label(x + w, y, ALIGN_RIGHT, 6.0f, 1.2f, n ? theme::kMuted : theme::kSlogan, buf, true);
        label(x, y + 14.0f, ALIGN_LEFT, 6.0f, 1.0f, theme::kSlogan, what, true);
        miniBar(x, y + 26.0f, w, e ? e->sourceValue(src) : 0.0f);
    }

    void drawModsPopup()
    {
        dim();
        const float w = 900.0f, h = 304.0f, x = (float(kWidth) - w) * 0.5f, y = 200.0f;
        beginPath();
        roundedRect(x + 0.5f, y + 4.0f, w - 1.0f, h - 1.0f, 8.0f);
        fillColor(Color(0, 0, 0, 0.4f));
        fill();
        panel(x, y, w, h, theme::kCard, theme::kTrackHover, 8.0f);
        fPopupHit0 = int(fHits.size());
        addHit(x, y, w, h, kHitPopupBack);
        label(x + 16.0f, y + 20.0f, ALIGN_LEFT, 8.5f, 2.0f, theme::kMuted, "MODULATORS", true);
        button(x + w - 98.0f, y + 9.0f, 82.0f, 22.0f, "CLOSE", kHitPickClose, 0);
        const float top = y + 48.0f, kw = 66.0f;
        // Random
        float cx = x + 16.0f;
        modHead(cx, top, 136.0f, kSrcRand, "RANDOM", "SMOOTH RANDOM, 0..1");
        knobCell(cx + kw * 0.5f, top + 40.0f, kRandRate, "RATE", 11.0f, kw, 6.0f, 40.0f, 72.0f);
        knobCell(cx + kw * 1.5f, top + 40.0f, kRandSmooth, "SMOOTH", 11.0f, kw, 6.0f, 40.0f, 72.0f);
        vline(cx + 150.0f, top - 6.0f, top + 130.0f);
        // Follower
        cx += 164.0f;
        modHead(cx, top, 206.0f, kSrcFollow, "FOLLOWER", "THE LEVEL AFTER A SLOT");
        char buf[24];
        std::snprintf(buf, sizeof(buf), "AFTER SLOT %d", int(std::lround(fParam[kFollowSlot])));
        selector(cx + 103.0f, top + 48.0f, 120.0f, kFollowSlot, buf, 19.0f);
        knobCell(cx + kw * 0.5f + 4.0f, top + 60.0f, kFollowAttack, "ATTACK", 10.0f, kw, 6.0f, 36.0f, 64.0f);
        knobCell(cx + kw * 1.5f + 4.0f, top + 60.0f, kFollowRelease, "RELEASE", 10.0f, kw, 6.0f, 36.0f, 64.0f);
        knobCell(cx + kw * 2.5f + 4.0f, top + 60.0f, kFollowGain, "GAIN", 10.0f, kw, 6.0f, 36.0f, 64.0f);
        vline(cx + 220.0f, top - 6.0f, top + 130.0f);
        // Pitch
        cx += 234.0f;
        modHead(cx, top, 136.0f, kSrcPitch, "PITCH", "LOW 0 .. HIGH 1 (LOG)");
        knobCell(cx + kw * 0.5f, top + 40.0f, kPitchLow, "LOW", 11.0f, kw, 6.0f, 40.0f, 72.0f);
        knobCell(cx + kw * 1.5f, top + 40.0f, kPitchHigh, "HIGH", 11.0f, kw, 6.0f, 40.0f, 72.0f);
        vline(cx + 150.0f, top - 6.0f, top + 130.0f);
        // ADSR
        cx += 164.0f;
        const float aw = x + w - 16.0f - cx;
        modHead(cx, top, aw, kSrcAdsr, "ADSR",
                fParam[kAdsrTrigger] < 0.5f ? "GATED BY THE INPUT ABOVE THRESHOLD"
                                            : (fParam[kAdsrTrigger] < 1.5f ? "GATED BY MIDI NOTES"
                                                                           : "GATED BY MIDI NOTES OR THE INPUT"));
        const float akw = aw / 5.0f;
        knobCell(cx + akw * 0.5f, top + 40.0f, kAdsrAttack, "ATTACK", 11.0f, akw, 6.0f, 40.0f, 72.0f);
        knobCell(cx + akw * 1.5f, top + 40.0f, kAdsrDecay, "DECAY", 11.0f, akw, 6.0f, 40.0f, 72.0f);
        knobCell(cx + akw * 2.5f, top + 40.0f, kAdsrSustain, "SUSTAIN", 11.0f, akw, 6.0f, 40.0f, 72.0f);
        knobCell(cx + akw * 3.5f, top + 40.0f, kAdsrRelease, "RELEASE", 11.0f, akw, 6.0f, 40.0f, 72.0f);
        knobCell(cx + akw * 4.5f, top + 40.0f, kAdsrThreshold, "THRESH", 11.0f, akw, 6.0f, 40.0f, 72.0f);
        // MIDI (4.0): the sources the Rack's MIDI input feeds, with the channel, the CC and the
        // ADSR's trigger
        hline(x + 16.0f, x + w - 16.0f, top + 136.0f, theme::kBorder);
        const float my = top + 150.0f;
        static const int kMidiSrc[] = { kSrcNote, kSrcVelocity, kSrcGate, kSrcModWheel, kSrcPressure, kSrcBend, kSrcCC };
        static const char* const kMidiTitle[] = { "NOTE", "VELOCITY", "GATE", "MOD WHEEL", "PRESSURE", "PITCH BEND", "CC" };
        static const char* const kMidiWhat[] = { "LAST NOTE, 0..127", "OF THE LAST NOTE", "WHILE A NOTE IS HELD",
                                                 "CC 1", "CHANNEL OR KEY", "-1..1", "THE CC BELOW" };
        RackEngine* e = engine();
        for (int k = 0; k < 7; ++k)
        {
            const float mx = x + 16.0f + float(k) * 96.0f, mw = 84.0f;
            const int src = kMidiSrc[k];
            label(mx, my, ALIGN_LEFT, 7.5f, 1.5f, theme::kText, kMidiTitle[k], true);
            label(mx, my + 14.0f, ALIGN_LEFT, 5.5f, 1.0f, theme::kSlogan, kMidiWhat[k], true);
            float v = e ? e->sourceValue(src) : 0.0f;
            if (src == kSrcBend)
                v = (v + 1.0f) * 0.5f;
            miniBar(mx, my + 26.0f, mw, v);
            const int n = routesFrom(src);
            char rb[24];
            std::snprintf(rb, sizeof(rb), n ? "%d ROUTE%s" : "NO ROUTES", n, n > 1 ? "S" : "");
            label(mx, my + 40.0f, ALIGN_LEFT, 5.5f, 1.0f, n ? theme::kMuted : theme::kSlogan, rb, true);
        }
        {
            const float mx = x + 16.0f + 7.0f * 96.0f;
            label(mx, my, ALIGN_LEFT, 6.5f, 1.2f, theme::kMuted, "CHANNEL", true);
            selector(mx + 44.0f, my + 22.0f, 88.0f, kMidiChannel, nullptr, 19.0f);
            label(mx, my + 44.0f, ALIGN_LEFT, 6.5f, 1.2f, theme::kMuted, "ADSR TRIGGER", true);
            selector(mx + 44.0f, my + 66.0f, 88.0f, kAdsrTrigger, nullptr, 19.0f);
            knobCell(mx + 140.0f, my - 6.0f, kMidiCC, "CC", 11.0f, 66.0f, 6.0f, 40.0f, 72.0f);
        }
        label(x + 16.0f, y + h - 18.0f, ALIGN_LEFT, 6.5f, 1.2f, theme::kSlogan,
              "SEND THEM IN THE ROUTES VIEW (MOD). A ROUTE TO MODULATORS MOVES A MODULATOR'S OWN SETTING. MIDI COMES FROM THE TRACK.", true);
    }

    // the split into up to 5 bands: Split Bands, the crossovers, Solo and Bypass of each band
    void drawBandsPopup()
    {
        dim();
        const float w = 560.0f, h = 234.0f, x = (float(kWidth) - w) * 0.5f, y = 250.0f;
        beginPath();
        roundedRect(x + 0.5f, y + 4.0f, w - 1.0f, h - 1.0f, 8.0f);
        fillColor(Color(0, 0, 0, 0.4f));
        fill();
        panel(x, y, w, h, theme::kCard, theme::kTrackHover, 8.0f);
        fPopupHit0 = int(fHits.size());
        addHit(x, y, w, h, kHitPopupBack);
        label(x + 16.0f, y + 20.0f, ALIGN_LEFT, 8.5f, 2.0f, theme::kMuted, "SPLIT BANDS", true);
        button(x + w - 98.0f, y + 9.0f, 82.0f, 22.0f, "CLOSE", kHitPickClose, 0);
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%d BANDS", splitBands());
        selector(x + 200.0f, y + 20.0f, 92.0f, kSplitBands, buf);
        bool used[kMaxBands] = {};
        for (uint32_t i = 0; i < kSlots; ++i)
            if (!fIds[i].empty() && bandOf(i) >= 4)
                used[bandOf(i) - 4] = true;
        const int nb = splitBands();
        label(x + 16.0f, y + 40.0f, ALIGN_LEFT, 6.5f, 1.2f, theme::kSlogan,
              "A SLOT ON BAND 1..5 RUNS ON THAT BAND ONLY; THE REST PASSES BESIDE IT", true);
        const float colW = (w - 24.0f) / float(kMaxBands);
        for (uint32_t b = 0; b < kMaxBands; ++b)
        {
            const float cx = x + 12.0f + colW * (float(b) + 0.5f);
            const bool on = int(b) < nb;
            if (!on)
                globalAlpha(0.4f);
            std::snprintf(buf, sizeof(buf), "BAND %u", b + 1);
            label(cx, y + 64.0f, ALIGN_CENTER, 8.0f, 1.5f, on && used[b] ? theme::kText : theme::kMuted, buf, true);
            std::snprintf(buf, sizeof(buf), used[b] && on ? "IN USE" : "-");
            label(cx, y + 78.0f, ALIGN_CENTER, 6.0f, 1.2f, theme::kSlogan, buf, true);
            const uint32_t ps = kBandSolo1 + b, pb = kBandBypass1 + b;
            button(cx - 46.0f, y + 94.0f, 44.0f, 20.0f, "SOLO", kHitToggle, int(ps), fParam[ps] >= 0.5f);
            button(cx + 2.0f, y + 94.0f, 44.0f, 20.0f, "BYPASS", kHitToggle, int(pb), fParam[pb] >= 0.5f);
            globalAlpha(1.0f);
            if (b > 0)
            {
                const float vx = x + 12.0f + colW * float(b);
                vline(vx, y + 56.0f, y + 120.0f);
                // the crossover between band b and b + 1, below the line between them
                if (int(b) < nb)
                {
                    std::snprintf(buf, sizeof(buf), "SPLIT %u", b);
                    knobCell(vx, y + 128.0f, kSplitFreq1 + b - 1, buf, 11.0f, 72.0f, 6.0f, 34.0f, 62.0f);
                }
            }
        }
        label(x + 16.0f, y + 216.0f, ALIGN_LEFT, 6.5f, 1.2f, theme::kSlogan,
              "PICK A SLOT'S BAND IN ITS PANEL. SOLO AND BYPASS ACT WHILE A SLOT RUNS ON A BAND.", true);
    }

    // the lane levels: Gain, Pan, Mute and Solo of lanes A to D (they act once a second lane runs)
    void drawLanesPopup()
    {
        dim();
        const float w = 456.0f, h = 220.0f, x = (float(kWidth) - w) * 0.5f, y = 300.0f;
        beginPath();
        roundedRect(x + 0.5f, y + 4.0f, w - 1.0f, h - 1.0f, 8.0f);
        fillColor(Color(0, 0, 0, 0.4f));
        fill();
        panel(x, y, w, h, theme::kCard, theme::kTrackHover, 8.0f);
        fPopupHit0 = int(fHits.size());
        addHit(x, y, w, h, kHitPopupBack);
        label(x + 16.0f, y + 20.0f, ALIGN_LEFT, 8.5f, 2.0f, theme::kMuted, "LANE LEVELS", true);
        button(x + w - 98.0f, y + 9.0f, 82.0f, 22.0f, "CLOSE", kHitPickClose, 0);
        bool used[kLanes] = {};
        for (uint32_t i = 0; i < kSlots; ++i)
            if (!fIds[i].empty())
                used[laneOf(i)] = true;
        const bool many = used[kLaneB] || used[kLaneC] || used[kLaneD];
        label(x + 16.0f, y + 36.0f, ALIGN_LEFT, 6.5f, 1.2f, theme::kSlogan,
              many ? "LANE A ALWAYS RUNS" : "ONE LANE: THESE ACT ONCE A SECOND LANE RUNS", true);
        static const char* const names[] = { "LANE A", "LANE B", "LANE C", "LANE D" };
        const float colW = (w - 24.0f) / float(kLanes);
        for (uint32_t l = 0; l < kLanes; ++l)
        {
            const float cx = x + 12.0f + colW * (float(l) + 0.5f);
            const bool on = l == kLaneA || used[l];
            label(cx, y + 60.0f, ALIGN_CENTER, 8.0f, 1.5f, on ? theme::kText : theme::kMuted, names[l], true);
            knobCell(cx - 26.0f, y + 70.0f, kLaneGain1 + l, "GAIN", 11.0f, 52.0f, 6.0f, 34.0f, 62.0f, !on);
            knobCell(cx + 26.0f, y + 70.0f, kLanePan1 + l, "PAN", 11.0f, 52.0f, 6.0f, 34.0f, 62.0f, !on);
            const uint32_t pm = kLaneMute1 + l, ps = kLaneSolo1 + l;
            button(cx - 46.0f, y + 150.0f, 44.0f, 20.0f, "MUTE", kHitToggle, int(pm), fParam[pm] >= 0.5f);
            button(cx + 2.0f, y + 150.0f, 44.0f, 20.0f, "SOLO", kHitToggle, int(ps), fParam[ps] >= 0.5f);
            if (l > 0)
                vline(x + 12.0f + colW * float(l), y + 54.0f, y + 176.0f);
        }
        label(x + 16.0f, y + 200.0f, ALIGN_LEFT, 6.5f, 1.2f, theme::kSlogan,
              "PICK A SLOT'S LANE IN ITS PANEL. THE LANES SHARE THE OUTPUT; LANE MIX SPLITS A AND B'S SHARE.", true);
    }

    void dim()
    {
        beginPath();
        rect(0, 0, kWidth, kHeight);
        fillColor(Color(0, 0, 0, 0.55f));
        fill();
    }

    void drawModulePicker()
    {
        dim();
        const float x = 40.0f, y = 62.0f, w = 880.0f, h = 516.0f;
        beginPath();
        roundedRect(x + 0.5f, y + 4.0f, w - 1.0f, h - 1.0f, 8.0f);
        fillColor(Color(0, 0, 0, 0.4f));
        fill();
        panel(x, y, w, h, theme::kCard, theme::kTrackHover, 8.0f);
        addHit(x, y, w, h, kHitPopupBack);
        char buf[64];
        std::snprintf(buf, sizeof(buf), "SLOT %d", fPickSlot + 1);
        label(x + 18.0f, y + 20.0f, ALIGN_LEFT, 7.5f, 1.5f, theme::kMuted, buf, true);
        label(x + 74.0f, y + 20.0f, ALIGN_LEFT, 12.0f, 1.5f, theme::kText, "CHOOSE A MODULE", true);
        const bool has = fPickSlot >= 0 && !fIds[fPickSlot].empty();
        if (has)
            button(x + w - 200.0f, y + 9.0f, 90.0f, 22.0f, "REMOVE", kHitPick, -1);
        button(x + w - 100.0f, y + 9.0f, 82.0f, 22.0f, "CLOSE", kHitPickClose, 0);
        hline(x + 12.0f, x + w - 12.0f, y + 40.0f, theme::kBorder);

        RackEngine* e = engine();
        if (!e)
            return;
        static const char* const cats[] = { "One Slider", "Essentials", "Advanced" };
        // columns sized by how many modules each category has
        int counts[3] = {};
        for (uint32_t i = 0; i < e->numModules(); ++i)
            for (int c = 0; c < 3; ++c)
                counts[c] += std::strcmp(e->modules()[i]->category, cats[c]) == 0;
        const float itemH = 17.0f, top = y + 72.0f;
        const int perCol = int((y + h - 14.0f - top) / itemH);
        int cols[3], totalCols = 0;
        for (int c = 0; c < 3; ++c)
        {
            cols[c] = std::max(1, (counts[c] + perCol - 1) / perCol);
            totalCols += cols[c];
        }
        const float gap = 14.0f, colW = (w - 36.0f - gap * 2.0f) / float(totalCols);
        float cx = x + 18.0f;
        for (int c = 0; c < 3; ++c)
        {
            char cat[24];
            upper(cats[c], cat, sizeof(cat));
            label(cx + 4.0f, y + 56.0f, ALIGN_LEFT, 7.5f, 2.0f, theme::kMuted, cat, true);
            std::snprintf(buf, sizeof(buf), "%d", counts[c]);
            label(cx + colW * float(cols[c]) - 8.0f, y + 56.0f, ALIGN_RIGHT, 7.0f, 1.0f, theme::kSlogan, buf, true);
            hline(cx, cx + colW * float(cols[c]) - 4.0f, y + 64.0f, theme::kBorder);
            int k = 0;
            for (uint32_t i = 0; i < e->numModules(); ++i)
            {
                const nulljsfx::ModuleDesc* d = e->modules()[i];
                if (std::strcmp(d->category, cats[c]) != 0)
                    continue;
                const float ix = cx + colW * float(k / perCol), iy = top + float(k % perCol) * itemH;
                const bool cur = has && fIds[fPickSlot] == d->id, lit = hovered(kHitPick, int(i));
                if (cur || lit)
                    panel(ix, iy, colW - 6.0f, itemH - 1.0f, cur ? kSelFill : theme::kBackground, theme::kTrackHover, 3.0f);
                clipLabel(ix + 7.0f, iy + itemH * 0.5f, ALIGN_LEFT, 8.5f, 0.2f, cur || lit ? theme::kText : 0xc8c8c8, d->name,
                          colW - 16.0f, false);
                addHit(ix, iy, colW - 6.0f, itemH - 1.0f, kHitPick, int(i));
                ++k;
            }
            cx += colW * float(cols[c]) + gap;
        }
    }

    void drawPresetList()
    {
        dim();
        // 2026-12-05: + Mastering, the track mastering presets
        static const char* const cats[] = { "Chain", "Routing", "Macro", "Mastering" };
        static const char* const titles[] = { "CHAINS", "ROUTING", "MACROS", "MASTERING" };
        constexpr int kGroups = 4;
        const float x = 24.0f, y = 100.0f, itemH = 19.0f, head = 66.0f, minColW = 150.0f, maxColW = 178.0f;
        int counts[kGroups] = {};
        for (uint32_t i = 0; i < kNumPresets; ++i)
            for (int c = 0; c < kGroups; ++c)
                counts[c] += std::strcmp(kPresets[i].category, cats[c]) == 0;
        // as few rows as fit: a group takes as many columns as it needs, the columns stay at least
        // minColW wide while the window has room (beyond that they narrow and the names clip)
        const float room = float(kWidth) - x - 24.0f - 24.0f;
        const int maxRows = std::max(1, int((float(kHeight) - 16.0f - y - head) / itemH));
        int rows = 1, cols[kGroups] = { 1, 1, 1, 1 }, totalCols = kGroups;
        for (rows = 1; rows <= maxRows; ++rows)
        {
            totalCols = 0;
            for (int c = 0; c < kGroups; ++c)
            {
                cols[c] = std::max(1, (counts[c] + rows - 1) / rows);
                totalCols += cols[c];
            }
            if (float(totalCols) * minColW <= room || rows == maxRows)
                break;
        }
        const float colW = std::min(maxColW, room / float(totalCols));
        const float w = 24.0f + colW * float(totalCols), h = head + 8.0f + float(rows) * itemH;
        beginPath();
        roundedRect(x + 0.5f, y + 4.0f, w - 1.0f, h - 1.0f, 8.0f);
        fillColor(Color(0, 0, 0, 0.4f));
        fill();
        panel(x, y, w, h, theme::kCard, theme::kTrackHover, 8.0f);
        addHit(x, y, w, h, kHitPopupBack);
        const int cur = presetIndex();
        // Init on its own line
        presetItem(x + 12.0f, y + 10.0f, 170.0f, itemH, 0, cur == 0);
        label(x + w - 16.0f, y + 20.0f, ALIGN_RIGHT, 6.5f, 1.2f, theme::kSlogan, "ALSO IN THE HOST'S PRESET MENU", true);
        float cx = x + 12.0f;
        char buf[16];
        for (int c = 0; c < kGroups; ++c)
        {
            const float gw = colW * float(cols[c]);
            label(cx + 6.0f, y + 44.0f, ALIGN_LEFT, 7.5f, 2.0f, theme::kMuted, titles[c], true);
            std::snprintf(buf, sizeof(buf), "%d", counts[c]);
            label(cx + gw - 12.0f, y + 44.0f, ALIGN_RIGHT, 7.0f, 1.0f, theme::kSlogan, buf, true);
            hline(cx, cx + gw - 8.0f, y + 52.0f, theme::kBorder);
            int k = 0;
            for (uint32_t i = 0; i < kNumPresets; ++i)
                if (std::strcmp(kPresets[i].category, cats[c]) == 0)
                {
                    presetItem(cx + colW * float(k / rows), y + 58.0f + float(k % rows) * itemH, colW - 8.0f, itemH, int(i),
                               int(i) == cur);
                    ++k;
                }
            cx += gw;
        }
    }

    void presetItem(float x, float y, float w, float h, int i, bool cur)
    {
        const bool lit = hovered(kHitPresetPick, i);
        if (cur || lit)
            panel(x, y, w, h - 1.0f, cur ? kSelFill : theme::kBackground, theme::kTrackHover, 3.0f);
        clipLabel(x + 7.0f, y + h * 0.5f, ALIGN_LEFT, 8.5f, 0.2f, cur || lit ? theme::kText : 0xc8c8c8, kPresets[i].name,
                  w - 12.0f, false);
        addHit(x, y, w, h - 1.0f, kHitPresetPick, i);
    }

    // ---- interaction -------------------------------------------------------------------------

    int hitAt(float x, float y) const
    {
        // popups take everything; else the last drawn (topmost) area wins
        for (int i = int(fHits.size()) - 1; i >= 0; --i)
            if (fHits[i].contains(x, y))
                return i;
        return -1;
    }

    bool onMouse(const MouseEvent& ev) override
    {
        const float s = uiScale();
        const float x = float(ev.pos.getX()) / s, y = float(ev.pos.getY()) / s;
        if (!ev.press)
        {
            if (ev.button != 1)
                return false;
            if (fDragParam >= 0)
            {
                editParameter(uint32_t(fDragParam), false);
                fDragParam = -1;
            }
            if (fDragRoute >= 0)
            {
                fDragRoute = -1;
                markEdited();
            }
            if (fSeqDraw)
            {
                fSeqDraw = false;
                if (fSeqEdited)
                    markEdited();
                fSeqEdited = false;
            }
            if (fSlotDrag >= 0)
            {
                if (fSlotDragging)
                    moveSlot(uint32_t(fSlotDrag), uint32_t(dropIndex()));
                fSlotDrag = -1;
                fSlotDragging = false;
            }
            repaint();
            return true;
        }
        if (ev.button != 1)
            return false;
        const int hi = hitAt(x, y);
        const Hit h = hi >= 0 ? fHits[hi] : Hit { 0, 0, 0, 0, kHitNone, 0 };
        const bool dbl = fLastClickTime != 0 && ev.time - fLastClickTime < 350 && fLastClickKind == h.kind && fLastClickA == h.a;
        fLastClickTime = ev.time;
        fLastClickKind = h.kind;
        fLastClickA = h.a;

        if (fPopup != kPopupNone)
        {
            const bool inside = h.kind != kHitNone;
            if (fPopup == kPopupModules && h.kind == kHitPick)
            {
                RackEngine* e = engine();
                if (h.a < 0)
                    setModule(uint32_t(fPickSlot), "");
                else if (e && uint32_t(h.a) < e->numModules())
                    setModule(uint32_t(fPickSlot), e->modules()[h.a]->id);
                fSel = fPickSlot;
                fPage = 0;
                fModView = false;
                fPopup = kPopupNone;
            }
            else if (fPopup == kPopupPresets && h.kind == kHitPresetPick)
            {
                applyPreset(uint32_t(h.a));
                fPopup = kPopupNone;
            }
            else if ((fPopup == kPopupLanes || fPopup == kPopupBands || fPopup == kPopupMods || fPopup == kPopupScenes) && hi >= fPopupHit0 &&
                     (h.kind == kHitKnob || h.kind == kHitToggle || h.kind == kHitSelect || h.kind == kHitSceneStore ||
                      h.kind == kHitSceneRecall || h.kind == kHitSceneClear))
                ; // handled below, like the panel's own controls
            else
            {
                if (h.kind == kHitPickClose || !inside)
                    fPopup = kPopupNone;
                repaint();
                return true;
            }
        }

        switch (h.kind)
        {
        case kHitKnob:
            if (dbl)
            {
                setParamGesture(uint32_t(h.a), defaultOf(uint32_t(h.a)));
                fLastClickTime = 0;
                break;
            }
            fDragParam = h.a;
            fDragX = x;
            fDragY = y;
            fDragPos = knobPos(uint32_t(h.a));
            editParameter(uint32_t(h.a), true);
            fEditFrame[h.a] = fFrame;
            break;
        case kHitSelect:
            stepParam(uint32_t(h.a), x < h.x + h.w * 0.5f ? -1 : 1, true);
            break;
        case kHitLane:
            setLane(uint32_t(h.a), (laneOf(uint32_t(h.a)) + (x < h.x + h.w * 0.5f ? -1 : 1) + int(kLanes)) % int(kLanes));
            break;
        case kHitLanesOpen:
            fPopup = kPopupLanes;
            break;
        case kHitBand:
            setBand(uint32_t(h.a), (bandOf(uint32_t(h.a)) + (x < h.x + h.w * 0.5f ? -1 : 1) + 4 + splitBands()) % (4 + splitBands()));
            break;
        case kHitBandsOpen:
            fPopup = kPopupBands;
            break;
        case kHitModsOpen:
            fPopup = kPopupMods;
            break;
        case kHitScenesOpen:
            fPopup = kPopupScenes;
            break;
        case kHitSceneStore:
            storeScene(uint32_t(h.a));
            break;
        case kHitSceneRecall:
            recallScene(uint32_t(h.a));
            break;
        case kHitSceneClear:
            clearScene(uint32_t(h.a));
            break;
        case kHitToggle:
            setParamGesture(uint32_t(h.a), fParam[h.a] >= 0.5f ? 0.0f : 1.0f);
            break;
        case kHitSlot:
            fSel = h.a;
            fModView = false;
            fPage = 0;
            fSlotDrag = h.a;
            fSlotDragY0 = y;
            fSlotDragY = y;
            fSlotDragging = false;
            if (dbl)
            {
                fPickSlot = h.a;
                fPopup = kPopupModules;
                fSlotDrag = -1;
            }
            break;
        case kHitAddModule:
            fSel = h.a;
            fPickSlot = h.a;
            fPopup = kPopupModules;
            break;
        case kHitSlotOn:
        {
            const uint32_t p = slotParam(uint32_t(h.a), kSlotOn);
            setParamGesture(p, fParam[p] >= 0.5f ? 0.0f : 1.0f);
            break;
        }
        case kHitSlotUp:
            if (h.a > 0)
                moveSlot(uint32_t(h.a), uint32_t(h.a - 1));
            break;
        case kHitSlotDown:
            if (h.a + 1 < int(kSlots))
                moveSlot(uint32_t(h.a), uint32_t(h.a + 1));
            break;
        case kHitPresetPrev:
        case kHitPresetNext:
        {
            const int cur = presetIndex();
            const int dir = h.kind == kHitPresetNext ? 1 : -1;
            const int n = int(kNumPresets);
            applyPreset(uint32_t(((cur < 0 ? (dir > 0 ? -1 : 0) : cur) + dir + n) % n));
            break;
        }
        case kHitPresetOpen:
            fPopup = kPopupPresets;
            break;
        case kHitLufsTarget:
            stepLufsTarget(x < h.x + h.w * 0.5f ? -1 : 1);
            break;
        case kHitLufsReset:
            if (RackPluginBase* p = plugin())
                p->resetLoudness();
            break;
        case kHitAssist:
            assistToggle();
            break;
        case kHitCompare:
            setParamGesture(kCompare, std::lround(fParam[kCompare]) == 1 ? 0.0f : 1.0f);
            break;
        case kHitReference:
            setParamGesture(kCompare, std::lround(fParam[kCompare]) == 2 ? 0.0f : 2.0f);
            break;
        case kHitTab:
            fPage = h.a;
            break;
        case kHitModView:
            fModView = !fModView;
            break;
        case kHitModuleView:
            fModView = false;
            break;
        case kHitRouteAdd:
            addRoute();
            break;
        case kHitRouteSource:
        case kHitRouteSlot:
        case kHitRouteValue:
        case kHitRouteCurve:
            stepRoute(h.kind, h.a, x < h.x + h.w * 0.5f ? -1 : 1);
            break;
        case kHitRouteDepth:
            if (dbl)
            {
                fRoutes[h.a].depth = 0.0f;
                sendRoutes();
                fLastClickTime = 0;
                break;
            }
            fDragRoute = h.a;
            fDragX = x;
            fDragY = y;
            fDragPos = fRoutes[h.a].depth;
            break;
        case kHitRouteDelete:
            deleteRoute(h.a);
            break;
        case kHitSeqBars:
            fSeqDraw = true;
            fSeqEdited = false;
            drawStep(x, y);
            break;
        default:
            return false;
        }
        repaint();
        return true;
    }

    void stepRoute(int kind, int i, int dir)
    {
        if (i < 0 || i >= int(fNumRoutes))
            return;
        Route& r = fRoutes[i];
        if (kind == kHitRouteSource)
            r.source = (r.source + dir + kNumSources) % kNumSources;
        else if (kind == kHitRouteSlot)
        {
            // the slots with a module, then the modulator settings (position kModSlot)
            int s = r.slot;
            for (int k = 0; k <= int(kSlots); ++k)
            {
                s = ((s + dir) % (int(kSlots) + 1) + int(kSlots) + 1) % (int(kSlots) + 1);
                if (s == kModSlot || slotDesc(uint32_t(s)))
                    break;
            }
            if (s == r.slot)
                return;
            r.slot = s;
            const nulljsfx::ModuleDesc* d = s < int(kSlots) ? slotDesc(uint32_t(s)) : nullptr;
            if (s == kModSlot ? uint32_t(r.value) >= kNumModTargets : (d && uint32_t(r.value) >= d->numSliders))
                r.value = 0;
        }
        else if (kind == kHitRouteCurve)
            r.curve = clampf(std::round((r.curve + float(dir) * 0.25f) * 4.0f) / 4.0f, -1.0f, 1.0f);
        else
        {
            int n = int(kNumModTargets);
            if (r.slot != kModSlot)
            {
                const nulljsfx::ModuleDesc* d = slotDesc(uint32_t(r.slot));
                if (!d)
                    return;
                n = int(std::min<uint32_t>(d->numSliders, kValues));
            }
            r.value = (r.value + dir + n) % n;
        }
        sendRoutes();
        markEdited();
    }

    bool onMotion(const MotionEvent& ev) override
    {
        const float s = uiScale();
        const float x = float(ev.pos.getX()) / s, y = float(ev.pos.getY()) / s;
        const int h = hitAt(x, y);
        if (h != fHover)
        {
            fHover = h;
            repaint();
        }
        const bool fine = (ev.mod & (kModifierControl | kModifierShift)) != 0;
        if (fDragParam >= 0)
        {
            const float mv = (x - fDragX) + (fDragY - y);
            fDragX = x;
            fDragY = y;
            fDragPos = clampf(fDragPos + mv / 200.0f * (fine ? 0.1f : 1.0f), 0.0f, 1.0f);
            setParam(uint32_t(fDragParam), fromKnobPos(uint32_t(fDragParam), fDragPos));
            return true;
        }
        if (fDragRoute >= 0 && fDragRoute < int(fNumRoutes))
        {
            const float mv = (x - fDragX) + (fDragY - y);
            fDragX = x;
            fDragY = y;
            fDragPos = clampf(fDragPos + mv / 62.0f * (fine ? 0.1f : 1.0f), -1.0f, 1.0f);
            const float d = std::round(fDragPos * 100.0f) / 100.0f;
            if (d != fRoutes[fDragRoute].depth)
            {
                fRoutes[fDragRoute].depth = d;
                sendRoutes();
            }
            repaint();
            return true;
        }
        if (fSeqDraw)
        {
            drawStep(clampf(x, kBarsX + 4.0f, kBarsX + kBarsW - 4.01f), y);
            return true;
        }
        if (fSlotDrag >= 0)
        {
            fSlotDragY = y;
            if (!fSlotDragging && std::fabs(y - fSlotDragY0) > 6.0f)
                fSlotDragging = true;
            repaint();
            return true;
        }
        return false;
    }

    bool onScroll(const ScrollEvent& ev) override
    {
        const float s = uiScale();
        const float x = float(ev.pos.getX()) / s, y = float(ev.pos.getY()) / s;
        const float d = float(ev.delta.getY()) + float(ev.delta.getX());
        if (d == 0.0f || (fPopup != kPopupNone && fPopup != kPopupLanes && fPopup != kPopupBands && fPopup != kPopupMods && fPopup != kPopupScenes))
            return false;
        const int dir = d > 0.0f ? 1 : -1;
        const int hi = hitAt(x, y);
        if ((fPopup == kPopupLanes || fPopup == kPopupBands || fPopup == kPopupMods || fPopup == kPopupScenes) && hi < fPopupHit0)
            return false;
        if (hi >= 0)
        {
            const Hit& h = fHits[hi];
            if (h.kind == kHitKnob)
            {
                stepParam(uint32_t(h.a), dir, false);
                return true;
            }
            if (h.kind == kHitSelect)
            {
                stepParam(uint32_t(h.a), dir, false);
                return true;
            }
            if (h.kind == kHitLane)
            {
                setLane(uint32_t(h.a), laneOf(uint32_t(h.a)) + dir);
                return true;
            }
            if (h.kind == kHitBand)
            {
                setBand(uint32_t(h.a), bandOf(uint32_t(h.a)) + dir);
                return true;
            }
            if (h.kind == kHitSeqBars)
            {
                // the step under the mouse, in 5 % steps
                const int k = int(std::floor((x - kBarsX - 4.0f) / ((kBarsW - 8.0f) / float(kSeqSteps))));
                if (k >= 0 && k < int(kSeqSteps))
                {
                    const uint32_t p = kSeqStep1 + uint32_t(k);
                    setParamGesture(p, clampf(std::round((fParam[p] + float(dir) * 0.05f) * 100.0f) / 100.0f, 0.0f, 1.0f));
                    markEdited();
                }
                return true;
            }
            if (h.kind == kHitRouteCurve)
            {
                stepRoute(h.kind, h.a, dir);
                return true;
            }
            if (h.kind == kHitRouteDepth)
            {
                Route& r = fRoutes[h.a];
                r.depth = clampf(std::round((r.depth + float(dir) * 0.01f) * 100.0f) / 100.0f, -1.0f, 1.0f);
                sendRoutes();
                repaint();
                return true;
            }
        }
        if (fModView && x >= kPanX && x < kPanX + kPanW && y >= kPanY && y < kPanY + kPanH)
        {
            fRouteScroll = std::max(0, fRouteScroll - dir);
            repaint();
            return true;
        }
        return false;
    }

private:
    enum Popup { kPopupNone, kPopupModules, kPopupPresets, kPopupLanes, kPopupBands, kPopupMods, kPopupScenes };

    float fParam[kNumParams] = {};
    int fAssistPass = 0;          // 0: idle, 1..3: listening before that correction
    float fAssistTotal = 0.0f;    // the dB it moved the Input Gain this run
    float fAssistPrevGain = 0.0f, fAssistPrevLufs = 0.0f; // the last correction's gain and reading
    double fAssistMsgUntil = 0.0; // shows fAssistMsg on the button until then
    char fAssistMsg[16] = {};
    uint32_t fEditFrame[kNumParams] = {};
    uint32_t fFrame = 1000;
    uint32_t fSeenVersion = 0;
    std::string fIds[kSlots];
    Route fRoutes[kMaxRoutes];
    uint32_t fNumRoutes = 0;
    std::string fPresetName = "Init";

    std::vector<Hit> fHits;
    int fHover = -1;
    int fSel = 0, fPage = 0;
    bool fModView = false;
    int fRouteScroll = 0;
    Popup fPopup = kPopupNone;
    Scene fScenes[kScenes];
    int fPopupHit0 = 0; // the first hit of the lane levels or split bands popup (the ones before lie under it)
    int fPickSlot = 0;

    int fDragParam = -1, fDragRoute = -1;
    float fDragX = 0.0f, fDragY = 0.0f, fDragPos = 0.0f;
    int fSlotDrag = -1;
    bool fSlotDragging = false;
    bool fSeqDraw = false, fSeqEdited = false;
    float fSlotDragY0 = 0.0f, fSlotDragY = 0.0f;
    uint fLastClickTime = 0;
    int fLastClickKind = kHitNone, fLastClickA = 0;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(UIRack)
};

UI* createUI()
{
    return new UIRack();
}

END_NAMESPACE_DISTRHO
