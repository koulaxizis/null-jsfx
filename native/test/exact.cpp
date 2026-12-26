/*
 * NULL JSFX - bit-exact check of a native plugin against its JSFX, both in double.
 * SPDX-License-Identifier: MIT
 *
 * usage: exact <ref.jsfx> <plugin.so | module:<id>=<modules.so>> [--exact-params 1] [--random N] [--seed S] [--sets "a,b;c,d"]
 *              [--changes 1] [--tol X] [--quiet 1]
 *
 * <plugin.so> is the plugin built in double by native/test/exact.sh (exact_shim.cpp: the plugin's
 * Plugin.cpp and DPF's plugin core with `float` read as double, no wrapper), so nothing is rounded
 * to float between the input and the output. The JSFX runs in ysfx (ysfx_process_double), the
 * engine of web/test/render_ref.cpp and compare.cpp, with the same signal, MIDI and transport as
 * compare.cpp (whose test material this file shares). The difference that is left is the native
 * code's own: the order of its operations against EEL2's, and the host's float parameter values.
 *
 * Parameters reach the plugin as a host gives them, rounded to float, unless --exact-params 1
 * hands over the JSFX's own double (which then shows the order of operations alone). Settings:
 * all defaults, each slider at its min and max, then N random ones (default 40) on each slider's
 * step as the JSFX's decimal; one-slider plugins also every quarter of the range. 44.1 and 96 kHz.
 * Prints the largest difference per setting and a summary line; exit 0 when every one is <= tol
 * (default 0).
 */

#include <ysfx.h>

#include <dlfcn.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

static constexpr uint32_t kBlock = 512;

// slider changes while rendering: from frame `at` on, these values (one per slider / parameter)
struct Change {
    uint32_t at;
    std::vector<double> values;
};
using Changes = std::vector<Change>;

struct Stereo {
    std::vector<float> l, r;
    explicit Stereo(size_t n = 0) : l(n), r(n) {}
};

// the rendered output: one buffer per output pin
using Channels = std::vector<std::vector<float>>;

static Stereo makeSignal(double sr)
{
    const uint32_t frames = uint32_t(sr * 3);
    Stereo s(frames);
    uint32_t seed = 1234;
    for (uint32_t n = 0; n < frames; ++n) {
        const double t = n / sr, tk = std::fmod(t, 0.5), th = std::fmod(t, 0.125);
        seed = seed * 1664525u + 1013904223u;
        const double noise = (seed >> 9) / 4194304.0 - 1.0;
        const double kick = 0.7 * std::exp(-tk * 18) * std::sin(2 * M_PI * (50 + 90 * std::exp(-tk * 40)) * tk);
        const double bass = 0.18 * std::sin(2 * M_PI * 55 * t);
        const double chL = 0.06 * (std::sin(2 * M_PI * 220 * t) + std::sin(2 * M_PI * 277.2 * t) + std::sin(2 * M_PI * 329.6 * t));
        const double chR = 0.06 * (std::sin(2 * M_PI * 220.7 * t + 0.4) + std::sin(2 * M_PI * 276.6 * t + 1.1) + std::sin(2 * M_PI * 330.4 * t + 2.0));
        const double hat = 0.08 * std::exp(-th * 60) * noise;
        // level steps every 0.75 s: 0, -12, -30, -6 dB
        static const double steps[] = { 1.0, 0.251, 0.0316, 0.501 };
        const double g = steps[std::min<uint32_t>(3, uint32_t(t / 0.75))];
        s.l[n] = float(g * (kick + bass + chL + hat + 0.02 * noise));
        s.r[n] = float(g * (kick + bass + chR - 0.6 * hat - 0.02 * noise));
    }
    return s;
}

// pins 5-12 of a surround bed: the program's sides delayed by 97 samples a step, scaled down,
// every third one inverted, with a little of the key
static Channels makeBed(const Stereo& in, const Stereo& sc)
{
    const size_t frames = in.l.size();
    Channels b(8, std::vector<float>(frames));
    for (size_t k = 0; k < 8; ++k) {
        const std::vector<float>& src = k % 2 ? in.r : in.l;
        const size_t d = 97 * (k + 1);
        const double g = (0.9 - 0.08 * k) * (k % 3 == 2 ? -1 : 1);
        for (size_t n = 0; n < frames; ++n)
            b[k][n] = float((n >= d ? g * src[n - d] : 0.0) + 0.1 * (k % 3) * sc.l[n]);
    }
    return b;
}
static const Channels* g_bed = nullptr;

