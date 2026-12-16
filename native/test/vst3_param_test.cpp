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
 */

#include "travesty/audio_processor.h"
#include "travesty/base.h"
#include "travesty/bstream.h"
#include "travesty/component.h"
#include "travesty/edit_controller.h"
#include "travesty/factory.h"

#include <dlfcn.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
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

    bool create(v3_plugin_factory** factory, const v3_tuid cid)
    {
        struct factory_vtbl { v3_funknown u; v3_plugin_factory f; };
        factory_vtbl* F = *reinterpret_cast<factory_vtbl**>(factory);
        if (F->f.create_instance(factory, cid, v3_component_iid, reinterpret_cast<void**>(&comp)) != V3_OK || !comp)
            return false;
        v3_plugin_base** base = nullptr;
        (*reinterpret_cast<v3_funknown**>(comp))->query_interface(comp, v3_plugin_base_iid, reinterpret_cast<void**>(&base));
        if (!base || (*reinterpret_cast<v3_plugin_base_cpp_vtbl**>(base))->b.initialize(base, nullptr) != V3_OK)
            return false;
        query(comp, v3_edit_controller_iid, reinterpret_cast<void**>(&ctrl));
        query(comp, v3_audio_processor_iid, reinterpret_cast<void**>(&proc));
        // a single component hands out its edit controller, which the host initialises too
        return ctrl && proc && E()->b.initialize(ctrl, nullptr) == V3_OK;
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

int main(int argc, char** argv)
{
    if (argc < 2) {
        std::fprintf(stderr, "usage: vst3_param_test <plugin.so> [--tsig]\n");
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
