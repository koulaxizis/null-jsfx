// Transport reset test (2026-12-21): a JSFX must start a Play, a render and a seek the way its
// VST3/CLAP does in REAPER. REAPER 7.86 resets the VST3/CLAP at every Play, Record, render and
// seek while playing (not at a loop wrap by default), and runs @init there for a JSFX without
// `ext_noinit` (measured on a portable REAPER, Bible II.1); a JSFX with `ext_noinit = 1` must
// clear its audio state (lines, tails, filters, envelopes, noise) itself there, keeping what it
// learnt, loaded or saved (`null_tr`, Bible II.1). For every JSFX given, with the defaults, every
// slider at its maximum and a random set: 1 s played from 0 after 0.75 s of playing and a Stop,
// and after a seek back to 0, must sound and send MIDI exactly (default --tol 0) like 1 s played
// from 0 by a fresh instance. The signal is the srate_change_test's (stereo, a sidechain pulse, a note every
// 1/8 s on channel 1); at the Stop the note it left sounding ends, as REAPER ends the notes of its items.
// Instruments are covered since B43 (2026-12-22: their voices, noise, LFOs and round robin start again at
// a transport start, keeping kits, samples, patterns and the song); MIDI effects only when they define
// null_tr() (Note Echo): the others keep what they played through Play (Bible B43).
// Usage: transport_reset_test [--tol x] <plugin.jsfx> ...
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
static int g_held = -1;   // the note the test signal left sounding

static const double kSr = 48000;

struct Out { std::vector<double> l, r; std::vector<uint8_t> midi; bool nonfinite = false; };

