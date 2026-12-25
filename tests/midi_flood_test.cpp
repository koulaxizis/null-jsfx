// MIDI flood test (2026-12-23): a block full of MIDI must not change what a JSFX remembers. The
// instruments keep the MIDI of a block in a queue of up to 256 events (4 values each) and play it at
// its offsets in @sample; their VST3/CLAP keep the same queue in an array of its own. A queue that
// runs into the memory of something else (Drum Kit's pads and Percussion's voice levels sat at 5000,
// inside the queue at 4000..5023, up to 4.7) changes the sound after such a block in the JSFX alone.
// For every JSFX given: block 0 brings 256 MIDI clock messages (0xF8, which no NULL plugin plays),
// then the plugin plays 1 s of notes; the same run with an empty block 0 must sound and send MIDI
// exactly the same from block 1 on (default --tol 0). Clock goes through midirecv like every short
// message, so it fills the queue as a dense CC or aftertouch stream would.
// Usage: midi_flood_test [--tol x] <plugin.jsfx> ...
// Exit code is the number of plugins that failed.
#include "ysfx.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

static void reporter(intptr_t, ysfx_log_level, const char *) {}

static ysfx_t *open_fx(const char *path)
{
    ysfx_config_t *cfg = ysfx_config_new();
    ysfx_guess_file_roots(cfg, path);
    ysfx_register_builtin_audio_formats(cfg);
    ysfx_set_log_reporter(cfg, &reporter);
    ysfx_t *fx = ysfx_new(cfg);
    ysfx_config_free(cfg);
    if (!ysfx_load_file(fx, path, 0) || !ysfx_compile(fx, ysfx_compile_no_gfx)) {
        ysfx_free(fx);
        return nullptr;
    }
    return fx;
}

static const uint32_t kBlock = 512;
static const double kSr = 48000;

struct Out { std::vector<double> l, r; std::vector<uint8_t> midi; bool nonfinite = false; };

// one block: the flood (block 0 only), then a note on/off pattern on channel 1 that touches the
// Drum Kit pads (36..51), the Percussion groove keys (24..40) and the keyboard instruments
static void run_block(ysfx_t *fx, Out &o, uint64_t n, bool flood)
{
    std::vector<double> inL(kBlock), inR(kBlock);
    for (uint32_t i = 0; i < kBlock; ++i) {
        double t = (double)(n + i) / kSr;
        inL[i] = 0.25 * std::sin(2 * M_PI * 220 * t);
        inR[i] = 0.25 * std::sin(2 * M_PI * 330 * t);
    }
    ysfx_time_info_t ti = {120.0, (uint32_t)ysfx_playback_playing, n / kSr, n / kSr * 2, {4, 4}};
    ysfx_set_time_info(fx, &ti);
    if (flood) {
        static const uint8_t clk[1] = {0xF8};
        for (int k = 0; k < 256; ++k) {
            ysfx_midi_event_t e = {0, (uint32_t)(k * kBlock / 256), 1, clk};
            ysfx_send_midi(fx, &e);
        }
    }
    const uint64_t every = (uint64_t)(kSr / 8);
    for (uint64_t k = (n + every - 1) / every; k * every < n + kBlock; ++k) {
        if (k == 0) continue;   // nothing in block 0 but the flood
        uint32_t off = (uint32_t)(k * every - n);
        uint8_t note = (uint8_t)(36 + (k * 5) % 16);
        if (k >= 2) {
            uint8_t off_msg[3] = {0x80, (uint8_t)(36 + ((k - 1) * 5) % 16), 0};
            ysfx_midi_event_t e2 = {0, off, 3, off_msg};
            ysfx_send_midi(fx, &e2);
        }
        uint8_t msg[3] = {0x90, note, (uint8_t)(60 + (k * 23) % 60)};
        ysfx_midi_event_t e = {0, off, 3, msg};
        ysfx_send_midi(fx, &e);
    }
    const uint32_t nin = std::min<uint32_t>(ysfx_get_num_inputs(fx), 4);
    const double *ins[4] = {inL.data(), inR.data(), inL.data(), inR.data()};
    const uint32_t nout = std::max<uint32_t>(ysfx_get_num_outputs(fx), 2);
    std::vector<std::vector<double>> outs(nout, std::vector<double>(kBlock));
    std::vector<double *> op(nout);
    for (uint32_t c = 0; c < nout; ++c) op[c] = outs[c].data();
    ysfx_process_double(fx, ins, op.data(), nin, nout, kBlock);
    ysfx_midi_event_t me;
    std::vector<uint8_t> mid;
    while (ysfx_receive_midi(fx, &me)) {
        if (me.size == 1 && me.data[0] == 0xF8) continue;   // the flood itself, passed on (Humanize delays it)
        mid.push_back((uint8_t)(me.offset & 255));
        mid.insert(mid.end(), me.data, me.data + me.size);
    }
    if (n == 0) return;   // block 0 holds the flood
    for (uint32_t i = 0; i < kBlock; ++i) {
        o.l.push_back(outs[0][i]);
        o.r.push_back(outs[1][i]);
        if (!std::isfinite(outs[0][i]) || !std::isfinite(outs[1][i])) o.nonfinite = true;
    }
    o.midi.insert(o.midi.end(), mid.begin(), mid.end());
}

static bool render(const char *path, bool flood, Out &o)
{
    ysfx_t *fx = open_fx(path);
    if (!fx) return false;
    ysfx_set_sample_rate(fx, kSr);
    ysfx_set_block_size(fx, kBlock);
    ysfx_init(fx);
    for (uint64_t n = 0; n < (uint64_t)kSr; n += kBlock) run_block(fx, o, n, flood && n == 0);
    ysfx_free(fx);
    return true;
}

int main(int argc, char **argv)
{
    double tol = 0;
    int failed = 0, count = 0, first = 1;
    if (argc > 2 && !strcmp(argv[1], "--tol")) { tol = atof(argv[2]); first = 3; }
    for (int a = first; a < argc; ++a) {
        const char *path = argv[a];
        const char *name = strrchr(path, '/') ? strrchr(path, '/') + 1 : path;
        ++count;
        Out quiet, flooded;
        if (!render(path, false, quiet) || !render(path, true, flooded)) {
            printf("FAIL %s (does not compile)\n", name);
            ++failed;
            continue;
        }
        double peak = 0, diff = 0;
        for (size_t i = 0; i < quiet.l.size(); ++i) {
            peak = std::max({peak, std::fabs(quiet.l[i]), std::fabs(quiet.r[i])});
            diff = std::max({diff, std::fabs(quiet.l[i] - flooded.l[i]), std::fabs(quiet.r[i] - flooded.r[i])});
        }
        if (flooded.nonfinite || !(diff <= tol) || quiet.midi != flooded.midi) {
            printf("FAIL %s: after a block of 256 MIDI events the sound differs by %.3g (peak %.3g)%s%s\n", name, diff, peak,
                   quiet.midi != flooded.midi ? ", the MIDI out differs" : "", flooded.nonfinite ? ", not finite" : "");
            ++failed;
        } else {
            printf("ok   %s (peak %.3g)\n", name, peak);
        }
    }
    printf("\n%d of %d plugins changed after a block full of MIDI\n", failed, count);
    return failed;
}