// key signal for the sidechain inputs: kick-like hits every 0.6 s, level steps every 0.75 s
// (0, -24, -9 dB, silence) so a ducker triggers, holds and releases
static Stereo makeSidechain(double sr)
{
    const uint32_t frames = uint32_t(sr * 3);
    Stereo s(frames);
    for (uint32_t n = 0; n < frames; ++n) {
        const double t = n / sr, tk = std::fmod(t, 0.6);
        const double hit = 0.9 * std::exp(-tk * 9) * std::sin(2 * M_PI * (60 + 120 * std::exp(-tk * 30)) * tk);
        static const double steps[] = { 1.0, 0.063, 0.355, 0.0 };
        const double g = steps[std::min<uint32_t>(3, uint32_t(t / 0.75))];
        s.l[n] = float(g * hit);
        s.r[n] = float(g * hit * 0.7 + g * 0.05 * std::sin(2 * M_PI * 3000 * t));
    }
    return s;
}

static double maxDiff(const Channels& a, const Channels& b, size_t* where, size_t* channel)
{
    double m = 0.0;
    for (size_t c = 0; c < a.size(); ++c)
        for (size_t i = 0; i < a[c].size(); ++i) {
            const double d = std::fabs(double(a[c][i]) - b[c][i]);
            if (d > m) { m = d; *where = i; *channel = c; }
        }
    return m;
}

// the notes an instrument gets: (sample, note, velocity)
struct TestNote { uint32_t at; uint8_t note, vel; };
static std::vector<TestNote> testNotes(double sr, uint32_t frames)
{
    static const uint8_t notes[] = { 36, 42, 38, 46, 39, 37, 41, 47, 56, 49, 35, 44, 40, 45, 48, 51 };
    std::vector<TestNote> out;
    const uint32_t every = uint32_t(sr / 8);
    for (uint32_t k = 0; k * every < frames; ++k)
        out.push_back({ k * every, notes[k % 16], uint8_t(40 + (k * 37) % 88) });
    return out;
}

// the MIDI a MIDI effect gets: (sample, status, data 1, data 2), in time order
struct MidiMsg { uint32_t at; uint8_t st, d1, d2; uint32_t size; };
static std::vector<MidiMsg> testMidi(double sr, uint32_t frames)
{
    std::vector<MidiMsg> out;
    uint32_t seed = 2024;
    auto rnd = [&seed](uint32_t n) { seed = seed * 1664525u + 1013904223u; return (seed >> 8) % n; };
    std::vector<std::pair<uint8_t, uint8_t>> held; // (channel, note)
    bool allOff = false;
    const uint32_t step = uint32_t(sr / 40);
    for (uint32_t at = uint32_t(sr * 0.003); at < frames; at += step / 2 + rnd(step)) {
        const uint8_t ch = uint8_t(rnd(10) < 7 ? 0 : rnd(2) ? 1 : 9);
        const uint32_t kind = rnd(100);
        if (at > frames * 9 / 10 && !allOff) {
            allOff = true;
            out.push_back({ at, 0xB0, 123, 0, 3 }); // all notes off near the end, then a few more notes
            held.erase(std::remove_if(held.begin(), held.end(), [](const std::pair<uint8_t, uint8_t>& h) { return h.first == 0; }), held.end());
        }
        if (kind < 45 || held.empty()) {
            const uint8_t note = uint8_t(24 + rnd(84));
            const uint8_t vel = uint8_t(1 + rnd(127));
            out.push_back({ at, uint8_t(0x90 | ch), note, vel, 3 });
            held.push_back({ ch, note });
            if (rnd(4) == 0) { // a second key at the same sample
                const uint8_t n2 = uint8_t(24 + rnd(84));
                out.push_back({ at, uint8_t(0x90 | ch), n2, uint8_t(1 + rnd(127)), 3 });
                held.push_back({ ch, n2 });
            }
        } else if (kind < 80) {
            const size_t k = rnd(uint32_t(held.size()));
            const bool zero = rnd(3) == 0; // a note-on with velocity 0 ends it as well
            out.push_back({ at, uint8_t((zero ? 0x90 : 0x80) | held[k].first), held[k].second, uint8_t(zero ? 0 : rnd(128)), 3 });
            held.erase(held.begin() + long(k));
        } else if (kind < 84) {
            const size_t k = rnd(uint32_t(held.size()));
            out.push_back({ at, uint8_t(0xA0 | held[k].first), held[k].second, uint8_t(rnd(128)), 3 });
        } else if (kind < 86) {
            out.push_back({ at, uint8_t(0xB0 | ch), 64, uint8_t(rnd(2) ? 127 : 0), 3 });
        } else if (kind < 88) {
            out.push_back({ at, uint8_t(0xB0 | ch), 74, uint8_t(rnd(128)), 3 }); // MPE timbre
        } else if (kind < 92) {
            out.push_back({ at, uint8_t(0xE0 | ch), uint8_t(rnd(128)), uint8_t(rnd(128)), 3 });
        } else if (kind < 95) {
            out.push_back({ at, uint8_t(0xD0 | ch), uint8_t(rnd(128)), 0, 2 });
        } else if (kind < 97) {
            out.push_back({ at, uint8_t(0xC0 | ch), uint8_t(rnd(128)), 0, 2 });
        } else {
            const size_t k = rnd(uint32_t(held.size())); // the same key again, without a note-off
            out.push_back({ at, uint8_t(0x90 | held[k].first), held[k].second, uint8_t(1 + rnd(127)), 3 });
        }
    }
    return out;
}

