/*
 * NULL JSFX - checks that a VST3 plugin takes a parameter the host sets through the edit
 * controller while it calls no process(), as REAPER does with its audio engine stopped
 * (TrackFX_SetParamNormalized from a script, 2026-12-15).
 * SPDX-License-Identifier: MIT
 *
 * usage: vst3_param_test <plugin.so inside the .vst3 bundle>
 *
 * The component is created, initialised, set up and made active, and process() is never called.
 * Every parameter the host may automate is set with setParamNormalized to a value far from its
 * default. Each must then read back with getParamNormalized (within half a step), and a second
 * instance that loads the first one's component state must read the same values. Then one
 * 64-frame block runs with no parameter changes, and the values must still be there.
 * Exit code 0 when everything matches.
 *
 * usage: vst3_param_test <plugin.so> --tsig
 * checks the transport instead (2026-12-16): the host plays the same quarter-note positions at
 * 120 bpm in 4/4, 9/8, 7/8, 6/8, 5/8 and 2/2 (project_time_quarters, as REAPER hands them over),
 * and every render must match the 4/4 one within 1e-6: the plugin's beat clock counts quarter
 * notes whatever the time signature (DPF patch time-signature.patch, nullQuarterPosition).
 *
 * usage: vst3_param_test <plugin.so> --pitchbend
 * checks the pitch bend instead (2026-12-21): the host sends a note and a pitch bend as the
 * parameter IMidiMapping assigns to kPitchBend, normalised 0..1, as REAPER does. The plugin must
 * get (and pass on, where it sends its MIDI on) 0, 4096, 8192, 12288 and 16383 for 0, 0.25, 0.5,
 * 0.75 and full up, and full up as 1.0 must sound exactly like 16383/16384 (DPF patch
 * vst3-pitchbend.patch). Exit code 77 (skipped) when the plugin takes no MIDI.
 *
 * usage: vst3_param_test <plugin.so> --take [<state key> <state value>]
 * checks the REAPER take FX position instead (2026-12-20): a stand-in REAPER host
 * (IReaperHostApplication) puts the plugin in a take whose item starts at 2.0 s, with a start
 * offset of 0.75 s and a playrate of 1.5, and hands it the project position, as REAPER does. The
 * render must equal, bit for bit, a render outside REAPER at the take's time (project position -
 * item position + start offset / playrate), which is what a JSFX take FX gets as play_position and
 * a CLAP as song_pos_seconds (DPF patch vst3-reaper-take.patch). A track FX in the same REAPER (no
 * parent take) must equal the render outside REAPER at the project position. With a state (e.g.
 * Spectral Edit's "edits"), the render at the take's time must also differ from the one at the
 * project position, so the check is not empty.
 */

#include "travesty/audio_processor.h"
#include "travesty/base.h"
#include "travesty/bstream.h"
#include "travesty/component.h"
#include "travesty/edit_controller.h"
#include "travesty/events.h"
#include "travesty/factory.h"
#include "travesty/host.h"

#include <dlfcn.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

// a memory stream for get_state / set_state. A VST3 object is a pointer to its vtable, so the
// stream starts with one; the host hands out its address.
struct MemStream {
    struct Vtbl { v3_funknown u; v3_bstream s; };
    const Vtbl* vtbl;
    std::vector<uint8_t> data;
    int64_t pos = 0;

    static MemStream* from(void* self) { return static_cast<MemStream*>(self); }
    static v3_result V3_API query(void* self, const v3_tuid iid, void** obj)
    {
        if (v3_tuid_match(iid, v3_funknown_iid) || v3_tuid_match(iid, v3_bstream_iid)) {
            *obj = self;
            return V3_OK;
        }
        *obj = nullptr;
        return V3_NO_INTERFACE;
    }
    static uint32_t V3_API refcount(void*) { return 1; }
    static v3_result V3_API read(void* self, void* buffer, int32_t n, int32_t* done)
    {
        MemStream* s = from(self);
        const int64_t left = int64_t(s->data.size()) - s->pos;
        const int32_t k = int32_t(std::max<int64_t>(0, std::min<int64_t>(n, left)));
        if (k > 0)
            std::memcpy(buffer, s->data.data() + s->pos, size_t(k));
        s->pos += k;
        if (done)
            *done = k;
        return V3_OK;
    }
    static v3_result V3_API write(void* self, void* buffer, int32_t n, int32_t* done)
    {
        MemStream* s = from(self);
        const uint8_t* b = static_cast<const uint8_t*>(buffer);
        s->data.insert(s->data.end(), b, b + n);
        s->pos = int64_t(s->data.size());
        if (done)
            *done = n;
        return V3_OK;
    }
    static v3_result V3_API seek(void* self, int64_t p, int32_t mode, int64_t* result)
    {
        MemStream* s = from(self);
        s->pos = mode == 0 ? p : mode == 1 ? s->pos + p : int64_t(s->data.size()) + p;
        if (result)
            *result = s->pos;
        return V3_OK;
    }
    static v3_result V3_API tell(void* self, int64_t* p)
    {
        *p = from(self)->pos;
        return V3_OK;
    }

