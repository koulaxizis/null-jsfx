// perf_clap <plugin.clap> <loop.f32>: CPU % (median of 3) for 10 s signal + 3 s silence at 48 kHz block 512, default params; latency
#include "clap/entry.h"
#include "clap/plugin-factory.h"
#include "clap/host.h"
#include "clap/process.h"
#include "clap/events.h"
#include "clap/ext/audio-ports.h"
#include "clap/ext/latency.h"
#include <dlfcn.h>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <vector>
#include <algorithm>
static const void *hext(const clap_host_t *, const char *) { return nullptr; }
static void hnop(const clap_host_t *) {}
static clap_host_t host = {CLAP_VERSION, nullptr, "perf", "null", "", "1", hext, hnop, hnop, hnop};
struct Ev { std::vector<clap_event_note_t> v; };
static uint32_t isz(const clap_input_events_t *l) { return (uint32_t)((Ev *)l->ctx)->v.size(); }
static const clap_event_header_t *iget(const clap_input_events_t *l, uint32_t i) { return &((Ev *)l->ctx)->v[i].header; }
static bool opush(const clap_output_events_t *, const clap_event_header_t *) { return true; }
int main(int argc, char **argv) {
    FILE *f = std::fopen(argv[2], "rb"); std::vector<float> src(48000 * 20); size_t got = std::fread(src.data(), 4, src.size(), f); std::fclose(f); src.resize(got);
    void *h = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL); if (!h) { std::printf("dlopen_error\n"); return 1; }
    auto *entry = (const clap_plugin_entry_t *)dlsym(h, "clap_entry"); entry->init(argv[1]);
    auto *fac = (const clap_plugin_factory_t *)entry->get_factory(CLAP_PLUGIN_FACTORY_ID);
    const char *id = fac->get_plugin_descriptor(fac, 0)->id;
    const double sr = 48000; const uint32_t B = 512; const size_t N = src.size() / 2, T = 48000 * 3;
    std::vector<double> sig, tail; uint32_t lat = 0;
    static const int16_t ph[] = {48, 55, 60, 64, 67, 60, 52, 59};
    for (int run = 0; run < 3; ++run) {
        const clap_plugin_t *p = fac->create_plugin(fac, &host, id); p->init(p);
        auto *ap = (const clap_plugin_audio_ports_t *)p->get_extension(p, CLAP_EXT_AUDIO_PORTS);
        std::vector<uint32_t> inCh, outCh;
        if (ap) { for (int dir = 0; dir < 2; ++dir) for (uint32_t i = 0; i < ap->count(p, dir == 0); ++i) { clap_audio_port_info_t inf; ap->get(p, i, dir == 0, &inf); (dir == 0 ? inCh : outCh).push_back(inf.channel_count); } }
        p->activate(p, sr, 1, B); p->start_processing(p);
        std::vector<std::vector<std::vector<float>>> ib, ob; std::vector<std::vector<float *>> ip, op;
        std::vector<clap_audio_buffer_t> ia(inCh.size()), oa(outCh.size());
        for (size_t k = 0; k < inCh.size(); ++k) { ib.emplace_back(inCh[k], std::vector<float>(B)); ip.emplace_back(); for (auto &c : ib.back()) ip.back().push_back(c.data()); }
        for (size_t k = 0; k < outCh.size(); ++k) { ob.emplace_back(outCh[k], std::vector<float>(B)); op.emplace_back(); for (auto &c : ob.back()) op.back().push_back(c.data()); }
        for (size_t k = 0; k < inCh.size(); ++k) ia[k] = {ip[k].data(), nullptr, inCh[k], 0, 0};
        for (size_t k = 0; k < outCh.size(); ++k) oa[k] = {op[k].data(), nullptr, outCh[k], 0, 0};
        Ev ev; clap_input_events_t in = {&ev, isz, iget}; clap_output_events_t out = {nullptr, opush};
        double ts = 0, tt = 0; int note = 0; int64_t steady = 0;
        for (size_t n = 0; n < N + T; n += B) {
            for (uint32_t i = 0; i < B; ++i) { size_t k = n + i; float l = k < N ? src[2 * k] : 0, r = k < N ? src[2 * k + 1] : 0;
                for (size_t q = 0; q < inCh.size(); ++q) for (uint32_t c = 0; c < inCh[q]; ++c) ib[q][c][i] = q == 0 ? (c == 0 ? l : c == 1 ? r : 0.5f * (l + r)) : 0.5f * (l + r); }
            ev.v.clear();
            if (n < N && (n / B) % 12 == 0) {
                clap_event_note_t off = {{sizeof(clap_event_note_t), 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_NOTE_OFF, 0}, -1, 0, 0, ph[(note + 7) % 8], 0.0};
                clap_event_note_t on = {{sizeof(clap_event_note_t), 1, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_NOTE_ON, 0}, -1, 0, 0, ph[note % 8], 100 / 127.0};
                ev.v.push_back(off); ev.v.push_back(on); ++note;
            }
            clap_event_transport_t tr = {}; tr.header = {sizeof(tr), 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_TRANSPORT, 0};
            tr.flags = CLAP_TRANSPORT_HAS_TEMPO | CLAP_TRANSPORT_IS_PLAYING | CLAP_TRANSPORT_HAS_TIME_SIGNATURE | CLAP_TRANSPORT_HAS_BEATS_TIMELINE | CLAP_TRANSPORT_HAS_SECONDS_TIMELINE;
            tr.tempo = 120; tr.tsig_num = 4; tr.tsig_denom = 4; tr.song_pos_seconds = (clap_sectime)(n / sr * CLAP_SECTIME_FACTOR); tr.song_pos_beats = (clap_beattime)(n / sr * 2 * CLAP_BEATTIME_FACTOR);
            clap_process_t pr = {steady, B, &tr, ia.data(), oa.data(), (uint32_t)ia.size(), (uint32_t)oa.size(), &in, &out};
            auto t0 = std::chrono::steady_clock::now(); p->process(p, &pr);
            double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            (n < N ? ts : tt) += dt; steady += B;
        }
        auto *le = (const clap_plugin_latency_t *)p->get_extension(p, CLAP_EXT_LATENCY); lat = le ? le->get(p) : 0;
        p->stop_processing(p); p->deactivate(p); p->destroy(p);
        sig.push_back(100 * ts / (N / sr)); tail.push_back(100 * tt / (T / sr));
    }
    std::sort(sig.begin(), sig.end()); std::sort(tail.begin(), tail.end());
    std::printf("%.4f %.4f %u\n", sig[1], tail[1], lat);
    entry->deinit(); return 0;
}