static bool g_midifx = false; // the reference JSFX is a MIDI effect (//category: MIDI)

static bool endsWith(const std::string& s, const char* suf)
{
    const size_t n = std::strlen(suf);
    return s.size() >= n && s.compare(s.size() - n, n, suf) == 0;
}

// ------------------------------------------------------------------------------------------------
// JSFX via ysfx

struct Slider { uint32_t index; double min, max, def, inc; std::string name; bool path; };

static std::string g_dataRoot;                                   // --data-root
static std::vector<std::pair<uint32_t, double>> g_fileValues;     // --file n=v
static std::vector<std::pair<std::string, std::string>> g_states; // --clap-state key=value

static ysfx_t* loadJsfx(const char* path)
{
    ysfx_config_t* cfg = ysfx_config_new();
    ysfx_register_builtin_audio_formats(cfg);
    ysfx_guess_file_roots(cfg, path);
    if (!g_dataRoot.empty())
        ysfx_set_data_root(cfg, g_dataRoot.c_str());
    ysfx_t* fx = ysfx_new(cfg);
    ysfx_config_free(cfg);
    if (!ysfx_load_file(fx, path, 0) || !ysfx_compile(fx, ysfx_compile_no_gfx)) {
        std::fprintf(stderr, "ysfx: failed to load/compile %s\n", path);
        ysfx_free(fx);
        return nullptr;
    }
    return fx;
}

static bool g_instrument = false; // the reference JSFX has no input pins
// an audio effect whose JSFX reads MIDI (midirecv: Harmonizer and Resonator notes, MIDI-driven
// triggers): it gets the MIDI test input too, and its MIDI out is compared (pass-through)
static bool g_midiin = false;
static bool g_noMidi = false; // set while rendering against a Rack module, which has no MIDI

// the MIDI a plugin gets, in time order: a MIDI effect the stream above, an instrument its notes
// and that stream (at the same sample, the note first)
static std::vector<MidiMsg> testInput(double sr, uint32_t frames)
{
    if (g_midifx || (g_midiin && !g_noMidi))
        return testMidi(sr, frames);
    std::vector<MidiMsg> out;
    if (g_instrument) {
        for (const TestNote& n : testNotes(sr, frames))
            out.push_back({ n.at, 0x99, n.note, n.vel, 3 });
        const std::vector<MidiMsg> more = testMidi(sr, frames);
        out.insert(out.end(), more.begin(), more.end());
        std::stable_sort(out.begin(), out.end(), [](const MidiMsg& a, const MidiMsg& b) { return a.at < b.at; });
    }
    return out;
}

