// Renders a JSFX @gfx section to a PNG with ysfx built with YSFX_GFX=ON.
// Usage: gfx_render plugin.jsfx out.png [width height [slider1 [slider2 ...]]]
// Build: g++ -O2 -std=c++17 -I <ysfx>/include -I <ysfx>/thirdparty/stb gfx_render.cpp <ysfx>/build/libysfx.a \
//          -lfreetype -lfontconfig -lpthread -ldl -o gfx_render     (see build.sh)
#include "ysfx.h"
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <vector>
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

static void reporter(intptr_t, ysfx_log_level level, const char *msg)
{
    if (level == ysfx_log_error || level == ysfx_log_warning)
        fprintf(stderr, "%s: %s\n", ysfx_log_level_string(level), msg);
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: %s plugin.jsfx out.png [width height [slider values...]]\n", argv[0]);
        return 2;
    }
    ysfx_config_t *cfg = ysfx_config_new();
    ysfx_set_log_reporter(cfg, &reporter);
    // the Data folder next to Effects (Drum Kit's kits, when tools/fetch_sounds.sh put them there)
    // and the WAV/FLAC readers, so a plugin with filename: lines draws what it loaded
    ysfx_guess_file_roots(cfg, argv[1]);
    ysfx_register_builtin_audio_formats(cfg);
    ysfx_t *fx = ysfx_new(cfg);
    ysfx_config_free(cfg);
    if (!ysfx_load_file(fx, argv[1], 0) || !ysfx_compile(fx, 0)) {
        fprintf(stderr, "cannot load/compile %s\n", argv[1]);
        return 1;
    }
    uint32_t dim[2] = {0, 0};
    ysfx_get_gfx_dim(fx, dim);
    uint32_t w = argc > 4 ? (uint32_t)atoi(argv[3]) : (dim[0] ? dim[0] : 400);
    uint32_t h = argc > 4 ? (uint32_t)atoi(argv[4]) : (dim[1] ? dim[1] : 300);
    ysfx_set_sample_rate(fx, 48000);
    ysfx_set_block_size(fx, 256);
    ysfx_init(fx);
    for (int i = 5, s = 0; i < argc; ++i, ++s)
        ysfx_slider_set_value(fx, (uint32_t)s, atof(argv[i]));
    // run ~1.2 s of a music-like stereo signal (kick every 0.5 s, bass, chord, hats) so
    // @slider/@block/@sample see the values and meters/scopes have something to show
    // NULL_GFX_SIDECHAIN="delay gain noise" also feeds the sidechain (inputs 3/4) with the
    // signal, and the main with the signal delayed by delay samples, times gain, plus noise
    // (Null Test's screenshot); unset, only the main is fed, as before
    const char *sc = getenv("NULL_GFX_SIDECHAIN");
    int scDelay = 0;
    double scGain = 1.0, scNoise = 0.0;
    if (sc)
        sscanf(sc, "%d %lf %lf", &scDelay, &scGain, &scNoise);
    // NULL_GFX_STATE="v1 v2 ..." hands the plugin a saved @serialize state (the numbers as REAPER
    // stores them, 32-bit floats), NULL_GFX_PLAY="seconds blocks" plays the transport from that
    // position for that many blocks of 256 and runs @gfx every 8 blocks while it plays (Spectral
    // Edit's spectrogram is drawn as it plays); unset, the transport stays stopped, as before
    if (const char *st = getenv("NULL_GFX_STATE")) {
        std::vector<uint8_t> bytes;
        for (const char *p = st; *p;) {
            char *end = nullptr;
            const float v = strtof(p, &end);
            if (end == p) break;
            const uint8_t *b = reinterpret_cast<const uint8_t *>(&v);
            bytes.insert(bytes.end(), b, b + 4);
            p = end;
        }
        ysfx_state_t *cur = ysfx_save_state(fx);
        ysfx_state_t s2 = *cur;
        s2.data = bytes.data();
        s2.data_size = bytes.size();
        ysfx_load_state(fx, &s2);
        ysfx_state_free(cur);
    }
    // NULL_GFX_WAV=file.wav feeds both inputs with a mono 32-bit float WAV instead (all of it;
    // Feedback Finder's screenshot plays the ring-out of tests/feedback_finder_test --wav)
    std::vector<float> wav;
    if (const char *wp = getenv("NULL_GFX_WAV")) {
        FILE *f = fopen(wp, "rb");
        if (f) {
            fseek(f, 0, SEEK_END);
            const long sz = ftell(f);
            if (sz > 44) {
                wav.resize((size_t)(sz - 44) / 4);
                fseek(f, 44, SEEK_SET);
                if (fread(wav.data(), 4, wav.size(), f) != wav.size()) wav.clear();
            }
            fclose(f);
        }
        if (wav.empty()) {
            fprintf(stderr, "cannot read %s (a mono 32-bit float WAV)\n", wp);
            return 1;
        }
    }
    double playPos = 0.0;
    int blocks = wav.empty() ? 225 : (int)(wav.size() / 256);
    const char *play = getenv("NULL_GFX_PLAY");
    if (play)
        sscanf(play, "%lf %d", &playPos, &blocks);
    std::vector<uint8_t> px((size_t)w * h * 4, 0);
    ysfx_gfx_config_t gc = {};
    gc.pixel_width = w;
    gc.pixel_height = h;
    gc.pixel_stride = 4 * w;
    gc.pixels = px.data();
    gc.scale_factor = 1.0;
    std::vector<double> i0(256), i1(256), i2(256), i3(256), o0(256), o1(256);
    std::vector<double> h0(65536), h1(65536);
    const double *ins[4] = {i0.data(), i1.data(), i2.data(), i3.data()};
    double *outs[2] = {o0.data(), o1.data()};
    uint32_t seed = 1;
    long n = 0;
    if (play) {
        ysfx_gfx_setup(fx, &gc);
        ysfx_gfx_update_mouse(fx, 0, -1, -1, 0, 0, 0);
    }
    for (int b = 0; b < blocks; ++b) {
        if (play) {
            ysfx_time_info_t ti = {};
            ti.tempo = 120;
            ti.playback_state = ysfx_playback_playing;
            ti.time_position = playPos + n / 48000.0;
            ti.beat_position = ti.time_position * 2;
            ti.time_signature[0] = 4;
            ti.time_signature[1] = 4;
            ysfx_set_time_info(fx, &ti);
        }
        for (int k = 0; k < 256; ++k, ++n) {
            const double t = n / 48000.0, tk = std::fmod(t, 0.5), th = std::fmod(t, 0.125);
            seed = seed * 1664525u + 1013904223u;
            const double noise = (seed >> 9) / 4194304.0 - 1.0;
            const double kick = 0.7 * std::exp(-tk * 18) * std::sin(2 * M_PI * (50 + 90 * std::exp(-tk * 40)) * tk);
            const double bass = 0.18 * std::sin(2 * M_PI * 55 * t);
            const double chordL = 0.06 * (std::sin(2 * M_PI * 220 * t) + std::sin(2 * M_PI * 277.2 * t) + std::sin(2 * M_PI * 329.6 * t));
            const double chordR = 0.06 * (std::sin(2 * M_PI * 220.7 * t + 0.4) + std::sin(2 * M_PI * 276.6 * t + 1.1) + std::sin(2 * M_PI * 330.4 * t + 2.0));
            const double hat = 0.08 * std::exp(-th * 60) * noise;
            i0[k] = kick + bass + chordL + hat;
            i1[k] = kick + bass + chordR - 0.6 * hat;
            if (!wav.empty())
                i0[k] = i1[k] = wav[(size_t)n];
            if (sc) {
                h0[n & 65535] = i0[k];
                h1[n & 65535] = i1[k];
                i2[k] = i0[k];
                i3[k] = i1[k];
                const long d = n - scDelay;
                i0[k] = (d >= 0 ? scGain * h0[d & 65535] : 0.0) + scNoise * noise;
                i1[k] = (d >= 0 ? scGain * h1[d & 65535] : 0.0) - scNoise * noise;
            }
        }
        ysfx_process_double(fx, ins, outs, sc ? 4 : 2, 2, 256);
        if (play && b % 8 == 7)
            ysfx_gfx_run(fx);
    }

    ysfx_gfx_setup(fx, &gc);
    ysfx_gfx_update_mouse(fx, 0, -1, -1, 0, 0, 0);
    for (int i = 0; i < 2; ++i) ysfx_gfx_run(fx);

    // BGRA (little-endian) -> RGBA, opaque
    for (size_t i = 0; i < px.size(); i += 4) {
        uint8_t b = px[i];
        px[i] = px[i + 2];
        px[i + 2] = b;
        px[i + 3] = 255;
    }
    if (!stbi_write_png(argv[2], (int)w, (int)h, 4, px.data(), (int)w * 4)) {
        fprintf(stderr, "cannot write %s\n", argv[2]);
        return 1;
    }
    ysfx_free(fx);
    return 0;
}
