/*
 * NULL JSFX - checks that an instrument's CLAP starts a render clean after reset().
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * usage: instrument_reset_test <plugin.clap>
 *
 * REAPER resets the CLAP (clap_plugin::reset(), which clap-reset.patch turns into a deactivate and
 * activate in place) at every Play and render, so two renders of a project must be identical, as
 * they are with the JSFX's null_tr() at a transport start (Bible II.1, B43). Drum Machine and
 * Percussion kept their voices' filters and phases through reset() and rendered differently every
 * time in REAPER (stable round 1, 2026-12-22).
 *
 * Instance A plays notes (one every 1/8 s on channel 10, keys 36 to 59, varied velocities) with a
 * playing transport at 120 bpm for 4 s, is stopped for 0.5 s, gets reset() and plays the same 6 s
 * from 0 again. Instance B, freshly activated, plays those 6 s. Every output must be identical, bit
 * for bit. A plugin with audio inputs (an effect) is skipped (exit 77).
 */

#include <clap/entry.h>
#include <clap/ext/audio-ports.h>
#include <clap/plugin-factory.h>
#include <clap/plugin.h>

#include <dlfcn.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

static const void* hostGetExtension(const clap_host_t*, const char*) { return nullptr; }
static void hostNoop(const clap_host_t*) {}

static const clap_host_t kHost = {
    CLAP_VERSION, nullptr, "null-jsfx-instrument-reset-test", "NULL JSFX", "https://nulljsfx.tech", "1.0",
    hostGetExtension, hostNoop, hostNoop, hostNoop,
};

static constexpr uint32_t kFrames = 512;
static constexpr double kSr = 48000.0;

struct Events {
    std::vector<clap_event_note_t> notes;
};
static uint32_t evSize(const clap_input_events_t* l) { return uint32_t(static_cast<Events*>(l->ctx)->notes.size()); }
static const clap_event_header_t* evGet(const clap_input_events_t* l, uint32_t i)
{
    return &static_cast<Events*>(l->ctx)->notes[i].header;
}
static bool dropEvent(const clap_output_events_t*, const clap_event_header_t*) { return true; }

struct Runner {
    const clap_plugin_t* plugin = nullptr;
    std::vector<std::vector<float>> mem;
    std::vector<std::vector<float*>> ptrs;
    std::vector<clap_audio_buffer_t> bufs;
    Events ev;
    clap_input_events_t inEv { &ev, evSize, evGet };
    clap_output_events_t outEv { nullptr, dropEvent };
    clap_event_transport_t transport {};
    clap_process_t pr {};
    bool hasInputs = false;

    bool start(const clap_plugin_factory_t* factory, const char* id)
    {
        plugin = factory->create_plugin(factory, &kHost, id);
        if (!plugin || !plugin->init(plugin))
            return false;
        const auto* ports = static_cast<const clap_plugin_audio_ports_t*>(plugin->get_extension(plugin, CLAP_EXT_AUDIO_PORTS));
        hasInputs = ports && ports->count(plugin, true) > 0;
        const uint32_t n = ports ? ports->count(plugin, false) : 0;
        ptrs.resize(n);
        size_t channels = 0;
        for (uint32_t k = 0; k < n; ++k) {
            clap_audio_port_info_t info {};
            ports->get(plugin, k, false, &info);
            channels += info.channel_count;
        }
        mem.assign(channels, std::vector<float>(kFrames, 0.0f));
        size_t m = 0;
        for (uint32_t k = 0; k < n; ++k) {
            clap_audio_port_info_t info {};
            ports->get(plugin, k, false, &info);
            for (uint32_t c = 0; c < info.channel_count; ++c)
                ptrs[k].push_back(mem[m++].data());
        }
        for (auto& p : ptrs) {
            clap_audio_buffer_t b {};
            b.data32 = p.data();
            b.channel_count = uint32_t(p.size());
            bufs.push_back(b);
        }
        if (!plugin->activate(plugin, kSr, 1, kFrames))
            return false;
        plugin->start_processing(plugin);
        pr.steady_time = -1;
        pr.frames_count = kFrames;
        pr.audio_outputs = bufs.data();
        pr.audio_outputs_count = uint32_t(bufs.size());
        pr.in_events = &inEv;
        pr.out_events = &outEv;
        pr.transport = &transport;
        return true;
    }