static bool sliders(const char* path, std::vector<Slider>& out, uint32_t* numOutputs)
{
    ysfx_t* fx = loadJsfx(path);
    if (!fx)
        return false;
    *numOutputs = std::max<uint32_t>(2, ysfx_get_num_outputs(fx));
    g_instrument = ysfx_get_num_inputs(fx) == 0;
    if (std::FILE* f = std::fopen(path, "rb")) {
        char line[256];
        for (int i = 0; i < 6 && std::fgets(line, sizeof(line), f); ++i)
            if (!std::strncmp(line, "//category: MIDI", 16))
                g_midifx = true;
        std::fclose(f);
    }
    if (!g_instrument && !g_midifx)
        if (std::FILE* f = std::fopen(path, "rb")) {
            std::string src;
            char chunk[4096];
            for (size_t n; (n = std::fread(chunk, 1, sizeof(chunk), f)) > 0;)
                src.append(chunk, n);
            std::fclose(f);
            g_midiin = src.find("midirecv(") != std::string::npos;
        }
    for (uint32_t i = 0; i < ysfx_max_sliders; ++i) {
        if (!ysfx_slider_exists(fx, i))
            continue;
        ysfx_slider_range_t rg {};
        ysfx_slider_get_range(fx, i, &rg);
        const char* name = ysfx_slider_get_name(fx, i);
        out.push_back({ i, rg.min, rg.max, rg.def, rg.inc, name ? name : "", ysfx_slider_is_path(fx, i) });
    }
    ysfx_free(fx);
    return true;
}


using DChannels = std::vector<std::vector<double>>;

static double maxDiffD(const DChannels& a, const DChannels& b, size_t* where, size_t* channel)
{
    double m = 0.0;
    for (size_t c = 0; c < a.size(); ++c)
        for (size_t i = 0; i < a[c].size(); ++i) {
            const double d = std::fabs(a[c][i] - b[c][i]);
            if (d > m || (d != d && m == m)) { m = d; *where = i; *channel = c; }
        }
    return m;
}

// the inputs of one block as doubles: pins 1/2 the program, 3/4 the key, 5-12 the bed
struct Inputs {
    std::vector<std::vector<double>> ch;
    Inputs(const Stereo& in, const Stereo& sc)
    {
        const size_t n = in.l.size();
        ch.assign(12, std::vector<double>(n));
        for (size_t i = 0; i < n; ++i) {
            ch[0][i] = in.l[i]; ch[1][i] = in.r[i]; ch[2][i] = sc.l[i]; ch[3][i] = sc.r[i];
            for (int c = 4; c < 12; ++c)
                ch[c][i] = (*g_bed)[c - 4][i];
        }
    }
};

static bool renderJsfxD(const char* path, double sr, const std::vector<Slider>& sl, const std::vector<double>& values,
                        const Inputs& in, DChannels& out, std::vector<MidiMsg>* midiOut, const Changes& changes)
{
    ysfx_t* fx = loadJsfx(path);
    if (!fx)
        return false;
    ysfx_set_sample_rate(fx, sr);
    ysfx_set_block_size(fx, kBlock);
    ysfx_init(fx);
    ysfx_time_info_t ti {};
    ti.tempo = 120;
    ti.playback_state = ysfx_playback_paused;
    ti.time_signature[0] = 4;
    ti.time_signature[1] = 4;
    ysfx_set_time_info(fx, &ti);
    for (size_t k = 0; k < sl.size(); ++k)
        ysfx_slider_set_value(fx, sl[k].index, values[k]);
    const uint32_t frames = uint32_t(in.ch[0].size());
    const uint32_t numIns = ysfx_get_num_inputs(fx) > 4 ? std::min<uint32_t>(12, ysfx_get_num_inputs(fx))
                          : ysfx_get_num_inputs(fx) > 2 ? 4 : 2;
    const std::vector<MidiMsg> fxMidi = testInput(sr, frames);
    size_t nextFx = 0, nextChange = 0;
    for (uint32_t pos = 0; pos < frames; pos += kBlock) {
        const uint32_t n = std::min(kBlock, frames - pos);
        for (; nextChange < changes.size() && changes[nextChange].at <= pos; ++nextChange)
            for (size_t k = 0; k < sl.size(); ++k)
                if (!sl[k].path)
                    ysfx_slider_set_value(fx, sl[k].index, changes[nextChange].values[k]);
        for (; nextFx < fxMidi.size() && fxMidi[nextFx].at < pos + n; ++nextFx) {
            const uint8_t msg[3] = { fxMidi[nextFx].st, fxMidi[nextFx].d1, fxMidi[nextFx].d2 };
            ysfx_midi_event_t ev { 0, fxMidi[nextFx].at - pos, fxMidi[nextFx].size, msg };
            ysfx_send_midi(fx, &ev);
        }
        if (g_instrument) {
            ti.playback_state = ysfx_playback_playing;
            ti.time_position = pos / sr;
            ti.beat_position = pos / sr * 2.0;
            ysfx_set_time_info(fx, &ti);
        }
        const double* ins[12];
        for (uint32_t c = 0; c < 12; ++c)
            ins[c] = in.ch[c].data() + pos;
        std::vector<double*> outs(out.size());
        for (size_t c = 0; c < out.size(); ++c)
            outs[c] = out[c].data() + pos;
        ysfx_process_double(fx, ins, outs.data(), numIns, uint32_t(out.size()), n);
        ysfx_midi_event_t me;
        while (ysfx_receive_midi(fx, &me))
            if (midiOut && me.size >= 1)
                midiOut->push_back({ pos + me.offset, me.data[0], uint8_t(me.size > 1 ? me.data[1] : 0),
                                     uint8_t(me.size > 2 ? me.data[2] : 0), me.size });
    }
    ysfx_free(fx);
    return true;
}

