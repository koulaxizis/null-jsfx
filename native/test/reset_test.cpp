/*
 * NULL JSFX - checks that a CLAP plugin's reset() clears it at once, without a restart request.
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * usage: reset_test <plugin.clap> [--set | --late]
 *
 * REAPER calls clap_plugin::reset() when a render or playback starts. DPF answered it with
 * clap_host::request_restart(), and the host then deactivated and activated the plugin at a time
 * of its own: in a render that came at a random point and cleared a latency plugin's delay line
 * there, a gap of digital silence as long as the latency (Spectral Edit 2047 samples, Spectral
 * Blur 1024-1535). The DPF patch clap-reset.patch clears the plugin inside reset() instead.
 *
 * Instance A plays 40 blocks of noise, gets reset() between two blocks (while processing) and
 * plays 40 blocks of other noise. Instance B, freshly activated, plays only that other noise.
 * The plugin must not ask for a restart, and A's output after the reset must equal B's, bit for
 * bit: the reset left nothing of the first noise behind and cut nothing out of the second.
 * Exit code 0 when both hold.
 *
 * --set (2026-12-22, Riser): both instances first get every parameter at 37% of its range (stepped
 * ones rounded) through params.flush() before activation, so plugins that do nothing at their
 * defaults are checked too. Riser passed at its default (bypassed at 0) but kept its smoothed
 * intensity and filter states through a reset, so REAPER Play and render started differently
 * from the JSFX.
 *
 * --late (2026-12-22, Tilt, REAPER stable round 2): the values reach instance A only after its
 * activation, before its first block: once through params.flush() (a state load or an edit on the
 * main thread after activate, as REAPER may do when it opens a project with the audio device
 * closed) and once as events of the first process(). Instance B gets them before activation. A
 * JSFX runs @init and then @slider with the values before its first sample, so both must play the
 * same, bit for bit: a value that arrives before the first block is where the plugin starts, not
 * a change to glide to (Tilt's CLAP glided 2.9 ms from its default, 0.315 from the JSFX).
 */

#include <clap/entry.h>
#include <clap/ext/audio-ports.h>
#include <clap/ext/params.h>
#include <clap/plugin-factory.h>
#include <clap/plugin.h>

#include <dlfcn.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

static int gRestarts = 0;

static const void* hostGetExtension(const clap_host_t*, const char*) { return nullptr; }
static void hostNoop(const clap_host_t*) {}
static void hostRestart(const clap_host_t*) { ++gRestarts; }

static const clap_host_t kHost = {
    CLAP_VERSION, nullptr, "null-jsfx-reset-test", "NULL JSFX", "https://nulljsfx.tech", "1.0",
    hostGetExtension, hostRestart, hostNoop, hostNoop,
};

static uint32_t noEvents(const clap_input_events_t*) { return 0; }

// the parameter values --set gives before activation
static std::vector<clap_event_param_value_t> gSet;
static uint32_t setCount(const clap_input_events_t*) { return uint32_t(gSet.size()); }
static const clap_event_header_t* setGet(const clap_input_events_t*, uint32_t i) { return &gSet[i].header; }
static const clap_event_header_t* noEvent(const clap_input_events_t*, uint32_t) { return nullptr; }
static bool dropEvent(const clap_output_events_t*, const clap_event_header_t*) { return true; }

// the exact Park-Miller step the suite uses for rand()
static double nextRandom(uint32_t& seed)
{
    seed = uint32_t((uint64_t(seed) * 16807u) % 2147483647u);
    return double(seed) / 2147483647.0;
}

static constexpr uint32_t kFrames = 256;
static constexpr int kBlocks = 40;

// one activated instance with buffers for every audio port
struct Runner {
    const clap_plugin_t* plugin = nullptr;
    std::vector<std::vector<float>> mem;
    std::vector<std::vector<float*>> ptrs[2];
    std::vector<clap_audio_buffer_t> bufs[2];
    clap_input_events_t inEv { nullptr, noEvents, noEvent };
    clap_output_events_t outEv { nullptr, dropEvent };
    clap_process_t pr {};