    MemStream()
    {
        static const Vtbl kVtbl = { { query, refcount, refcount }, { read, write, seek, tell } };
        vtbl = &kVtbl;
    }
    v3_bstream** handle() { return reinterpret_cast<v3_bstream**>(this); }
};

struct Instance {
    v3_component** comp = nullptr;
    v3_edit_controller** ctrl = nullptr;
    v3_audio_processor** proc = nullptr;

    bool create(v3_plugin_factory** factory, const v3_tuid cid, v3_funknown** host = nullptr)
    {
        struct factory_vtbl { v3_funknown u; v3_plugin_factory f; };
        factory_vtbl* F = *reinterpret_cast<factory_vtbl**>(factory);
        if (F->f.create_instance(factory, cid, v3_component_iid, reinterpret_cast<void**>(&comp)) != V3_OK || !comp)
            return false;
        v3_plugin_base** base = nullptr;
        (*reinterpret_cast<v3_funknown**>(comp))->query_interface(comp, v3_plugin_base_iid, reinterpret_cast<void**>(&base));
        if (!base || (*reinterpret_cast<v3_plugin_base_cpp_vtbl**>(base))->b.initialize(base, host) != V3_OK)
            return false;
        query(comp, v3_edit_controller_iid, reinterpret_cast<void**>(&ctrl));
        query(comp, v3_audio_processor_iid, reinterpret_cast<void**>(&proc));
        // a single component hands out its edit controller, which the host initialises too
        return ctrl && proc && E()->b.initialize(ctrl, host) == V3_OK;
    }
    static void query(void* obj, const v3_tuid iid, void** out)
    {
        (*static_cast<v3_funknown**>(obj))->query_interface(obj, iid, out);
    }
    // VST3 interfaces: a pointer to a vtable that starts with the three v3_funknown calls
    struct v3_plugin_base_cpp_vtbl { v3_funknown u; v3_plugin_base b; };
    struct component_vtbl { v3_funknown u; v3_plugin_base b; v3_component c; };
    struct controller_vtbl { v3_funknown u; v3_plugin_base b; v3_edit_controller c; };
    struct processor_vtbl { v3_funknown u; v3_audio_processor p; };
    component_vtbl* C() const { return *reinterpret_cast<component_vtbl**>(comp); }
    controller_vtbl* E() const { return *reinterpret_cast<controller_vtbl**>(ctrl); }
    processor_vtbl* P() const { return *reinterpret_cast<processor_vtbl**>(proc); }

    void activate()
    {
        v3_process_setup setup {};
        setup.process_mode = 0; // realtime
        setup.symbolic_sample_size = 0; // 32-bit
        setup.max_block_size = 512;
        setup.sample_rate = 48000.0;
        P()->p.setup_processing(proc, &setup);
        C()->c.set_active(comp, 1);
    }
};

// renders 3 s of a test signal (and, for instruments, notes) with the transport playing in the
// time signature num/den; the outputs, all channels one after the other
static std::vector<float> renderTsig(v3_plugin_factory** factory, const v3_tuid cid, int32_t num, int32_t den)
{
    Instance a;
    std::vector<float> res;
    if (!a.create(factory, cid))
        return res;
    a.activate();
    a.P()->p.set_processing(a.proc, 1);
    const int32_t block = 256;
    const double sr = 48000.0;
    struct Bus { std::vector<std::vector<float>> mem; std::vector<float*> ptr; };
    std::vector<Bus> buses[2];
    std::vector<v3_audio_bus_buffers> bufs[2];
    for (int dir = 0; dir < 2; ++dir) {
        const int32_t n = a.C()->c.get_bus_count(a.comp, V3_AUDIO, dir == 0 ? V3_INPUT : V3_OUTPUT);
        buses[dir].resize(size_t(n));
        bufs[dir].resize(size_t(n));
        for (int32_t k = 0; k < n; ++k) {
            v3_bus_info info {};
            a.C()->c.get_bus_info(a.comp, V3_AUDIO, dir == 0 ? V3_INPUT : V3_OUTPUT, k, &info);
            Bus& bus = buses[dir][size_t(k)];
            bus.mem.assign(size_t(info.channel_count), std::vector<float>(size_t(block), 0.0f));
            for (auto& m : bus.mem)
                bus.ptr.push_back(m.data());
            bufs[dir][size_t(k)].num_channels = info.channel_count;
            bufs[dir][size_t(k)].channel_buffers_32 = bus.ptr.data();
        }
    }
    v3_process_context ctx {};
    ctx.state = V3_PROCESS_CTX_PLAYING | V3_PROCESS_CTX_PROJECT_TIME_VALID | V3_PROCESS_CTX_TEMPO_VALID |
                V3_PROCESS_CTX_TIME_SIG_VALID;
    ctx.sample_rate = sr;
    ctx.bpm = 120.0;
    ctx.time_sig_numerator = num;
    ctx.time_sig_denom = den;
    v3_process_data data {};
    data.nframes = block;
    data.num_input_buses = int32_t(bufs[0].size());
    data.num_output_buses = int32_t(bufs[1].size());
    data.inputs = bufs[0].data();
    data.outputs = bufs[1].data();
    data.ctx = &ctx;
    // starts inside a bar (11.3 quarters), so bar and beat both count
    const int64_t start = int64_t(11.3 * sr / 2.0);
    for (int64_t pos = 0; pos < int64_t(3 * sr); pos += block) {
        ctx.project_time_in_samples = start + pos;
        ctx.continuous_time_in_samples = pos;
        ctx.project_time_quarters = double(start + pos) / sr * 2.0;
        for (Bus& bus : buses[0])
            for (size_t c = 0; c < bus.mem.size(); ++c)
                for (int32_t i = 0; i < block; ++i)
                    bus.mem[c][size_t(i)] = float(0.5 * std::sin(0.0571 * double(pos + i) * double(c + 1)));
        a.P()->p.process(a.proc, &data);
        for (Bus& bus : buses[1])
            for (auto& m : bus.mem)
                res.insert(res.end(), m.begin(), m.end());
    }
    a.P()->p.set_processing(a.proc, 0);
    return res;
}