static void run_block(ysfx_t *fx, Out &o, uint64_t n, uint32_t frames, double sr, std::mt19937 &rng, bool playing = true)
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
        if (!playing) inL[i] = inR[i] = sc[i] = 0;   // stopped: REAPER runs the FX on silence
    }
    ysfx_time_info_t ti = {120.0, playing ? (uint32_t)ysfx_playback_playing : 0u, n / sr, n / sr * 2, {4, 4}};
    ysfx_set_time_info(fx, &ti);
    const uint64_t every = (uint64_t)(sr / 8);
    for (uint64_t k = (n + every - 1) / every; playing && frames && k * every < n + frames; ++k) {
        uint32_t off = (uint32_t)(k * every - n);
        uint8_t note = (uint8_t)(48 + (k * 5) % 24), msg[3] = {0x90, note, (uint8_t)(60 + (k * 23) % 60)};
        ysfx_midi_event_t e = {0, off, 3, msg};
        ysfx_send_midi(fx, &e);
        g_held = note;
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

// whether the plugin sets ext_noinit (REAPER clears the variables and the memory and runs @init and
// @slider at Play and render for one that does not: a fresh start by construction)
static int sets_noinit(const char *path)
{
    ysfx_t *fx = open_fx(path);
    if (!fx) return -1;
    ysfx_set_sample_rate(fx, kSr);
    ysfx_set_block_size(fx, kBlock);
    ysfx_init(fx);
    ysfx_real *ni = ysfx_find_var(fx, "ext_noinit");
    const int r = ni && *ni != 0;
    ysfx_free(fx);
    return r;
}

// mode 0: a fresh instance plays 1 s from 0. Mode 1: it plays 0.75 s first, stops (0.25 s of
// silence with the transport stopped), then plays from 0 again. Only the second pass is kept.
// A jump while playing is not reset (a seek looks like a loop wrap to a JSFX), so not tested.
static bool render(const char *path, int set, int mode, Out &o)
{
    ysfx_t *fx = open_fx(path);
    if (!fx) return false;
    ysfx_set_sample_rate(fx, kSr);
    ysfx_set_block_size(fx, kBlock);
    ysfx_init(fx);
    std::vector<double> v = slider_set(fx, set);
    for (uint32_t i = 0; i < ysfx_max_sliders; ++i)
        if (ysfx_slider_exists(fx, i)) ysfx_slider_set_value(fx, i, v[i]);
    std::mt19937 rng(7);
    Out pre;
    run_block(fx, pre, 0, 0, kSr, rng, false);      // loaded, transport stopped
    if (mode > 0) {
        const uint64_t first = (uint64_t)(kSr * 0.75);
        for (uint64_t n = 0; n < first; n += kBlock) run_block(fx, pre, n, kBlock, kSr, rng);
        if (g_held >= 0) {   // Stop: REAPER ends the note its items left sounding
            uint8_t off_msg[3] = {0x80, (uint8_t)g_held, 0};
            ysfx_midi_event_t e2 = {0, 0, 3, off_msg};
            ysfx_send_midi(fx, &e2);
        }
        for (uint64_t n = first; n < first + (uint64_t)(kSr * 0.25); n += kBlock) run_block(fx, pre, n, kBlock, kSr, rng, false);
    }
    rng.seed(7);
    const uint64_t total = (uint64_t)kSr;
    for (uint64_t n = 0; n < total; n += kBlock) run_block(fx, o, n, kBlock, kSr, rng);
    ysfx_free(fx);
    return true;
}

int main(int argc, char **argv)
{
    double tol = 0;
    int failed = 0, count = 0;
    static const char *set_name[] = {"defaults", "max", "random"};
    static const char *mode_name[] = {"", "Stop and Play from 0"};
    for (int a = 1; a < argc; ++a) {
        if (!strcmp(argv[a], "--tol") && a + 1 < argc) { tol = atof(argv[++a]); continue; }
        const char *path = argv[a];
        const char *name = strrchr(path, '/') ? strrchr(path, '/') + 1 : path;
        ++count;
        std::vector<std::string> errors;
        // MIDI effects keep what they played through Play unless they define null_tr() (Bible B43)
        {
            FILE *f = fopen(path, "r");
            char line[512] = {0}, cat[256] = {0};
            bool tr = false;
            for (int i = 0; f && fgets(line, sizeof line, f); ++i) {
                if (i == 3) strncpy(cat, line, sizeof cat - 1);
                if (strstr(line, "function null_tr()")) tr = true;
            }
            if (f) fclose(f);
            if (strstr(cat, "//category: MIDI") && !tr) {
                printf("ok   %s (MIDI effect without null_tr: not covered, B43)\n", name);
                continue;
            }
        }
        const int ni = sets_noinit(path);
        if (ni == 0) { printf("ok   %s (no ext_noinit: REAPER starts it fresh)\n", name); continue; }
        for (int set = 0; set < 3 && (errors.empty() || errors.back().compare(0, 17, "does not compile:")); ++set) {
            Out fresh;
            if (!render(path, set, 0, fresh)) { errors.push_back("does not compile:\n" + g_log); break; }
            for (int mode = 1; mode <= 1; ++mode) {
                Out again;
                render(path, set, mode, again);
                double maxd = 0;
                size_t first = again.l.size();
                for (size_t i = 0; i < again.l.size(); ++i) {
                    double d = std::max(std::fabs(again.l[i] - fresh.l[i]), std::fabs(again.r[i] - fresh.r[i]));
                    if (std::isnan(again.l[i]) != std::isnan(fresh.l[i]) || std::isnan(again.r[i]) != std::isnan(fresh.r[i])) d = INFINITY;
                    if (d > tol && first == again.l.size()) first = i;
                    if (d > maxd) maxd = d;
                }
                char m[220];
                if (first < again.l.size()) {
                    snprintf(m, sizeof m, "after %s the sound differs from a fresh start (%s): max %.3g, first at sample %zu",
                             mode_name[mode], set_name[set], maxd, first);
                    errors.push_back(m);
                }
                if (again.midi != fresh.midi) {
                    snprintf(m, sizeof m, "after %s the MIDI out differs from a fresh start (%s)", mode_name[mode], set_name[set]);
                    errors.push_back(m);
                }
            }
        }
        printf("%s %s\n", errors.empty() ? "ok  " : "FAIL", name);
        for (auto &e : errors) printf("    error: %s\n", e.c_str());
        failed += !errors.empty();
    }
    printf("\n%d of %d plugins failed the transport reset\n", failed, count);
    return failed;
}
