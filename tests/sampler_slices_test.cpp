// NULL JSFX - Sampler: Slice Mode (Equal, Transient, Beat).
// SPDX-License-Identifier: MIT
//
// usage: sampler_slices_test <DATA/Effects/null_jsfx> <scratch dir> [old sampler.jsfx]
//
// Writes a drum-like loop (2 s at 44.1 kHz, eight hits a quarter second apart at different
// levels, and a soft ninth hit between the first two) into a scratch Data/null_jsfx_samples
// folder, plays it with the Sampler and checks:
//   - Transient finds every hit: Slices 16 and Sensitivity 100 give 9 slices (the start and the 8 hits after it),
//     each slice starting at most one and a half windows before its hit and not after it;
//   - Slices 8 keeps the 7 loudest hits (the soft one goes), and Sensitivity 0 finds fewer than 100;
//   - Beat at 120 BPM, Slice Grid 1/8, cuts 8 slices of 11025 frames, and a key past the last
//     slice plays nothing;
//   - the GFX JSFX plays a phrase over the slices exactly as the plain JSFX does (0), and the
//     native DSP (SamplerDSP.hpp, the file read by SamplerRead.hpp) within 1e-5, in every mode;
//   - with an older sampler.jsfx given, Equal slices play exactly as they did before (0).
// Exit code 0 when every check passes.
//
// build: g++ -O2 -std=c++17 -I <ysfx>/include -I native/common -I native/plugins/sampler
//        tests/sampler_slices_test.cpp libysfx.a -lpthread -ldl

#include <ysfx.h>

#include "SamplerDSP.hpp"
#include "SamplerRead.hpp"
#include "SamplerSliders.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <vector>

static int g_fail = 0;

static void check(bool ok, const std::string& what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok)
        ++g_fail;
}

static constexpr uint32_t kBlock = 512;
static constexpr int kSr = 44100;
// the hits: frame and level
static const double kHitT[] = { 0.0, 0.25, 0.375, 0.5, 0.75, 1.0, 1.25, 1.5, 1.75 };
static const double kHitL[] = { 1.0, 0.5, 0.15, 0.8, 0.3, 1.0, 0.5, 0.8, 0.3 };
static constexpr int kHits = 9;