static int tsigCheck(v3_plugin_factory** factory, const v3_tuid cid)
{
    const std::vector<float> ref = renderTsig(factory, cid, 4, 4);
    if (ref.empty()) {
        std::fprintf(stderr, "cannot render\n");
        return 2;
    }
    double peak = 0.0;
    for (float v : ref)
        peak = std::max(peak, double(std::fabs(v)));
    int failures = 0;
    const int32_t sigs[][2] = { { 9, 8 }, { 7, 8 }, { 6, 8 }, { 5, 8 }, { 2, 2 } };
    for (const auto& s : sigs) {
        const std::vector<float> got = renderTsig(factory, cid, s[0], s[1]);
        double diff = got.size() == ref.size() ? 0.0 : 1e9;
        for (size_t i = 0; i < ref.size() && i < got.size(); ++i)
            diff = std::max(diff, double(std::fabs(got[i] - ref[i])));
        std::printf("%d/%d against 4/4: max diff %.3g%s\n", s[0], s[1], diff, diff > 1e-6 ? "  FAIL" : "");
        if (diff > 1e-6)
            ++failures;
    }
    std::printf("peak %.3f, %d failure(s)\n", peak, failures);
    return failures == 0 ? 0 : 1;
}

// a stand-in for REAPER: IHostApplication that also answers IReaperHostApplication
// (reaper_vst3_interfaces.h), whose getReaperParent(2) is the take while inTake is set
namespace fakereaper {
struct Item { double position; };
struct Take { Item* item; double offset, rate; };
static Item gItem { 2.0 };
static Take gTake { &gItem, 0.75, 1.5 };
static bool inTake = false;

static const v3_tuid kReaperIid = V3_ID(0x79655E36, 0x77EE4267, 0xA573FEF7, 0x4912C27C);
struct ReaperVtbl {
    v3_funknown u;
    void* (V3_API* get_reaper_api)(void*, const char*);
    void* (V3_API* get_reaper_parent)(void*, uint32_t);
    void* (V3_API* reaper_extended)(void*, uint32_t, void*, void*, void*);
};
struct HostVtbl { v3_funknown u; v3_host_application h; };
struct Reaper { const ReaperVtbl* vtbl; };
struct Host { const HostVtbl* vtbl; };
static Reaper gReaper;
static Host gHost;

static void* takeItem(void* take) { return static_cast<Take*>(take)->item; }
static double itemValue(void* item, const char* name)
{
    return std::strcmp(name, "D_POSITION") == 0 ? static_cast<Item*>(item)->position : 0.0;
}
static double takeValue(void* take, const char* name)
{
    const Take* t = static_cast<Take*>(take);
    return std::strcmp(name, "D_STARTOFFS") == 0 ? t->offset : std::strcmp(name, "D_PLAYRATE") == 0 ? t->rate : 0.0;
}
static uint32_t V3_API refcount(void*) { return 1; }
static v3_result V3_API query(void* self, const v3_tuid iid, void** obj)
{
    if (v3_tuid_match(iid, kReaperIid)) {
        *obj = &gReaper;
        return V3_OK;
    }
    if (v3_tuid_match(iid, v3_funknown_iid) || v3_tuid_match(iid, v3_host_application_iid)) {
        *obj = &gHost;
        return V3_OK;
    }
    *obj = nullptr;
    return V3_NO_INTERFACE;
    (void)self;
}
static void* V3_API api(void*, const char* name)
{
    if (std::strcmp(name, "GetMediaItemTake_Item") == 0)
        return reinterpret_cast<void*>(takeItem);
    if (std::strcmp(name, "GetMediaItemInfo_Value") == 0)
        return reinterpret_cast<void*>(itemValue);
    if (std::strcmp(name, "GetMediaItemTakeInfo_Value") == 0)
        return reinterpret_cast<void*>(takeValue);
    return nullptr;
}
static void* V3_API parent(void*, uint32_t w) { return w == 2 && inTake ? &gTake : nullptr; }
static void* V3_API extended(void*, uint32_t, void*, void*, void*) { return nullptr; }
static v3_result V3_API name(void*, v3_str_128 n)
{
    const char* s = "REAPER";
    for (int i = 0; i < 7; ++i)
        n[i] = int16_t(s[i]);
    return V3_OK;
}
static v3_result V3_API create(void*, v3_tuid, v3_tuid, void** obj)
{
    *obj = nullptr;
    return V3_NOT_IMPLEMENTED;
}
static v3_funknown** host()
{
    static const ReaperVtbl kReaper = { { query, refcount, refcount }, api, parent, extended };
    static const HostVtbl kHost = { { query, refcount, refcount }, { name, create } };
    gReaper.vtbl = &kReaper;
    gHost.vtbl = &kHost;
    return reinterpret_cast<v3_funknown**>(&gHost);
}
} // namespace fakereaper

