// NULL JSFX - Sampler: a file dropped on the GFX interface, by its full path.
// SPDX-License-Identifier: MIT
//
// usage: sampler_path_test <DATA/Effects/null_jsfx> <scratch dir>
//
// The GFX JSFX keeps a dropped file's full path in #sm_path and saves it with @serialize. This
// test writes the state REAPER would save for such a path and checks, at 44.1 and 96 kHz:
//   - a WAV outside the Data folder, given by its full path, plays exactly as the same WAV
//     picked with Sample File from Data/null_jsfx_samples (0);
//   - the reloaded plugin saves the same path again (the state round-trips);
//   - the GFX JSFX loaded with that state saves the same bytes and sounds the same (0);
//   - a path that cannot be read plays the built-in sound, as no file does (0);
//   - an older state (no @serialize data) and an empty path change nothing: Sample File plays.
// Exit code 0 when every check passes.
//
// build: g++ -O2 -std=c++17 -I <ysfx>/include tests/sampler_path_test.cpp libysfx.a -lpthread -ldl

#include <ysfx.h>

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
static constexpr uint32_t kFile = 0; // slider1, Sample File

using Program = std::vector<double>; // interleaved stereo

// a 16-bit stereo WAV: a decaying 330 Hz tone, the right channel a fifth up and quieter
static void writeWav(const std::string& path, int sr)
{
    const int n = sr / 2;
    std::vector<int16_t> d(2 * size_t(n));
    for (int i = 0; i < n; ++i)
    {
        const double e = std::exp(-4.0 * i / sr);
        d[2 * i] = int16_t(std::lround(20000.0 * e * std::sin(2.0 * M_PI * 330.0 * i / sr)));
        d[2 * i + 1] = int16_t(std::lround(12000.0 * e * std::sin(2.0 * M_PI * 495.0 * i / sr)));
    }
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f)
        return;
    auto u32 = [f](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [f](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    const uint32_t bytes = uint32_t(d.size() * 2);
    std::fwrite("RIFF", 1, 4, f); u32(36 + bytes); std::fwrite("WAVE", 1, 4, f);
    std::fwrite("fmt ", 1, 4, f); u32(16); u16(1); u16(2); u32(uint32_t(sr)); u32(uint32_t(sr) * 4); u16(4); u16(16);
    std::fwrite("data", 1, 4, f); u32(bytes);
    std::fwrite(d.data(), 2, d.size(), f);
    std::fclose(f);
}

static ysfx_t* load(const std::string& path, const std::string& dataRoot, double sr)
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
    ysfx_set_sample_rate(fx, sr);
    ysfx_set_block_size(fx, kBlock);
    ysfx_init(fx);
    return fx;
}

// two notes (root key, then a fifth up while the first still sounds), 1 s in all
static Program play(ysfx_t* fx, double sr)
{
    const size_t n = size_t(sr);
    Program out(2 * n);
    std::vector<double> l(kBlock), r(kBlock), ol(kBlock), orr(kBlock);
    for (size_t pos = 0, b = 0; pos < n; pos += kBlock, ++b)
    {
        const uint32_t m = uint32_t(std::min<size_t>(kBlock, n - pos));
        if (b == 1 || b == 20)
        {
            const uint8_t msg[3] = { 0x90, uint8_t(b == 1 ? 60 : 67), 100 };
            ysfx_midi_event_t ev {};
            ev.offset = 7;
            ev.size = 3;
            ev.data = msg;
            ysfx_send_midi(fx, &ev);
        }
        const double* ins[2] = { l.data(), r.data() };
        double* outs[2] = { ol.data(), orr.data() };
        ysfx_process_double(fx, ins, outs, 0, 2, m);
        for (uint32_t i = 0; i < m; ++i)
        {
            out[2 * (pos + i)] = ol[i];
            out[2 * (pos + i) + 1] = orr[i];
        }
    }
    return out;
}

static double maxDiff(const Program& a, const Program& b)
{
    double d = a.size() == b.size() ? 0.0 : 1e9;
    for (size_t i = 0; i < std::min(a.size(), b.size()); ++i)
        d = std::max(d, std::fabs(a[i] - b[i]));
    return d;
}

static double peak(const Program& a)
{
    double p = 0.0;
    for (double x : a)
        p = std::max(p, std::fabs(x));
    return p;
}

struct JsState {
    std::vector<uint8_t> bytes;
    std::vector<std::pair<uint32_t, double>> sliders;
};

static JsState saveJsfx(ysfx_t* fx)
{
    JsState s;
    ysfx_state_t* st = ysfx_save_state(fx);
    s.bytes.assign(st->data, st->data + st->data_size);
    for (uint32_t i = 0; i < st->slider_count; ++i)
        s.sliders.push_back({ st->sliders[i].index, st->sliders[i].value });
    ysfx_state_free(st);
    return s;
}

static void loadJsfx(ysfx_t* fx, const JsState& s)
{
    std::vector<ysfx_state_slider_t> sl;
    for (const auto& p : s.sliders)
        sl.push_back({ p.first, p.second });
    std::vector<uint8_t> data = s.bytes;
    ysfx_state_t st {};
    st.sliders = sl.data();
    st.slider_count = uint32_t(sl.size());
    st.data = data.empty() ? nullptr : data.data();
    st.data_size = data.size();
    ysfx_load_state(fx, &st);
}