    bool start(const clap_plugin_factory_t* factory, const char* id, bool setBefore = true)
    {
        plugin = factory->create_plugin(factory, &kHost, id);
        if (!plugin || !plugin->init(plugin))
            return false;
        const auto* ports = static_cast<const clap_plugin_audio_ports_t*>(plugin->get_extension(plugin, CLAP_EXT_AUDIO_PORTS));
        for (int dir = 0; dir < 2; ++dir) {
            const uint32_t n = ports ? ports->count(plugin, dir == 0) : 0;
            ptrs[dir].resize(n);
            for (uint32_t k = 0; k < n; ++k) {
                clap_audio_port_info_t info {};
                ports->get(plugin, k, dir == 0, &info);
                for (uint32_t c = 0; c < info.channel_count; ++c)
                    mem.emplace_back(kFrames, 0.0f);
            }
        }
        size_t m = 0;
        for (int dir = 0; dir < 2; ++dir) {
            for (size_t k = 0; k < ptrs[dir].size(); ++k) {
                clap_audio_port_info_t info {};
                ports->get(plugin, uint32_t(k), dir == 0, &info);
                for (uint32_t c = 0; c < info.channel_count; ++c)
                    ptrs[dir][k].push_back(mem[m++].data());
            }
            for (auto& p : ptrs[dir]) {
                clap_audio_buffer_t b {};
                b.data32 = p.data();
                b.channel_count = uint32_t(p.size());
                bufs[dir].push_back(b);
            }
        }
        if (setBefore && !gSet.empty()) {
            const auto* params = static_cast<const clap_plugin_params_t*>(plugin->get_extension(plugin, CLAP_EXT_PARAMS));
            const clap_input_events_t in { nullptr, setCount, setGet };
            if (params)
                params->flush(plugin, &in, &outEv);
        }
        if (!plugin->activate(plugin, 48000.0, 1, kFrames))
            return false;
        plugin->start_processing(plugin);
        pr.steady_time = -1;
        pr.frames_count = kFrames;
        pr.audio_inputs = bufs[0].data();
        pr.audio_inputs_count = uint32_t(bufs[0].size());
        pr.audio_outputs = bufs[1].data();
        pr.audio_outputs_count = uint32_t(bufs[1].size());
        pr.in_events = &inEv;
        pr.out_events = &outEv;
        return true;
    }

    // hands over the --set values now, through params.flush()
    void flushSet()
    {
        const auto* params = static_cast<const clap_plugin_params_t*>(plugin->get_extension(plugin, CLAP_EXT_PARAMS));
        const clap_input_events_t in { nullptr, setCount, setGet };
        if (params)
            params->flush(plugin, &in, &outEv);
    }

    // the next process() carries the --set values as events at frame 0
    bool setInFirstBlock = false;

    // plays kBlocks blocks of noise from `seed`; appends every output sample to `out` if given
    void play(uint32_t seed, std::vector<float>* out)
    {
        for (int b = 0; b < kBlocks; ++b) {
            for (auto& p : ptrs[0])
                for (float* ch : p)
                    for (uint32_t i = 0; i < kFrames; ++i)
                        ch[i] = float(nextRandom(seed) * 2.0 - 1.0) * 0.5f;
            const clap_input_events_t setEv { nullptr, setCount, setGet };
            pr.in_events = setInFirstBlock ? &setEv : &inEv;
            setInFirstBlock = false;
            plugin->process(plugin, &pr);
            pr.in_events = &inEv;
            if (out)
                for (auto& p : ptrs[1])
                    for (float* ch : p)
                        out->insert(out->end(), ch, ch + kFrames);
        }
    }

    void stop()
    {
        if (!plugin)
            return;
        plugin->stop_processing(plugin);
        plugin->deactivate(plugin);
        plugin->destroy(plugin);
        plugin = nullptr;
    }
};

// the first sample (and the largest difference) where two renders differ; 0 differences: same
static size_t compareOut(const std::vector<float>& x, const std::vector<float>& y, size_t& first, double& maxDiff)
{
    size_t diffs = 0;
    first = x.size();
    maxDiff = 0.0;
    for (size_t i = 0; i < x.size() && i < y.size(); ++i) {
        if (x[i] != y[i] && !(std::isnan(x[i]) && std::isnan(y[i]))) {
            if (first == x.size())
                first = i;
            ++diffs;
            maxDiff = std::fmax(maxDiff, std::fabs(double(x[i]) - double(y[i])));
        }
    }
    return x.size() != y.size() ? std::max<size_t>(diffs, 1) : diffs;
}