// renders 3 s of a test signal from project position start (samples), as the host given (none:
// outside REAPER), with the state key=value loaded first when key is set
static std::vector<float> renderAt(v3_plugin_factory** factory, const v3_tuid cid, v3_funknown** host,
                                   int64_t start, const char* key, const char* value)
{
    Instance a;
    std::vector<float> res;
    if (!a.create(factory, cid, host))
        return res;
    if (key) {
        MemStream ms;
        // DPF's VST3 state: strings ended by '\0', the whole ended by '\xfe' (DistrhoPluginVST3.cpp getState)
        std::string st = std::string("__dpf_state_begin__\xff") + key + "\xff" + value + "\xff__dpf_state_end__\xff\xfe";
        std::replace(st.begin(), st.end(), '\xff', '\0');
        ms.data.assign(st.begin(), st.end());
        ms.data.push_back(0);
        a.C()->c.set_state(a.comp, ms.handle());
    }
    a.activate();
    a.P()->p.set_processing(a.proc, 1);
    const int32_t block = 256;
    const double sr = 48000.0;
    struct Bus { std::vector<std::vector<float>> mem; std::vector<float*> ptr; };
    std::vector<Bus> buses[2];
    std::vector<v3_audio_bus_buffers> bufs[2];
    for (int dir = 0; dir < 2; ++dir) {
        const int32_t n = a.C()->c.get_bus_count(a.comp, V3_AUDIO, dir == 0 ? V3_INPUT : V3_OUTPUT);
        buses[dir].resize(size_t(n));
        bufs[dir].resize(size_t(n));
        for (int32_t k = 0; k < n; ++k) {
            v3_bus_info info {};
            a.C()->c.get_bus_info(a.comp, V3_AUDIO, dir == 0 ? V3_INPUT : V3_OUTPUT, k, &info);
            Bus& bus = buses[dir][size_t(k)];
            bus.mem.assign(size_t(info.channel_count), std::vector<float>(size_t(block), 0.0f));
            for (auto& m : bus.mem)
                bus.ptr.push_back(m.data());
            bufs[dir][size_t(k)].num_channels = info.channel_count;
            bufs[dir][size_t(k)].channel_buffers_32 = bus.ptr.data();
        }
    }
    v3_process_context ctx {};
    ctx.state = V3_PROCESS_CTX_PLAYING | V3_PROCESS_CTX_PROJECT_TIME_VALID | V3_PROCESS_CTX_TEMPO_VALID |
                V3_PROCESS_CTX_TIME_SIG_VALID;
    ctx.sample_rate = sr;
    ctx.bpm = 120.0;
    ctx.time_sig_numerator = 4;
    ctx.time_sig_denom = 4;
    v3_process_data data {};
    data.nframes = block;
    data.num_input_buses = int32_t(bufs[0].size());
    data.num_output_buses = int32_t(bufs[1].size());
    data.inputs = bufs[0].data();
    data.outputs = bufs[1].data();
    data.ctx = &ctx;
    for (int64_t pos = 0; pos < int64_t(3 * sr); pos += block) {
        ctx.project_time_in_samples = start + pos;
        ctx.continuous_time_in_samples = pos;
        ctx.project_time_quarters = double(start + pos) / sr * 2.0;
        // a noise-like signal with energy in every band, the same at the same pos in every render
        for (Bus& bus : buses[0])
            for (size_t c = 0; c < bus.mem.size(); ++c)
                for (int32_t i = 0; i < block; ++i) {
                    const double t = double(pos + i);
                    bus.mem[c][size_t(i)] = float(0.3 * std::sin(0.0571 * t * double(c + 1)) + 0.2 * std::sin(0.731 * t)
                                                  + 0.1 * std::sin(2.113 * t + 0.5 * std::sin(0.003 * t)));
                }
        a.P()->p.process(a.proc, &data);
        for (Bus& bus : buses[1])
            for (auto& m : bus.mem)
                res.insert(res.end(), m.begin(), m.end());
    }
    a.P()->p.set_processing(a.proc, 0);
    return res;
}

static double maxDiff(const std::vector<float>& a, const std::vector<float>& b)
{
    if (a.size() != b.size() || a.empty())
        return 1e9;
    double d = 0.0;
    for (size_t i = 0; i < a.size(); ++i)
        d = std::max(d, double(std::fabs(a[i] - b[i])));
    return d;
}