// a 16-bit mono WAV: each hit a burst of noise (Park-Miller) and an 80 Hz thump, both decaying
static void writeWav(const std::string& path)
{
    const int n = 2 * kSr;
    std::vector<double> x(size_t(n), 0.0);
    double seed = 4711;
    for (int h = 0; h < kHits; ++h)
    {
        const int a = int(std::lround(kHitT[h] * kSr));
        for (int i = a; i < n; ++i)
        {
            const double t = double(i - a) / kSr;
            seed = std::fmod(seed * 16807.0, 2147483647.0);
            const double nz = seed / 2147483647.0 * 2.0 - 1.0;
            x[size_t(i)] += kHitL[h] * (0.5 * nz * std::exp(-t / 0.02) + 0.5 * std::sin(2 * M_PI * 80 * t) * std::exp(-t / 0.06));
        }
    }
    std::vector<int16_t> d(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i)
        d[size_t(i)] = int16_t(std::lround(std::max(-1.0, std::min(1.0, 0.7 * x[size_t(i)])) * 32000.0));
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f)
        return;
    auto u32 = [f](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [f](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    const uint32_t bytes = uint32_t(d.size() * 2);
    std::fwrite("RIFF", 1, 4, f); u32(36 + bytes); std::fwrite("WAVE", 1, 4, f);
    std::fwrite("fmt ", 1, 4, f); u32(16); u16(1); u16(1); u32(uint32_t(kSr)); u32(uint32_t(kSr) * 2); u16(2); u16(16);
    std::fwrite("data", 1, 4, f); u32(bytes);
    std::fwrite(d.data(), 2, d.size(), f);
    std::fclose(f);
}

static ysfx_t* load(const std::string& path, const std::string& dataRoot)
{
    ysfx_config_t* cfg = ysfx_config_new();
    ysfx_register_builtin_audio_formats(cfg);
    ysfx_guess_file_roots(cfg, path.c_str());
    ysfx_set_data_root(cfg, dataRoot.c_str());
    ysfx_t* fx = ysfx_new(cfg);
    ysfx_config_free(cfg);
    if (!ysfx_load_file(fx, path.c_str(), 0) || !ysfx_compile(fx, ysfx_compile_no_gfx))
    {
        check(false, path + " compiles");
        ysfx_free(fx);
        return nullptr;
    }
    ysfx_set_sample_rate(fx, kSr);
    ysfx_set_block_size(fx, kBlock);
    ysfx_init(fx);
    return fx;
}

// sliders are 1-based here; then @slider runs
static void set(ysfx_t* fx, uint32_t slider, double v)
{
    ysfx_slider_set_value(fx, slider - 1, v);
}

static void apply(ysfx_t* fx)
{
    // a block of silence runs @slider and @block
    std::vector<double> z(kBlock, 0.0), o(kBlock);
    const double* ins[2] = { z.data(), z.data() };
    double* outs[2] = { o.data(), o.data() };
    ysfx_process_double(fx, ins, outs, 0, 2, kBlock);
}

static double var(ysfx_t* fx, const char* name)
{
    ysfx_real* p = ysfx_find_var(fx, name);
    return p ? *p : -12345.0;
}

static std::vector<double> starts(ysfx_t* fx)
{
    const int n = int(var(fx, "sl_cnt"));
    const uint32_t slt = uint32_t(var(fx, "SLT"));
    std::vector<double> s(size_t(std::max(0, n) + 1));
    if (n > 0 && n <= 64)
        ysfx_read_vmem(fx, slt, s.data(), uint32_t(n + 1));
    return s;
}

// keys from the slice key (+ first) up, one every 0.15 s, held 0.1 s; 3 s; 120 BPM, playing
static std::vector<double> play(ysfx_t* fx, int keys, int first = 0)
{
    ysfx_time_info_t ti {};
    ti.tempo = 120;
    ti.playback_state = ysfx_playback_playing;
    ti.time_position = 0;
    ti.beat_position = 0;
    ti.time_signature[0] = 4;
    ti.time_signature[1] = 4;
    const size_t n = size_t(3 * kSr);
    std::vector<double> out(2 * n), l(kBlock, 0.0), ol(kBlock), orr(kBlock);
    const size_t step = size_t(0.15 * kSr), hold = size_t(0.1 * kSr);
    for (size_t pos = 0; pos < n; pos += kBlock)
    {
        const uint32_t m = uint32_t(std::min<size_t>(kBlock, n - pos));
        ysfx_set_time_info(fx, &ti);
        for (size_t k = 0; k < size_t(keys); ++k)
        {
            const size_t on = k * step + 100, off = on + hold;
            for (size_t at : { on, off })
                if (at >= pos && at < pos + m)
                {
                    const uint8_t msg[3] = { uint8_t(at == on ? 0x90 : 0x80), uint8_t(36 + first + int(k)), 100 };
                    ysfx_midi_event_t ev {};
                    ev.offset = uint32_t(at - pos);
                    ev.size = 3;
                    ev.data = msg;
                    ysfx_send_midi(fx, &ev);
                }
        }
        const double* ins[2] = { l.data(), l.data() };
        double* outs[2] = { ol.data(), orr.data() };
        ysfx_process_double(fx, ins, outs, 0, 2, m);
        for (uint32_t i = 0; i < m; ++i)
        {
            out[2 * (pos + i)] = ol[i];
            out[2 * (pos + i) + 1] = orr[i];
        }
        ti.time_position += double(m) / kSr;
        ti.beat_position += double(m) / kSr * 2.0;
    }
    return out;
}

// the same phrase through the native DSP: the sliders of the JSFX (1-based, from slider2)
static std::vector<double> playNative(const std::string& file, const double* jsfxSliders, int keys)
{
    nullsmp::SampleFile f;
    nullsmp::readSample(file.c_str(), f, nullsmp::kMaxValues);
    std::vector<double> data(f.data.begin(), f.data.end()), eng;
    double h = 256;
    nullsmp::makeEnergy(data.data(), f.channels, double(data.size() / size_t(f.channels)), eng, h);
    static nullsmp::Sampler dsp; // large: not on the stack
    dsp = nullsmp::Sampler();
    dsp.setSampleRate(kSr);
    double v[nullsmp::kNumParams];
    for (uint32_t i = 0; i < nullsmp::kNumParams; ++i)
        v[i] = jsfxSliders[i + 2];
    dsp.setParams(v);
    dsp.setSample(data, f.channels, f.sampleRate, eng, h);
    dsp.setParams(v);
    const size_t n = size_t(3 * kSr);
    std::vector<double> out(2 * n);
    std::vector<float> ol(kBlock), orr(kBlock);
    const size_t step = size_t(0.15 * kSr), hold = size_t(0.1 * kSr);
    // the JSFX's first block (apply) ran before the phrase: it played nothing
    for (size_t pos = 0; pos < n; pos += kBlock)
    {
        const uint32_t m = uint32_t(std::min<size_t>(kBlock, n - pos));
        std::vector<nullsmp::MidiEv> ev;
        for (size_t k = 0; k < size_t(keys); ++k)
        {
            const size_t on = k * step + 100, off = on + hold;
            for (size_t at : { on, off })
                if (at >= pos && at < pos + m)
                    ev.push_back({ uint32_t(at - pos), uint8_t(at == on ? 0x90 : 0x80), uint8_t(36 + k), 100 });
        }
        std::sort(ev.begin(), ev.end(), [](const nullsmp::MidiEv& a, const nullsmp::MidiEv& b) { return a.offset < b.offset; });
        dsp.beginBlock(ev.data(), uint32_t(ev.size()), false, 120);
        dsp.process(ol.data(), orr.data(), m);
        for (uint32_t i = 0; i < m; ++i)
        {
            out[2 * (pos + i)] = ol[i];
            out[2 * (pos + i) + 1] = orr[i];
        }
    }
    return out;
}

static double maxDiff(const std::vector<double>& a, const std::vector<double>& b)
{
    double d = a.size() == b.size() ? 0.0 : 1e9;
    for (size_t i = 0; i < std::min(a.size(), b.size()); ++i)
        d = std::max(d, std::fabs(a[i] - b[i]));
    return d;
}

static double peak(const std::vector<double>& a, size_t from, size_t to)
{
    double p = 0.0;
    for (size_t i = 2 * from; i < std::min(a.size(), 2 * to); ++i)
        p = std::max(p, std::fabs(a[i]));
    return p;
}

// Slices (option index), Slice Mode, Sensitivity, Slice Grid
static void slices(ysfx_t* fx, double opt, double mode, double sens, double grid)
{
    set(fx, 2, 0);  // One-shot
    set(fx, 22, opt);
    set(fx, 23, 36);
    set(fx, 26, mode);
    set(fx, 27, sens);
    set(fx, 28, grid);
    apply(fx);
}

int main(int argc, char** argv)
{
    if (argc < 3)
    {
        std::fprintf(stderr, "usage: sampler_slices_test <DATA/Effects/null_jsfx> <scratch dir> [old sampler.jsfx]\n");
        return 2;
    }
    const std::string dir = argv[1];
    const std::string data = std::string(argv[2]);
    ::mkdir(data.c_str(), 0755);
    ::mkdir((data + "/null_jsfx_samples").c_str(), 0755);
    writeWav(data + "/null_jsfx_samples/loop.wav");
    const std::string plain = dir + "/sampler.jsfx", gfx = dir + "/gfx/sampler_gfx.jsfx";

    ysfx_t* fx = load(plain, data);
    if (!fx)
        return 1;
    apply(fx);
    check(var(fx, "file_ok") == 1 && var(fx, "nfr") == 2 * kSr, "the loop is read (2 s mono)");

    // Transient, Slices 16, Sensitivity 100: the start and the 8 hits after it
    slices(fx, 3, 1, 100, 2);
    const double h = var(fx, "sl_h"); // the window, once Transient has looked at the file
    std::vector<double> s = starts(fx);
    check(var(fx, "sl_cnt") == 9, "Transient, Slices 16: 9 slices (found " + std::to_string(int(var(fx, "sl_cnt"))) + ")");
    bool near = s.size() == 10 && s[0] == 0 && s[9] == 2 * kSr;
    for (int k = 1; near && k < 9; ++k)
    {
        const double hit = std::lround(kHitT[k] * kSr);
        near = s[size_t(k)] <= hit && s[size_t(k)] >= hit - 1.5 * h;
        if (!near) std::printf("     slice %d starts at %g, the hit is at %g\n", k, s[size_t(k)], hit);
    }
    check(near, "Transient: each slice starts at most 1.5 windows before its hit");

    // Slices 8: the soft hit goes
    slices(fx, 2, 1, 100, 2);
    s = starts(fx);
    bool loud = var(fx, "sl_cnt") == 8 && s.size() == 9;
    for (size_t k = 1; loud && k < 8; ++k)
        loud = std::fabs(s[k] - 0.375 * kSr) > 2 * h;
    check(loud, "Transient, Slices 8: the 7 loudest hits, without the soft one");

    // Sensitivity 0 and 100 on the same file: never more slices at the lower one
    slices(fx, 5, 1, 0, 2);
    const double c0 = var(fx, "sl_cnt");
    slices(fx, 5, 1, 100, 2);
    const double c100 = var(fx, "sl_cnt");
    check(c0 < c100 && c100 >= 9, "Sensitivity 0 finds fewer hits than 100 (" + std::to_string(int(c0)) + ", " + std::to_string(int(c100)) + ")");

    // Beat, 120 BPM, 1/8: 8 slices of 11025 frames; key 8 above plays nothing
    slices(fx, 4, 2, 50, 1);
    std::vector<double> b = play(fx, 10);
    const size_t step = size_t(0.15 * kSr);
    check(peak(b, 7 * step + 100, 7 * step + 2000) > 0.01, "Beat: the 8th slice plays");
    check(peak(play(fx, 1, 8), 0, size_t(3 * kSr)) == 0, "Beat: the key after the 8th slice plays nothing");
    ysfx_free(fx);

    // the GFX JSFX plays every mode exactly as the plain JSFX
    const double modes[][4] = { { 2, 0, 50, 2 }, { 3, 1, 50, 2 }, { 2, 1, 80, 2 }, { 4, 2, 50, 1 }, { 3, 2, 50, 3 } };
    for (const auto& m : modes)
    {
        ysfx_t* a = load(plain, data);
        ysfx_t* g = load(gfx, data);
        if (!a || !g)
            return 1;
        slices(a, m[0], m[1], m[2], m[3]);
        slices(g, m[0], m[1], m[2], m[3]);
        double sl[29];
        for (uint32_t i = 1; i <= 28; ++i)
            sl[i] = ysfx_slider_get_value(a, i - 1);
        const std::vector<double> pa = play(a, 16);
        const double d = maxDiff(pa, play(g, 16));
        char what[160];
        std::snprintf(what, sizeof what, "GFX = plain, Slices %g, Slice Mode %g, Sensitivity %g, Grid %g (%.3g)", m[0], m[1], m[2], m[3], d);
        check(d == 0, what);
        const double dn = maxDiff(pa, playNative(data + "/null_jsfx_samples/loop.wav", sl, 16));
        std::snprintf(what, sizeof what, "native = JSFX within 1e-5, Slices %g, Slice Mode %g, Sensitivity %g, Grid %g (%.3g)", m[0], m[1], m[2], m[3], dn);
        check(dn <= 1e-5 && peak(pa, 0, size_t(3 * kSr)) > 0.01, what);
        ysfx_free(a);
        ysfx_free(g);
    }

    // Equal plays as the older Sampler did
    if (argc > 3)
    {
        for (double opt : { 1.0, 2.0, 5.0 })
        {
            ysfx_t* a = load(plain, data);
            ysfx_t* o = load(argv[3], data);
            if (!a || !o)
                return 1;
            slices(a, opt, 0, 50, 2);
            set(o, 2, 0); set(o, 22, opt); set(o, 23, 36); apply(o);
            const double d = maxDiff(play(a, 16), play(o, 16));
            check(d == 0, "Equal, Slices option " + std::to_string(int(opt)) + " sounds as before (" + std::to_string(d) + ")");
            ysfx_free(a);
            ysfx_free(o);
        }
    }

    std::printf("sampler_slices_test: %d failed\n", g_fail);
    return g_fail ? 1 : 0;
}