    // `secs` from 0, playing (with notes) or stopped; appends the output to `out` if given
    void play(double secs, bool playing, std::vector<float>* out)
    {
        const uint64_t total = uint64_t(secs * kSr), every = uint64_t(kSr / 8);
        for (uint64_t s = 0; s < total; s += kFrames) {
            ev.notes.clear();
            for (uint64_t k = (s + every - 1) / every; playing && k * every < s + kFrames; ++k) {
                clap_event_note_t e {};
                e.header.size = sizeof(e);
                e.header.time = uint32_t(k * every - s);
                e.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
                e.header.type = CLAP_EVENT_NOTE_ON;
                e.note_id = -1;
                e.port_index = 0;
                e.channel = 9;
                e.key = int16_t(36 + (k * 5) % 24);
                e.velocity = 0.5 + 0.05 * double((k * 7) % 10);
                ev.notes.push_back(e);
                if (k > 0) {
                    e.header.type = CLAP_EVENT_NOTE_OFF;
                    e.key = int16_t(36 + ((k - 1) * 5) % 24);
                    e.velocity = 0;
                    ev.notes.push_back(e);
                }
            }
            const double pos = playing ? double(s) : 0.0;
            transport.header.size = sizeof(transport);
            transport.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
            transport.header.type = CLAP_EVENT_TRANSPORT;
            transport.flags = CLAP_TRANSPORT_HAS_TEMPO | CLAP_TRANSPORT_HAS_BEATS_TIMELINE | CLAP_TRANSPORT_HAS_SECONDS_TIMELINE
                            | CLAP_TRANSPORT_HAS_TIME_SIGNATURE | (playing ? CLAP_TRANSPORT_IS_PLAYING : 0);
            transport.song_pos_beats = clap_beattime(std::llround(pos / kSr * 2.0 * double(CLAP_BEATTIME_FACTOR)));
            transport.song_pos_seconds = clap_sectime(std::llround(pos / kSr * double(CLAP_SECTIME_FACTOR)));
            transport.tempo = 120.0;
            transport.tsig_num = 4;
            transport.tsig_denom = 4;
            plugin->process(plugin, &pr);
            if (out)
                for (auto& ch : mem)
                    out->insert(out->end(), ch.begin(), ch.end());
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

int main(int argc, char** argv)
{
    if (argc != 2) {
        std::fprintf(stderr, "usage: %s <plugin.clap>\n", argv[0]);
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

    Runner a, b;
    if (!a.start(factory, id) || !b.start(factory, id)) {
        std::fprintf(stderr, "create, init or activate failed\n");
        return 1;
    }
    if (a.hasInputs) {
        std::printf("skipped: %s has audio inputs (not an instrument)\n", id);
        a.stop();
        b.stop();
        entry->deinit();
        return 77;
    }
    std::vector<float> outA, outB;
    a.play(4.0, true, nullptr);
    a.play(0.5, false, nullptr);
    a.plugin->reset(a.plugin);
    a.play(6.0, true, &outA);
    b.play(6.0, true, &outB);
    a.stop();
    b.stop();
    entry->deinit();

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
        std::printf("FAILED: %s after playing, Stop and reset() differs from a fresh instance: %zu samples, first at %zu, max %.3g\n",
                    id, diffs, first, maxDiff);
        return 1;
    }
    std::printf("ok: %s after playing, Stop and reset() plays like a fresh instance (%zu samples identical)\n", id, outA.size());
    return 0;
}