static int takeCheck(v3_plugin_factory** factory, const v3_tuid cid, const char* key, const char* value)
{
    const double sr = 48000.0;
    const fakereaper::Take& t = fakereaper::gTake;
    // 4.0 s into the take, i.e. 4.0 s of take time from the take's start in the source / playrate
    const int64_t takeTime = int64_t(4.0 * sr);
    const int64_t shift = std::llround((t.offset / t.rate - t.item->position) * sr);
    const int64_t project = takeTime - shift;
    v3_funknown** host = fakereaper::host();

    const std::vector<float> atTakeTime = renderAt(factory, cid, nullptr, takeTime, key, value);
    const std::vector<float> atProject = renderAt(factory, cid, nullptr, project, key, value);
    fakereaper::inTake = true;
    const std::vector<float> takeFx = renderAt(factory, cid, host, project, key, value);
    fakereaper::inTake = false;
    const std::vector<float> trackFx = renderAt(factory, cid, host, project, key, value);
    if (atTakeTime.empty()) {
        std::fprintf(stderr, "cannot render\n");
        return 2;
    }
    int failures = 0;
    const double dTake = maxDiff(takeFx, atTakeTime);
    const double dTrack = maxDiff(trackFx, atProject);
    std::printf("take FX (project %.4f s) against outside REAPER at the take time %.4f s: max diff %.3g%s\n",
                double(project) / sr, double(takeTime) / sr, dTake, dTake != 0.0 ? "  FAIL" : "");
    std::printf("track FX against outside REAPER at the project position: max diff %.3g%s\n",
                dTrack, dTrack != 0.0 ? "  FAIL" : "");
    failures += dTake != 0.0;
    failures += dTrack != 0.0;
    if (key) {
        // the state makes the position audible: the take time and the project position differ
        const double dPos = maxDiff(atTakeTime, atProject);
        std::printf("take time against project position (must differ): max diff %.3g%s\n",
                    dPos, dPos < 1e-3 ? "  FAIL" : "");
        failures += dPos < 1e-3;
    }
    std::printf("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}

// --pitchbend (2026-12-21): a host hands a VST3 the pitch bend as the parameter that
// IMidiMapping::getMidiControllerAssignment gives for kPitchBend (129), normalised 0..1, as REAPER
// does. DPF turned it back into the 14-bit value as normalized * 16384 clamped to 16384, so full up
// (1.0) became an LSB of 0 and an MSB of 128, which is no MIDI data byte: a reader that keeps 7 bits
// gets 0, full down (DPF patch vst3-pitchbend.patch clamps to 16383).
namespace bend {
struct Queue {
    struct Vtbl { v3_funknown u; v3_param_value_queue q; };
    const Vtbl* vtbl;
    v3_param_id id = 0;
    double value = 0.0;
    static Queue* from(void* self) { return static_cast<Queue*>(self); }
    static v3_result V3_API query(void* self, const v3_tuid, void** obj) { *obj = self; return V3_OK; }
    static uint32_t V3_API refcount(void*) { return 1; }
    static v3_param_id V3_API getId(void* self) { return from(self)->id; }
    static int32_t V3_API count(void*) { return 1; }
    static v3_result V3_API point(void* self, int32_t idx, int32_t* offset, double* v)
    {
        if (idx != 0)
            return V3_INVALID_ARG;
        *offset = 0;
        *v = from(self)->value;
        return V3_OK;
    }
    static v3_result V3_API add(void*, int32_t, double, int32_t* idx)
    {
        if (idx)
            *idx = 0;
        return V3_OK; // the output parameters: taken and dropped
    }
    Queue()
    {
        static const Vtbl kVtbl = { { query, refcount, refcount }, { getId, count, point, add } };
        vtbl = &kVtbl;
    }
};
struct Changes {
    struct Vtbl { v3_funknown u; v3_param_changes c; };
    const Vtbl* vtbl;
    Queue* queue = nullptr; // none: no change in this block
    static Changes* from(void* self) { return static_cast<Changes*>(self); }
    static v3_result V3_API query(void* self, const v3_tuid, void** obj) { *obj = self; return V3_OK; }
    static uint32_t V3_API refcount(void*) { return 1; }
    static int32_t V3_API count(void* self) { return from(self)->queue ? 1 : 0; }
    static v3_param_value_queue** V3_API data(void* self, int32_t idx)
    {
        return idx == 0 ? reinterpret_cast<v3_param_value_queue**>(from(self)->queue) : nullptr;
    }
    static v3_param_value_queue** V3_API add(void*, const v3_param_id*, int32_t* idx)
    {
        static Queue sink; // the output parameters the plugin reports go nowhere
        if (idx)
            *idx = 0;
        return reinterpret_cast<v3_param_value_queue**>(&sink);
    }
    Changes()
    {
        static const Vtbl kVtbl = { { query, refcount, refcount }, { count, data, add } };
        vtbl = &kVtbl;
    }
};
struct Events {
    struct Vtbl { v3_funknown u; v3_event_list e; };
    const Vtbl* vtbl;
    std::vector<v3_event> list;
    static Events* from(void* self) { return static_cast<Events*>(self); }
    static v3_result V3_API query(void* self, const v3_tuid, void** obj) { *obj = self; return V3_OK; }
    static uint32_t V3_API refcount(void*) { return 1; }
    static uint32_t V3_API count(void* self) { return uint32_t(from(self)->list.size()); }
    static v3_result V3_API get(void* self, int32_t idx, v3_event* ev)
    {
        if (idx < 0 || size_t(idx) >= from(self)->list.size())
            return V3_INVALID_ARG;
        *ev = from(self)->list[size_t(idx)];
        return V3_OK;
    }
    static v3_result V3_API add(void* self, v3_event* ev)
    {
        from(self)->list.push_back(*ev);
        return V3_OK;
    }
    Events()
    {
        static const Vtbl kVtbl = { { query, refcount, refcount }, { count, get, add } };
        vtbl = &kVtbl;
    }
    v3_event_list** handle() { return reinterpret_cast<v3_event_list**>(this); }
};

struct Result {
    std::vector<float> audio;
    std::vector<int> bends; // the 14-bit values of the pitch bends the plugin sends on, -1: a byte above 127
    bool ok = false;
};

// one fresh instance: a note (C4) and the pitch bend `normalized` on channel 1 in the first block,
// then 0.5 s; the audio of all outputs and the pitch bends the plugin passes on
static Result render(v3_plugin_factory** factory, const v3_tuid cid, v3_param_id bendId, double normalized)
{
    Result r;
    Instance a;
    if (!a.create(factory, cid))
        return r;
    a.activate();
    a.P()->p.set_processing(a.proc, 1);
    const int32_t block = 256;
    const double sr = 48000.0;
    struct Bus { std::vector<std::vector<float>> mem; std::vector<float*> ptr; };
    std::vector<Bus> buses[2];
    std::vector<v3_audio_bus_buffers> bufs[2];
    for (int dir = 0; dir < 2; ++dir) {
        const int32_t n = a.C()->c.get_bus_count(a.comp, V3_AUDIO, dir == 0 ? V3_INPUT : V3_OUTPUT);
        buses[dir].resize(size_t(n));
        bufs[dir].resize(size_t(n));
        for (int32_t k = 0; k < n; ++k) {
            v3_bus_info info {};
            a.C()->c.get_bus_info(a.comp, V3_AUDIO, dir == 0 ? V3_INPUT : V3_OUTPUT, k, &info);
            Bus& bus = buses[dir][size_t(k)];
            bus.mem.assign(size_t(info.channel_count), std::vector<float>(size_t(block), 0.0f));
            for (auto& m : bus.mem)
                bus.ptr.push_back(m.data());
            bufs[dir][size_t(k)].num_channels = info.channel_count;
            bufs[dir][size_t(k)].channel_buffers_32 = bus.ptr.data();
        }
    }
    v3_process_context ctx {};
    ctx.state = V3_PROCESS_CTX_PLAYING | V3_PROCESS_CTX_PROJECT_TIME_VALID | V3_PROCESS_CTX_TEMPO_VALID |
                V3_PROCESS_CTX_TIME_SIG_VALID;
    ctx.sample_rate = sr;
    ctx.bpm = 120.0;
    ctx.time_sig_numerator = 4;
    ctx.time_sig_denom = 4;
    Queue queue;
    queue.id = bendId;
    queue.value = normalized;
    Changes changes, outChanges;
    Events in, out;
    v3_process_data data {};
    data.nframes = block;
    data.num_input_buses = int32_t(bufs[0].size());
    data.num_output_buses = int32_t(bufs[1].size());
    data.inputs = bufs[0].data();
    data.outputs = bufs[1].data();
    data.input_params = reinterpret_cast<v3_param_changes**>(&changes);
    data.output_params = reinterpret_cast<v3_param_changes**>(&outChanges);
    data.input_events = in.handle();
    data.output_events = out.handle();
    data.ctx = &ctx;
    for (int64_t pos = 0; pos < int64_t(0.5 * sr); pos += block) {
        ctx.project_time_in_samples = pos;
        ctx.continuous_time_in_samples = pos;
        ctx.project_time_quarters = double(pos) / sr * 2.0;
        in.list.clear();
        changes.queue = nullptr;
        if (pos == 0) {
            v3_event on {};
            on.type = V3_EVENT_NOTE_ON;
            on.note_on.channel = 0;
            on.note_on.pitch = 60;
            on.note_on.velocity = 0.8f;
            on.note_on.note_id = -1;
            in.list.push_back(on);
            changes.queue = &queue;
        }
        for (Bus& bus : buses[0])
            for (size_t c = 0; c < bus.mem.size(); ++c)
                for (int32_t i = 0; i < block; ++i)
                    bus.mem[c][size_t(i)] = float(0.5 * std::sin(0.0571 * double(pos + i) * double(c + 1)));
        a.P()->p.process(a.proc, &data);
        for (Bus& bus : buses[1])
            for (auto& m : bus.mem)
                r.audio.insert(r.audio.end(), m.begin(), m.end());
    }
    a.P()->p.set_processing(a.proc, 0);
    for (const v3_event& e : out.list)
        if (e.type == V3_EVENT_LEGACY_MIDI_CC_OUT && e.midi_cc_out.cc_number == 129) {
            const int lsb = int(uint8_t(e.midi_cc_out.value)), msb = int(uint8_t(e.midi_cc_out.value2));
            r.bends.push_back(lsb > 127 || msb > 127 ? -1 : (msb << 7) | lsb);
        }
    r.ok = true;
    return r;
}

static int check(v3_plugin_factory** factory, const v3_tuid cid)
{
    Instance a;
    if (!a.create(factory, cid)) {
        std::fprintf(stderr, "cannot create the component\n");
        return 2;
    }
    v3_midi_mapping** map = nullptr;
    Instance::query(a.ctrl, v3_midi_mapping_iid, reinterpret_cast<void**>(&map));
    v3_param_id bendId = 0;
    struct map_vtbl { v3_funknown u; v3_midi_mapping m; };
    if (!map || (*reinterpret_cast<map_vtbl**>(map))->m.get_midi_controller_assignment(map, 0, 0, 129, &bendId) != V3_OK) {
        std::printf("no MIDI input: nothing to check\n");
        return 77;
    }
    // the host's value -> the 14-bit value the plugin must get (center 0.5 = 8192, full up 16383)
    struct Case { double normalized; int want; const char* what; };
    const Case cases[] = {
        { 0.0, 0, "full down" },
        { 0.25, 4096, "half down" },
        { 0.5, 8192, "center" },
        { 0.75, 12288, "half up" },
        { 16383.0 / 16384.0, 16383, "full up as 16383/16384" },
        { 1.0, 16383, "full up as 1.0 (REAPER)" },
    };
    int failures = 0, passed = 0;
    std::vector<Result> res;
    for (const Case& c : cases) {
        res.push_back(render(factory, cid, bendId, c.normalized));
        const Result& r = res.back();
        if (!r.ok) {
            std::fprintf(stderr, "cannot render\n");
            return 2;
        }
        if (r.bends.empty()) {
            std::printf("%-26s %.6f: no pitch bend passed on (no MIDI output)\n", c.what, c.normalized);
            continue;
        }
        const int got = r.bends.front();
        const bool bad = r.bends.size() != 1 || got != c.want;
        std::printf("%-26s %.6f -> %d (want %d)%s\n", c.what, c.normalized, got, c.want, bad ? "  FAIL" : "");
        failures += bad;
        passed += !bad;
    }
    // what the plugin plays: full up as 1.0 sounds exactly like full up as 16383/16384
    const double d = maxDiff(res[5].audio, res[4].audio);
    const double moved = maxDiff(res[5].audio, res[2].audio);
    std::printf("audio, full up 1.0 against 16383/16384: max diff %.3g%s (against center: %.3g%s)\n",
                d, d != 0.0 ? "  FAIL" : "", moved, moved == 0.0 ? ", the plugin ignores pitch bend" : "");
    failures += d != 0.0;
    std::printf("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
} // namespace bend

int main(int argc, char** argv)
{
    if (argc < 2) {
        std::fprintf(stderr, "usage: vst3_param_test <plugin.so> [--tsig | --pitchbend | --take [<state key> <state value>]]\n");
        return 2;
    }
    void* lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!lib) {
        std::fprintf(stderr, "dlopen: %s\n", dlerror());
        return 2;
    }
    using EntryFn = bool (*)(void*);
    if (auto entry = reinterpret_cast<EntryFn>(dlsym(lib, "ModuleEntry")))
        entry(lib);
    else if (auto bentry = reinterpret_cast<bool (*)()>(dlsym(lib, "bundleEntry")))
        bentry();
    auto getFactory = reinterpret_cast<v3_plugin_factory** (*)()>(dlsym(lib, "GetPluginFactory"));
    if (!getFactory) {
        std::fprintf(stderr, "no GetPluginFactory\n");
        return 2;
    }
    v3_plugin_factory** factory = getFactory();
    struct factory_vtbl { v3_funknown u; v3_plugin_factory f; };
    factory_vtbl* F = *reinterpret_cast<factory_vtbl**>(factory);

    v3_tuid cid {};
    bool found = false;
    for (int32_t k = 0; k < F->f.num_classes(factory); ++k) {
        v3_class_info info {};
        F->f.get_class_info(factory, k, &info);
        if (std::strcmp(info.category, "Audio Module Class") == 0) {
            std::memcpy(cid, info.class_id, sizeof(v3_tuid));
            found = true;
            break;
        }
    }
    if (!found) {
        std::fprintf(stderr, "no Audio Module Class\n");
        return 2;
    }

    if (argc > 2 && std::strcmp(argv[2], "--tsig") == 0)
        return tsigCheck(reinterpret_cast<v3_plugin_factory**>(factory), cid);
    if (argc > 2 && std::strcmp(argv[2], "--pitchbend") == 0)
        return bend::check(reinterpret_cast<v3_plugin_factory**>(factory), cid);
    if (argc > 2 && std::strcmp(argv[2], "--take") == 0)
        return takeCheck(reinterpret_cast<v3_plugin_factory**>(factory), cid,
                         argc > 4 ? argv[3] : nullptr, argc > 4 ? argv[4] : nullptr);

    Instance a;
    if (!a.create(reinterpret_cast<v3_plugin_factory**>(factory), cid)) {
        std::fprintf(stderr, "cannot create the component with an edit controller\n");
        return 2;
    }
    a.activate(); // active, but process() is never called: REAPER with its audio engine stopped

    struct Set { v3_param_id id; double want, tol; char title[128]; };
    std::vector<Set> sets;
    const int32_t count = a.E()->c.get_parameter_count(a.ctrl);
    for (int32_t k = 0; k < count; ++k) {
        v3_param_info info {};
        a.E()->c.get_parameter_info(a.ctrl, k, &info);
        if (!(info.flags & V3_PARAM_CAN_AUTOMATE) || (info.flags & (V3_PARAM_READ_ONLY | V3_PARAM_PROGRAM_CHANGE)))
            continue;
        // DPF's hidden "MIDI Ch. n CC m" parameters only turn into MIDI events inside process()
        if ((info.flags & V3_PARAM_IS_HIDDEN) && info.title[0] == 'M' && info.title[1] == 'I' && info.title[2] == 'D'
            && info.title[3] == 'I' && info.title[4] == ' ' && info.title[5] == 'C')
            continue;
        const double def = info.default_normalised_value;
        double want = def < 0.5 ? 0.85 : 0.15;
        double tol = 1e-6;
        if (info.step_count > 0) {
            // a value on the parameter's grid
            want = std::round(want * info.step_count) / info.step_count;
            if (std::fabs(want - def) < 0.5 / info.step_count)
                want = def < 0.5 ? 1.0 : 0.0;
            tol = 0.5 / info.step_count;
        }
        Set s { info.param_id, want, tol, {} };
        for (int c = 0; c < 127 && info.title[c]; ++c)
            s.title[c] = char(info.title[c]);
        a.E()->c.set_parameter_normalised(a.ctrl, info.param_id, want);
        sets.push_back(s);
    }

    int failures = 0;
    auto check = [&](const Instance& in, const char* what) {
        for (const Set& s : sets) {
            const double got = in.E()->c.get_parameter_normalised(in.ctrl, s.id);
            if (std::fabs(got - s.want) > s.tol) {
                std::printf("FAIL %s: %s (id %u) set %.6f, reads %.6f\n", what, s.title, s.id, s.want, got);
                ++failures;
            }
        }
    };
    check(a, "set while not processing");

    // the component state (what REAPER saves in the project or FX chain) carries the new values
    MemStream ms;
    a.C()->c.get_state(a.comp, ms.handle());
    Instance b;
    if (!b.create(reinterpret_cast<v3_plugin_factory**>(factory), cid)) {
        std::fprintf(stderr, "cannot create a second instance\n");
        return 2;
    }
    ms.pos = 0;
    b.C()->c.set_state(b.comp, ms.handle());
    ms.pos = 0;
    b.E()->c.set_component_state(b.ctrl, ms.handle());
    check(b, "loaded from the saved state");

    // one block with no parameter changes keeps them
    a.P()->p.set_processing(a.proc, 1);
    struct Bus { std::vector<std::vector<float>> mem; std::vector<float*> ptr; };
    std::vector<Bus> buses[2];
    std::vector<v3_audio_bus_buffers> bufs[2];
    for (int dir = 0; dir < 2; ++dir) {
        const int32_t n = a.C()->c.get_bus_count(a.comp, V3_AUDIO, dir == 0 ? V3_INPUT : V3_OUTPUT);
        buses[dir].resize(size_t(n));
        bufs[dir].resize(size_t(n));
        for (int32_t k = 0; k < n; ++k) {
            v3_bus_info info {};
            a.C()->c.get_bus_info(a.comp, V3_AUDIO, dir == 0 ? V3_INPUT : V3_OUTPUT, k, &info);
            Bus& bus = buses[dir][size_t(k)];
            bus.mem.assign(size_t(info.channel_count), std::vector<float>(64, 0.0f));
            for (auto& m : bus.mem)
                bus.ptr.push_back(m.data());
            bufs[dir][size_t(k)].num_channels = info.channel_count;
            bufs[dir][size_t(k)].channel_buffers_32 = bus.ptr.data();
        }
    }
    v3_process_data data {};
    data.process_mode = 0;
    data.symbolic_sample_size = 0;
    data.nframes = 64;
    data.num_input_buses = int32_t(bufs[0].size());
    data.num_output_buses = int32_t(bufs[1].size());
    data.inputs = bufs[0].data();
    data.outputs = bufs[1].data();
    a.P()->p.process(a.proc, &data);
    check(a, "after one block");

    std::printf("%zu parameters set while not processing, %d failure(s)\n", sets.size(), failures);
    return failures == 0 ? 0 : 1;
}
