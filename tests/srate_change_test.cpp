// Sample rate change test (2026-12-20): a JSFX must follow a change of the sample rate while it
// stays loaded. REAPER 7.86 does not run @init again when the rate changes and the plugin set
// `ext_noinit = 1`; it changes `srate` and runs @slider before the first block at the new rate,
// variables and memory kept (measured on a portable REAPER, Bible II.1). ysfx runs @init at a rate
// change, so this test does what REAPER does instead: it starts the plugin at 44.1 kHz (@init,
// @slider and one empty @block there), then writes 48 kHz into `srate`, runs @slider and renders.
// A second instance starts at 48 kHz and renders the same signal and MIDI. The two must match:
// everything @init takes from `srate` (coefficients, buffer lengths, time constants) has to be
// computed again from the new rate (the plugins run their setup again from @slider, the `null_sr`
// check, Bible II.1).
//
// For every JSFX given, 44.1 -> 96 kHz (up: a buffer sized at the old rate is too short) and
// 96 -> 48 kHz, with the defaults, every slider at its maximum and two random slider sets (the same
// in both instances): a stereo test signal with a sidechain pulse and a note every 1/8 s on
// channel 1 (instruments and MIDI effects), 2 s. It fails when the audio or the MIDI out differ
// beyond --tol (default 0).
// A plugin without `ext_noinit = 1` gets @init and @slider again at a rate change, in REAPER as in
// ysfx: it is tested with that (its own @block must not keep the old rate either).
// Usage: srate_change_test [--tol x] [--from Hz --to Hz] <plugin.jsfx> ...
// Exit code is the number of plugins that failed.
#include "ysfx.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>

static std::string g_log;
static void reporter(intptr_t, ysfx_log_level level, const char *msg)
{
    if (level == ysfx_log_error) { g_log += msg; g_log += "\n"; }
}

static ysfx_t *open_fx(const char *path)
{
    ysfx_config_t *cfg = ysfx_config_new();
    ysfx_guess_file_roots(cfg, path);
    ysfx_register_builtin_audio_formats(cfg);
    ysfx_set_log_reporter(cfg, &reporter);
    ysfx_t *fx = ysfx_new(cfg);
    ysfx_config_free(cfg);
    g_log.clear();
    if (!ysfx_load_file(fx, path, 0) || !ysfx_compile(fx, ysfx_compile_no_gfx)) {
        ysfx_free(fx);
        return nullptr;
    }
    return fx;
}

static std::vector<double> slider_set(ysfx_t *fx, int set)
{
    std::vector<double> v(ysfx_max_sliders, 0);
    std::mt19937 rng(1000 + set);
    for (uint32_t i = 0; i < ysfx_max_sliders; ++i) {
        if (!ysfx_slider_exists(fx, i)) continue;
        ysfx_slider_range_t r;
        ysfx_slider_get_range(fx, i, &r);
        v[i] = set == 1 ? r.max : r.def;
        if (set > 1) {
            std::uniform_real_distribution<double> d(r.min, r.max);
            v[i] = d(rng);
            if (r.inc > 0) v[i] = r.min + std::round((v[i] - r.min) / r.inc) * r.inc;
        }
    }
    return v;
}

static const uint32_t kBlock = 256;

struct Out { std::vector<double> l, r; std::vector<uint8_t> midi; bool nonfinite = false; };

static void run_block(ysfx_t *fx, Out &o, uint64_t n, uint32_t frames, double sr, std::mt19937 &rng)
{
    std::vector<double> inL(kBlock), inR(kBlock), sc(kBlock);
    std::uniform_real_distribution<double> noise(-1, 1);
    for (uint32_t i = 0; i < frames; ++i) {
        double t = (double)(n + i) / sr;
        double env = (std::fmod(t, 0.5) < 0.25) ? 1.0 : 0.3;
        inL[i] = 0.25 * env * (std::sin(2 * M_PI * 220 * t) + 0.3 * noise(rng));
        inR[i] = 0.25 * env * (std::sin(2 * M_PI * 330 * t) + 0.3 * noise(rng));
        double tk = std::fmod(t, 0.25);
        sc[i] = 0.8 * std::exp(-tk * 20) * std::sin(2 * M_PI * 60 * tk);
    }
    ysfx_time_info_t ti = {120.0, ysfx_playback_playing, n / sr, n / sr * 2, {4, 4}};
    ysfx_set_time_info(fx, &ti);
    const uint64_t every = (uint64_t)(sr / 8);
    for (uint64_t k = (n + every - 1) / every; frames && k * every < n + frames; ++k) {
        uint32_t off = (uint32_t)(k * every - n);
        uint8_t note = (uint8_t)(48 + (k * 5) % 24), msg[3] = {0x90, note, (uint8_t)(60 + (k * 23) % 60)};
        ysfx_midi_event_t e = {0, off, 3, msg};
        ysfx_send_midi(fx, &e);
        if (k >= 1) {
            uint8_t off_msg[3] = {0x80, (uint8_t)(48 + ((k - 1) * 5) % 24), 0};
            ysfx_midi_event_t e2 = {0, off, 3, off_msg};
            ysfx_send_midi(fx, &e2);
        }
    }
    const uint32_t nin = std::min<uint32_t>(ysfx_get_num_inputs(fx), 4);
    const double *ins[4] = {inL.data(), inR.data(), sc.data(), sc.data()};
    const uint32_t nout = std::max<uint32_t>(ysfx_get_num_outputs(fx), 2);
    std::vector<std::vector<double>> outs(nout, std::vector<double>(kBlock));
    std::vector<double *> op(nout);
    for (uint32_t c = 0; c < nout; ++c) op[c] = outs[c].data();
    ysfx_process_double(fx, ins, op.data(), nin, nout, frames);
    for (uint32_t i = 0; i < frames; ++i) {
        o.l.push_back(outs[0][i]);
        o.r.push_back(outs[1][i]);
        if (!std::isfinite(outs[0][i]) || !std::isfinite(outs[1][i])) o.nonfinite = true;
    }
    ysfx_midi_event_t me;
    while (ysfx_receive_midi(fx, &me)) {
        o.midi.push_back((uint8_t)(me.offset & 255));
        o.midi.insert(o.midi.end(), me.data, me.data + me.size);
    }
}