// the plugin in double (exact_shim.cpp)
struct NxMidi { uint32_t frame; uint8_t size, d0, d1, d2; };
struct Shim {
    void* lib = nullptr;
    void* (*create)(double, uint32_t);
    void (*destroy)(void*);
    uint32_t (*params)(void*);
    uint32_t (*ins)(void*);
    uint32_t (*outs)(void*);
    void (*set)(void*, uint32_t, double);
    void (*transport)(void*, uint64_t, double, int);
    uint32_t (*run)(void*, const double**, double**, uint32_t, const NxMidi*, uint32_t, NxMidi*, uint32_t);
    bool load(const char* path)
    {
        lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
        if (!lib) {
            std::fprintf(stderr, "dlopen: %s\n", dlerror());
            return false;
        }
        create = (decltype(create))dlsym(lib, "nx_new");
        destroy = (decltype(destroy))dlsym(lib, "nx_free");
        params = (decltype(params))dlsym(lib, "nx_params");
        ins = (decltype(ins))dlsym(lib, "nx_ins");
        outs = (decltype(outs))dlsym(lib, "nx_outs");
        set = (decltype(set))dlsym(lib, "nx_set");
        transport = (decltype(transport))dlsym(lib, "nx_transport");
        run = (decltype(run))dlsym(lib, "nx_run");
        return create && destroy && params && ins && outs && set && transport && run;
    }
};
static Shim g_shim;

// a Rack module in double (exact_module_shim.cpp)
struct ModShim {
    void* (*create)(const char*);
    uint32_t (*values)(const char*);
    void (*destroy)(void*);
    void (*set)(void*, uint32_t, double);
    void (*rate)(void*, double);
    void (*process)(void*, const double*, const double*, double*, double*, uint32_t);
    bool load(const char* path)
    {
        void* lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
        if (!lib) {
            std::fprintf(stderr, "dlopen: %s\n", dlerror());
            return false;
        }
        create = (decltype(create))dlsym(lib, "nxm_new");
        values = (decltype(values))dlsym(lib, "nxm_values");
        destroy = (decltype(destroy))dlsym(lib, "nxm_free");
        set = (decltype(set))dlsym(lib, "nxm_set");
        rate = (decltype(rate))dlsym(lib, "nxm_rate");
        process = (decltype(process))dlsym(lib, "nxm_process");
        return create && values && destroy && set && rate && process;
    }
};
static ModShim g_mod;
static std::string g_modId; // module:<id>
static bool g_exactParams = false;

static double hostValue(double v) { return g_exactParams ? v : double(float(v)); }