// the @serialize data REAPER saves for a path: 7351, 1, the length, one value per byte
static std::vector<uint8_t> pathState(const std::string& path)
{
    std::vector<float> v = { 7351.0f, 1.0f, float(path.size()) };
    for (unsigned char c : path)
        v.push_back(float(c));
    std::vector<uint8_t> b(v.size() * 4);
    std::memcpy(b.data(), v.data(), b.size());
    return b;
}

// the path in saved @serialize data ("" without the mark or with length 0)
static std::string parsePath(const std::vector<uint8_t>& b)
{
    auto f = [&b](size_t i) { float x; std::memcpy(&x, &b[4 * i], 4); return x; };
    if (b.size() < 12 || f(0) != 7351.0f || f(1) != 1.0f)
        return "";
    const size_t n = size_t(f(2));
    if (b.size() != 4 * (3 + n))
        return "?";
    std::string s;
    for (size_t i = 0; i < n; ++i)
        s += char(uint8_t(int(f(3 + i)) & 255));
    return s;
}

int main(int argc, char** argv)
{
    if (argc < 3)
    {
        std::fprintf(stderr, "usage: sampler_path_test <DATA/Effects/null_jsfx> <scratch dir>\n");
        return 2;
    }
    const std::string dir = argv[1];
    ::mkdir(argv[2], 0755);
    char abs[4096];
    if (!::realpath(argv[2], abs))
        return 2;
    const std::string scratch = abs; // a dropped file's path is always a full one
    const std::string plain = dir + "/sampler.jsfx", gfx = dir + "/gfx/sampler_gfx.jsfx";
    const std::string data = scratch + "/Data", outside = scratch + "/My Library";
    ::mkdir(data.c_str(), 0755);
    ::mkdir((data + "/null_jsfx_samples").c_str(), 0755);
    ::mkdir(outside.c_str(), 0755);
    // the same sound inside Data (for Sample File) and outside it (a dropped file); the name
    // has a space and a non-ASCII letter, as a user's library may
    const std::string inside = data + "/null_jsfx_samples/a.wav", dropped = outside + "/Πιάνο take 1.wav";
    writeWav(inside, 44100);
    writeWav(dropped, 44100);

    for (double sr : { 44100.0, 96000.0 })
    {
        const std::string at = " at " + std::to_string(int(sr)) + " Hz";

        // reference: the file picked with Sample File
        ysfx_t* ref = load(plain, data, sr);
        if (!ref)
            return 1;
        ysfx_slider_set_value(ref, kFile, 0);
        const Program viaSlider = play(ref, sr);
        check(peak(viaSlider) > 0.05, "Sample File plays the file" + at);
        ysfx_free(ref);

        // the built-in sound (no file: an empty Data folder)
        ysfx_t* bi = load(plain, scratch + "/none", sr);
        const Program builtin = play(bi, sr);
        check(peak(builtin) > 0.05 && maxDiff(builtin, viaSlider) > 0.01, "the built-in sound differs from the file" + at);
        ysfx_free(bi);

        // a dropped file's path, as REAPER saves it
        JsState st;
        st.sliders = { { kFile, 0 } };
        st.bytes = pathState(dropped);
        ysfx_t* p = load(plain, scratch + "/none", sr);
        loadJsfx(p, st);
        const Program viaPath = play(p, sr);
        check(maxDiff(viaPath, viaSlider) == 0.0, "the path plays the file as Sample File does (0)" + at);
        const JsState again = saveJsfx(p);
        check(parsePath(again.bytes) == dropped, "the reloaded plugin saves the same path" + at);
        ysfx_free(p);

        // the GFX JSFX: same bytes, same sound
        ysfx_t* g = load(gfx, scratch + "/none", sr);
        loadJsfx(g, st);
        const Program viaGfx = play(g, sr);
        check(maxDiff(viaGfx, viaPath) == 0.0, "the GFX JSFX plays the path the same (0)" + at);
        check(saveJsfx(g).bytes == again.bytes, "the GFX JSFX saves the same bytes" + at);
        ysfx_free(g);

        // a path that cannot be read: the built-in sound
        JsState gone = st;
        gone.bytes = pathState(outside + "/moved away.wav");
        ysfx_t* m = load(plain, scratch + "/none", sr);
        loadJsfx(m, gone);
        check(maxDiff(play(m, sr), builtin) == 0.0, "a path that cannot be read plays the built-in sound" + at);
        ysfx_free(m);

        // an older state (no data) and an empty path: Sample File plays
        for (int k = 0; k < 2; ++k)
        {
            JsState old;
            old.sliders = { { kFile, 0 } };
            if (k == 1)
                old.bytes = pathState("");
            ysfx_t* o = load(plain, data, sr);
            loadJsfx(o, old);
            check(maxDiff(play(o, sr), viaSlider) == 0.0,
                  std::string(k ? "an empty path" : "an older state") + " leaves Sample File's file" + at);
            check(parsePath(saveJsfx(o).bytes).empty(), std::string(k ? "an empty path" : "an older state") + " saves no path" + at);
            ysfx_free(o);
        }
    }
    std::printf("sampler_path_test: %d failed\n", g_fail);
    return g_fail ? 1 : 0;
}