// starts at `start` Hz, then (when `to` differs) only `srate` moves to `to`, as REAPER does
static bool render(const char *path, int set, double start, double to, Out &o)
{
    ysfx_t *fx = open_fx(path);
    if (!fx) return false;
    ysfx_set_sample_rate(fx, start);
    ysfx_set_block_size(fx, kBlock);
    ysfx_init(fx);
    std::vector<double> v = slider_set(fx, set);
    for (uint32_t i = 0; i < ysfx_max_sliders; ++i)
        if (ysfx_slider_exists(fx, i)) ysfx_slider_set_value(fx, i, v[i]);
    std::mt19937 rng(7);
    Out warm;
    run_block(fx, warm, 0, 0, start, rng);          // @slider and an empty @block at the start rate
    if (to != start) {
        // with ext_noinit REAPER moves `srate` alone; without it, it runs @init (and @slider) again
        ysfx_real *ni = ysfx_find_var(fx, "ext_noinit"), *sr = ysfx_find_var(fx, "srate");
        if (ni && *ni != 0 && sr) {
            *sr = to;
            // REAPER then runs @slider (not @init) before the first block at the new rate
            for (uint32_t i = 0; i < ysfx_max_sliders; ++i) {
                if (!ysfx_slider_exists(fx, i)) continue;
                const ysfx_real v = ysfx_slider_get_value(fx, i);
                ysfx_slider_set_value(fx, i, v + 1);
                ysfx_slider_set_value(fx, i, v);
                break;
            }
        } else
            ysfx_set_sample_rate(fx, to);
    }
    const uint64_t total = (uint64_t)(to * 2.0);
    for (uint64_t n = 0; n < total; n += kBlock) run_block(fx, o, n, kBlock, to, rng);
    ysfx_free(fx);
    return true;
}

int main(int argc, char **argv)
{
    double tol = 0, from = 0, to = 0;
    int failed = 0, count = 0;
    static const char *set_name[] = {"defaults", "max", "random 1", "random 2"};
    for (int a = 1; a < argc; ++a) {
        if (!strcmp(argv[a], "--tol") && a + 1 < argc) { tol = atof(argv[++a]); continue; }
        if (!strcmp(argv[a], "--from") && a + 1 < argc) { from = atof(argv[++a]); continue; }
        if (!strcmp(argv[a], "--to") && a + 1 < argc) { to = atof(argv[++a]); continue; }
        const char *path = argv[a];
        const char *name = strrchr(path, '/') ? strrchr(path, '/') + 1 : path;
        ++count;
        std::vector<std::string> errors;
        // up (buffers sized at the old rate are too short) and down
        std::vector<std::pair<double, double>> moves = {{44100, 96000}, {96000, 48000}};
        if (from > 0 && to > 0) moves = {{from, to}};
        for (auto mv : moves) {
            const double f0 = mv.first, f1 = mv.second;
            for (int set = 0; set < 4; ++set) {
                Out moved, fresh;
                if (!render(path, set, f0, f1, moved) || !render(path, set, f1, f1, fresh)) {
                    errors.push_back("does not compile:\n" + g_log);
                    break;
                }
                double maxd = 0;
                size_t first = moved.l.size();
                for (size_t i = 0; i < moved.l.size(); ++i) {
                    double d = std::max(std::fabs(moved.l[i] - fresh.l[i]), std::fabs(moved.r[i] - fresh.r[i]));
                    if (std::isnan(moved.l[i]) != std::isnan(fresh.l[i]) || std::isnan(moved.r[i]) != std::isnan(fresh.r[i])) d = INFINITY;
                    if (d > tol && first == moved.l.size()) first = i;
                    if (d > maxd) maxd = d;
                }
                char m[200];
                if (first < moved.l.size()) {
                    snprintf(m, sizeof m, "after %.0f -> %.0f Hz the sound differs from a fresh %.0f Hz instance (%s): max %.3g, first at sample %zu",
                             f0, f1, f1, set_name[set], maxd, first);
                    errors.push_back(m);
                }
                if (moved.midi != fresh.midi) {
                    snprintf(m, sizeof m, "after %.0f -> %.0f Hz the MIDI out differs from a fresh %.0f Hz instance (%s)", f0, f1, f1, set_name[set]);
                    errors.push_back(m);
                }
                if (moved.nonfinite) { snprintf(m, sizeof m, "NaN/Inf after %.0f -> %.0f Hz (%s)", f0, f1, set_name[set]); errors.push_back(m); }
            }
            if (!errors.empty() && errors.back().compare(0, 17, "does not compile:") == 0) break;
        }
        printf("%s %s\n", errors.empty() ? "ok  " : "FAIL", name);
        for (auto &e : errors) printf("    error: %s\n", e.c_str());
        failed += !errors.empty();
    }
    printf("\n%d of %d plugins failed the sample rate change\n", failed, count);
    return failed;
}