static bool renderModule(double sr, const std::vector<double>& values, const Inputs& in, DChannels& out,
                         const Changes& changes)
{
    const uint32_t nv = g_mod.values(g_modId.c_str());
    if (nv > values.size()) {
        std::fprintf(stderr, "module %s has %u values, the JSFX %zu sliders\n", g_modId.c_str(), nv, values.size());
        return false;
    }
    void* m = g_mod.create(g_modId.c_str());
    for (uint32_t k = 0; k < nv; ++k)
        g_mod.set(m, k, hostValue(values[k]));
    g_mod.rate(m, sr);
    const uint32_t frames = uint32_t(in.ch[0].size());
    size_t nextChange = 0;
    for (uint32_t pos = 0; pos < frames; pos += kBlock) {
        const uint32_t n = std::min(kBlock, frames - pos);
        for (; nextChange < changes.size() && changes[nextChange].at <= pos; ++nextChange)
            for (uint32_t k = 0; k < nv; ++k)
                g_mod.set(m, k, hostValue(changes[nextChange].values[k]));
        g_mod.process(m, in.ch[0].data() + pos, in.ch[1].data() + pos, out[0].data() + pos, out[1].data() + pos, n);
    }
    g_mod.destroy(m);
    return true;
}

static bool renderNative(double sr, const std::vector<double>& values, const Inputs& in, DChannels& out,
                         std::vector<MidiMsg>* midiOut, const Changes& changes)
{
    if (!g_modId.empty())
        return renderModule(sr, values, in, out, changes);
    void* p = g_shim.create(sr, kBlock);
    if (g_shim.params(p) != values.size()) {
        std::fprintf(stderr, "the plugin has %u parameters, the JSFX %zu sliders (without file sliders)\n", g_shim.params(p), values.size());
        g_shim.destroy(p);
        return false;
    }
    for (uint32_t k = 0; k < values.size(); ++k)
        g_shim.set(p, k, hostValue(values[k]));
    const uint32_t nin = g_shim.ins(p), nout = g_shim.outs(p);
    std::vector<double> silence(kBlock, 0.0), spare(kBlock);
    const uint32_t frames = uint32_t(in.ch[0].size());
    const std::vector<MidiMsg> fxMidi = testInput(sr, frames);
    size_t nextFx = 0, nextChange = 0;
    std::vector<NxMidi> midi, sent(4096);
    std::vector<std::vector<double>> spares(nout, std::vector<double>(kBlock));
    for (uint32_t pos = 0; pos < frames; pos += kBlock) {
        const uint32_t n = std::min(kBlock, frames - pos);
        for (; nextChange < changes.size() && changes[nextChange].at <= pos; ++nextChange)
            for (uint32_t k = 0; k < changes[nextChange].values.size(); ++k)
                g_shim.set(p, k, hostValue(changes[nextChange].values[k]));
        midi.clear();
        for (; nextFx < fxMidi.size() && fxMidi[nextFx].at < pos + n; ++nextFx)
            midi.push_back({ fxMidi[nextFx].at - pos, uint8_t(fxMidi[nextFx].size), fxMidi[nextFx].st, fxMidi[nextFx].d1, fxMidi[nextFx].d2 });
        g_shim.transport(p, pos, sr, g_instrument ? 1 : 0);
        std::vector<const double*> ip(std::max<uint32_t>(nin, 1));
        for (uint32_t c = 0; c < nin; ++c)
            ip[c] = c < 12 ? in.ch[c].data() + pos : silence.data();
        std::vector<double*> op(std::max<uint32_t>(nout, 1));
        for (uint32_t c = 0; c < nout; ++c)
            op[c] = c < out.size() ? out[c].data() + pos : spares[c].data();
        const uint32_t ns = g_shim.run(p, ip.data(), op.data(), n, midi.data(), uint32_t(midi.size()), sent.data(), uint32_t(sent.size()));
        if (midiOut)
            for (uint32_t k = 0; k < ns; ++k)
                midiOut->push_back({ pos + sent[k].frame, sent[k].d0, sent[k].d1, uint8_t(sent[k].size > 2 ? sent[k].d2 : 0), sent[k].size });
    }
    g_shim.destroy(p);
    return true;
}

static std::string decimal(double v)
{
    char dec[32];
    std::snprintf(dec, sizeof(dec), "%.12g", v);
    return dec;
}