// --late: the values after activation, before the first block, must play as if set before it
static int lateTest(const clap_plugin_factory_t* factory, const char* id, const clap_plugin_entry_t* entry)
{
    Runner flushed, evented, ref;
    std::vector<float> outF, outE, outR;
    if (!flushed.start(factory, id, false) || !evented.start(factory, id, false) || !ref.start(factory, id)) {
        std::fprintf(stderr, "create, init or activate failed\n");
        return 1;
    }
    flushed.flushSet();
    evented.setInFirstBlock = true;
    flushed.play(7654321u, &outF);
    evented.play(7654321u, &outE);
    ref.play(7654321u, &outR);
    flushed.stop();
    evented.stop();
    ref.stop();
    entry->deinit();

    int failures = 0;
    const struct { const char* how; const std::vector<float>* out; } cases[] = {
        { "through params.flush() after activate", &outF },
        { "as events of the first process()", &outE },
    };
    for (const auto& c : cases) {
        size_t first;
        double maxDiff;
        if (const size_t diffs = compareOut(*c.out, outR, first, maxDiff)) {
            std::printf("FAILED: %s with the values %s differs from the values set before activation: %zu samples, first at %zu, max %.3g\n",
                        id, c.how, diffs, first, maxDiff);
            ++failures;
        }
    }
    if (!failures)
        std::printf("ok: %s starts at values handed after activation exactly as at values set before it (%zu samples, parameters at 37%%)\n",
                    id, outR.size());
    return failures ? 1 : 0;
}

int main(int argc, char** argv)
{
    const bool late = argc == 3 && std::strcmp(argv[2], "--late") == 0;
    const bool set = late || (argc == 3 && std::strcmp(argv[2], "--set") == 0);
    if (argc != 2 && !set) {
        std::fprintf(stderr, "usage: %s <plugin.clap> [--set | --late]\n", argv[0]);
        return 2;
    }
    const char* path = argv[1];
    void* lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!lib) {
        std::fprintf(stderr, "dlopen failed: %s\n", dlerror());
        return 1;
    }
    const auto* entry = static_cast<const clap_plugin_entry_t*>(dlsym(lib, "clap_entry"));
    if (!entry || !entry->init(path)) {
        std::fprintf(stderr, "clap_entry missing or init failed\n");
        return 1;
    }
    const auto* factory = static_cast<const clap_plugin_factory_t*>(entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
    const char* id = factory->get_plugin_descriptor(factory, 0)->id;
    if (set) {
        // read the parameters from a scratch instance: every one at 37% of its range
        const clap_plugin_t* p = factory->create_plugin(factory, &kHost, id);
        if (!p || !p->init(p)) {
            std::fprintf(stderr, "create or init failed\n");
            return 1;
        }
        const auto* params = static_cast<const clap_plugin_params_t*>(p->get_extension(p, CLAP_EXT_PARAMS));
        for (uint32_t i = 0, n = params ? params->count(p) : 0; i < n; ++i) {
            clap_param_info_t info {};
            if (!params->get_info(p, i, &info) || (info.flags & (CLAP_PARAM_IS_READONLY | CLAP_PARAM_IS_BYPASS)))
                continue;
            double v = info.min_value + 0.37 * (info.max_value - info.min_value);
            if (info.flags & CLAP_PARAM_IS_STEPPED)
                v = std::round(v);
            clap_event_param_value_t e {};
            e.header = { sizeof(e), 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0 };
            e.param_id = info.id;
            e.note_id = e.port_index = e.channel = e.key = -1;
            e.value = v;
            gSet.push_back(e);
        }
        p->destroy(p);
    }

    if (late)
        return lateTest(factory, id, entry);

    Runner a, b;
    std::vector<float> outA, outB;
    if (!a.start(factory, id) || !b.start(factory, id)) {
        std::fprintf(stderr, "create, init or activate failed\n");
        return 1;
    }
    a.play(1234567u, nullptr);
    a.plugin->reset(a.plugin);
    a.play(7654321u, &outA);
    b.play(7654321u, &outB);
    a.stop();
    b.stop();
    entry->deinit();

    int failures = 0;
    if (gRestarts != 0) {
        std::printf("FAILED: %s asked for %d restart(s); reset() must clear the plugin itself\n", id, gRestarts);
        ++failures;
    }
    size_t first = outA.size(), diffs = 0;
    double maxDiff = 0.0;
    for (size_t i = 0; i < outA.size() && i < outB.size(); ++i) {
        if (outA[i] != outB[i] && !(std::isnan(outA[i]) && std::isnan(outB[i]))) {
            if (first == outA.size())
                first = i;
            ++diffs;
            maxDiff = std::fmax(maxDiff, std::fabs(double(outA[i]) - double(outB[i])));
        }
    }
    if (outA.size() != outB.size() || diffs != 0) {
        std::printf("FAILED: %s after reset() differs from a fresh instance: %zu samples, first at %zu, max %.3g\n",
                    id, diffs, first, maxDiff);
        ++failures;
    }
    if (!failures)
        std::printf("ok: %s reset() clears it at once (%zu samples identical to a fresh instance, no restart%s)\n",
                    id, outA.size(), set ? ", parameters at 37%" : "");
    return failures ? 1 : 0;
}
