// times 10 s of loop.f32 (stereo f32, 48 kHz) through a JSFX at block 512, Default sliders; then 3 s of silence.
// prints: cpu_pct(signal) cpu_pct(silence tail) pdc   (medians of 3 runs)
#include "ysfx.h"
#include <chrono>
#include <cstdio>
#include <vector>
#include <algorithm>
static void rep(intptr_t, ysfx_log_level, const char *) {}
int main(int argc, char **argv) {
    FILE *f = std::fopen(argv[2], "rb"); std::vector<float> src(48000 * 10 * 2);
    size_t got = std::fread(src.data(), 4, src.size(), f); std::fclose(f); src.resize(got);
    const double sr = 48000; const uint32_t B = 512; const size_t N = src.size() / 2, T = 48000 * 3;
    std::vector<double> sig, tail; double pdc = 0;
    for (int run = 0; run < 3; ++run) {
        ysfx_config_t *cfg = ysfx_config_new(); ysfx_guess_file_roots(cfg, argv[1]); ysfx_set_log_reporter(cfg, &rep);
        ysfx_t *fx = ysfx_new(cfg); ysfx_config_free(cfg);
        if (!ysfx_load_file(fx, argv[1], 0) || !ysfx_compile(fx, ysfx_compile_no_gfx)) { std::printf("compile_error\n"); return 1; }
        ysfx_set_sample_rate(fx, sr); ysfx_set_block_size(fx, B); ysfx_init(fx);
        const uint32_t nin0 = ysfx_get_num_inputs(fx), nin = nin0 > 2 ? (nin0 > 4 ? nin0 : 4) : 2, nout = std::max<uint32_t>(2, ysfx_get_num_outputs(fx));
        const bool inst = nin0 == 0;
        std::vector<std::vector<double>> in(std::max<uint32_t>(nin, 2), std::vector<double>(B)), out(nout, std::vector<double>(B));
        std::vector<const double *> ip; std::vector<double *> op;
        for (auto &v : in) ip.push_back(v.data()); for (auto &v : out) op.push_back(v.data());
        ysfx_time_info_t ti = {120.0, ysfx_playback_playing, 0, 0, {4, 4}};
        static const uint8_t ph[] = {48, 55, 60, 64, 67, 60, 52, 59};
        double tsig = 0, ttail = 0; uint64_t pos = 0; int note = 0;
        for (size_t n = 0; n < N + T; n += B) {
            for (uint32_t i = 0; i < B; ++i) {
                size_t k = n + i; double l = k < N ? src[2 * k] : 0, r = k < N ? src[2 * k + 1] : 0;
                in[0][i] = l; in[1][i] = r; for (uint32_t c = 2; c < in.size(); ++c) in[c][i] = 0.5 * (l + r);
            }
            if (n < N && (n / B) % 12 == 0) { // MIDI: a note every ~0.128 s, off for the previous
                uint8_t on[3] = {0x90, ph[note % 8], 100}, off[3] = {0x80, ph[(note + 7) % 8], 0};
                ysfx_midi_event_t e1 = {0, 0, 3, off}, e2 = {0, 1, 3, on}; ysfx_send_midi(fx, &e1); ysfx_send_midi(fx, &e2); ++note;
            }
            ysfx_set_time_info(fx, &ti);
            auto t0 = std::chrono::steady_clock::now();
            ysfx_process_double(fx, ip.data(), op.data(), nin0 == 0 ? 0 : nin, nout, B);
            double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            ysfx_midi_event_t me; while (ysfx_receive_midi(fx, &me)) {}
            (n < N ? tsig : ttail) += dt;
            ti.time_position += B / sr; ti.beat_position += B / sr * 2.0;
        }
        (void)inst; pdc = ysfx_get_pdc_delay(fx);
        sig.push_back(100 * tsig / (N / sr)); tail.push_back(100 * ttail / (T / sr)); ysfx_free(fx);
    }
    std::sort(sig.begin(), sig.end()); std::sort(tail.begin(), tail.end());
    std::printf("%.4f %.4f %g\n", sig[1], tail[1], pdc);
}