int main(int argc, char** argv)
{
    if (argc < 3) {
        std::fprintf(stderr, "usage: %s <ref.jsfx> <plugin.so> [--exact-params 1] [--random N] [--sets ...] [--changes 1] [--tol X]\n", argv[0]);
        return 2;
    }
    const char* ref = argv[1];
    const std::string other = argv[2];
    if (other.compare(0, 7, "module:") == 0) {
        // module:<id>=<modules.so>
        const size_t eq = other.find('=');
        g_modId = other.substr(7, eq - 7);
        if (eq == std::string::npos || !g_mod.load(other.substr(eq + 1).c_str()))
            return 1;
        g_noMidi = true;
    } else if (!g_shim.load(argv[2]))
        return 1;
    double tol = 0.0;
    int randoms = 40;
    uint32_t seed = 4321;
    bool withChanges = false, quiet = false;
    std::vector<std::vector<double>> extraSets;
    for (int i = 3; i + 1 < argc; i += 2) {
        if (!std::strcmp(argv[i], "--tol")) tol = std::atof(argv[i + 1]);
        else if (!std::strcmp(argv[i], "--exact-params")) g_exactParams = std::atoi(argv[i + 1]) != 0;
        else if (!std::strcmp(argv[i], "--random")) randoms = std::atoi(argv[i + 1]);
        else if (!std::strcmp(argv[i], "--seed")) seed = uint32_t(std::atoll(argv[i + 1]));
        else if (!std::strcmp(argv[i], "--changes")) withChanges = std::atoi(argv[i + 1]) != 0;
        else if (!std::strcmp(argv[i], "--quiet")) quiet = std::atoi(argv[i + 1]) != 0;
        else if (!std::strcmp(argv[i], "--sets")) {
            const std::string v = argv[i + 1];
            for (size_t p = 0; p < v.size();) {
                size_t q = v.find(';', p);
                const std::string one = v.substr(p, q == std::string::npos ? std::string::npos : q - p);
                std::vector<double> set;
                for (size_t a = 0; a < one.size();) {
                    size_t b = one.find(',', a);
                    set.push_back(std::atof(one.substr(a, b == std::string::npos ? std::string::npos : b - a).c_str()));
                    a = b == std::string::npos ? one.size() : b + 1;
                }
                extraSets.push_back(set);
                p = q == std::string::npos ? v.size() : q + 1;
            }
        }
    }
    std::vector<Slider> sl;
    uint32_t numOuts = 2;
    if (!sliders(ref, sl, &numOuts) || sl.empty())
        return 1;
    // a Rack module has no value for a file slider nor for its switch "Use <file slider>" (Bible
    // R13; Noise Reduction's Use Noise File): the module behaves as the JSFX with that switch at its
    // default, so the JSFX keeps it there (Off, On -> Off would clear a learnt profile) and the
    // module gets the values without it, as compare.cpp drives it (Auto Mode is value 9)
    std::vector<bool> fileSwitch(sl.size(), false);
    if (!g_modId.empty())
        for (size_t k = 0; k < sl.size(); ++k)
            for (const Slider& f : sl)
                if (f.path && sl[k].name == "Use " + f.name)
                    fileSwitch[k] = true;
    // the settings: defaults, each slider at min and max, random ones on the step grid
    std::vector<std::vector<double>> sets;
    std::vector<std::string> labels;
    std::vector<double> defs;
    for (const Slider& s : sl)
        defs.push_back(s.def);
    sets.push_back(defs);
    labels.push_back("defaults");
    for (size_t k = 0; k < sl.size(); ++k)
        for (double v : { sl[k].min, sl[k].max }) {
            if (v == sl[k].def || sl[k].path || fileSwitch[k])
                continue;
            std::vector<double> set = defs;
            set[k] = v;
            sets.push_back(set);
            labels.push_back(sl[k].name + " = " + decimal(v));
        }
    if (sl.size() == 1)
        for (double q : { 0.25, 0.5, 0.75 }) {
            double v = sl[0].min + (sl[0].max - sl[0].min) * q;
            if (sl[0].inc > 0)
                v = std::strtod(decimal(sl[0].min + std::round((v - sl[0].min) / sl[0].inc) * sl[0].inc).c_str(), nullptr);
            sets.push_back({ v });
            labels.push_back("value " + decimal(v));
        }
    for (int r = 0; r < randoms; ++r) {
        std::vector<double> set;
        for (size_t k = 0; k < sl.size(); ++k) {
            const Slider& s = sl[k];
            if (s.path) {
                set.push_back(s.def);
                continue;
            }
            seed = seed * 1664525u + 1013904223u;
            double v = s.min + (s.max - s.min) * ((seed >> 8) / 16777216.0);
            if (s.inc > 0) {
                v = std::fmin(s.max, s.min + std::round((v - s.min) / s.inc) * s.inc);
                v = std::strtod(decimal(v).c_str(), nullptr);
            }
            set.push_back(fileSwitch[k] ? s.def : v); // the draw still advances the seed
        }
        sets.push_back(set);
        labels.push_back("random #" + std::to_string(r + 1));
    }
    for (size_t e = 0; e < extraSets.size(); ++e) {
        if (extraSets[e].size() != sl.size()) {
            std::fprintf(stderr, "--sets: set %zu has %zu values, the JSFX has %zu sliders\n", e + 1, extraSets[e].size(), sl.size());
            return 2;
        }
        sets.push_back(extraSets[e]);
        labels.push_back("set #" + std::to_string(e + 1));
    }

    double worst = 0.0;
    std::string worstAt;
    size_t failed = 0, total = 0, exact = 0;
    bool midiBad = false;
    for (double sr : { 44100.0, 96000.0 }) {
        const Stereo sig = makeSignal(sr), sc = makeSidechain(sr);
        const Channels bed = makeBed(sig, sc);
        g_bed = &bed;
        const Inputs in(sig, g_modId.empty() ? sc : sig);
        for (size_t i = 0; i < sets.size(); ++i) {
            DChannels a(numOuts, std::vector<double>(sig.l.size())), b = a;
            // the native gets every slider's value except the file sliders' (a module: also without
            // the file switch, see fileSwitch above)
            auto nativeValues = [&](const std::vector<double>& set) {
                std::vector<double> p;
                for (size_t k = 0; k < sl.size(); ++k)
                    if (!sl[k].path && !fileSwitch[k])
                        p.push_back(set[k]);
                return p;
            };
            const std::vector<double> params = nativeValues(sets[i]);
            Changes jc, oc;
            if (withChanges && sets.size() > 1)
                for (uint32_t c = 1; c <= 2; ++c) {
                    const std::vector<double>& set = sets[(i + c) % sets.size()];
                    const uint32_t at = uint32_t(c * sr) / kBlock * kBlock;
                    jc.push_back({ at, set });
                    oc.push_back({ at, nativeValues(set) });
                }
            std::vector<MidiMsg> ma, mb;
            if (!renderJsfxD(ref, sr, sl, sets[i], in, a, &ma, jc) || !renderNative(sr, params, in, b, &mb, oc))
                return 1;
            size_t at = 0, ch = 0;
            const double d = maxDiffD(a, b, &at, &ch);
            bool midiOk = true;
            if (g_modId.empty() && (g_midifx || g_instrument || g_midiin)) {
                midiOk = ma.size() == mb.size();
                for (size_t k = 0; midiOk && k < ma.size(); ++k)
                    midiOk = ma[k].at == mb[k].at && ma[k].st == mb[k].st && ma[k].d1 == mb[k].d1 && (ma[k].size < 3 || ma[k].d2 == mb[k].d2);
            }
            midiBad = midiBad || !midiOk;
            const bool pass = d <= tol && midiOk;
            ++total;
            exact += d == 0.0 && midiOk;
            failed += !pass;
            if (!(d <= worst)) {
                worst = d;
                worstAt = std::to_string(int(sr)) + " Hz " + labels[i];
            }
            if (!quiet || !pass) {
                std::printf("%6.0f Hz  %-30s max |diff| = %.3g%s%s\n", sr, labels[i].c_str(), d, midiOk ? "" : "  MIDI DIFFERS",
                            pass ? "" : ("  at sample " + std::to_string(at) + " output " + std::to_string(ch + 1)).c_str());
                if (!pass && sl.size() > 1) {
                    std::string vals;
                    for (size_t k = 0; k < sl.size(); ++k)
                        vals += (k ? "," : "") + decimal(sets[i][k]);
                    std::printf("          --sets %s\n", vals.c_str());
                }
            }
        }
    }
    std::printf("SUMMARY exact %zu/%zu worst %.3g (%s)%s\n", exact, total, worst, worstAt.c_str(), midiBad ? " MIDI" : "");
    return failed ? 1 : 0;
}
