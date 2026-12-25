// NULL JSFX - Drum Kit: the Kit File (4.8), a text file that names the user's own audio files.
// SPDX-License-Identifier: MIT
//
// usage: kit_file_test <DATA/Effects/null_jsfx> <data root made by tests/make_kit_file.py>
//
// With Use Kit File On and the Kit File test-kit.txt, at 44.1 and 96 kHz:
//   - the kick (mono, 16-bit, 44.1 kHz) plays its samples exactly on both sides at 44.1 kHz;
//   - key 38 plays the soft snare below velocity 81 and the hard one from 81 (velocity range);
//   - two closed hats take turns (round robin), and a closed hat stops the open hat (choke);
//   - the 3-channel open hat, the 96 kHz crash, the UTF-8 file name and the file named by its
//     absolute path all play; the missing file, the .mp3, the key 200 and the line without a
//     file do not;
//   - Use Kit File Off plays Kit again (here: no kit installed, silent);
//   - the GFX JSFX sounds the same (0).
// Exit code 0 when every check passes.
//
// build: g++ -O2 -std=c++17 -I <ysfx>/include tests/kit_file_test.cpp libysfx.a -lpthread -ldl

#include <ysfx.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static int g_fail = 0;

static void check(bool ok, const std::string& what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok)
        ++g_fail;
}

static constexpr uint32_t kBlock = 256;
using Program = std::vector<double>; // interleaved stereo (pins 1/2)

static ysfx_t* load(const std::string& path, const std::string& dataRoot, double sr, bool useFile)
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
    ysfx_slider_set_value(fx, 56, 0);                // slider57, Kit File: test-kit.txt
    ysfx_slider_set_value(fx, 57, useFile ? 1 : 0);  // slider58, Use Kit File
    return fx;
}

struct Note {
    double at;
    int key, vel;
};

static Program play(ysfx_t* fx, double sr, double seconds, const std::vector<Note>& notes)
{
    const size_t n = size_t(seconds * sr);
    Program out(2 * n);
    std::vector<std::vector<double>> o(8, std::vector<double>(kBlock));
    std::vector<double> z(kBlock, 0.0);
    size_t ni = 0;
    for (size_t pos = 0; pos < n; pos += kBlock)
    {
        const uint32_t m = uint32_t(std::min<size_t>(kBlock, n - pos));
        std::vector<uint8_t> msgs;
        std::vector<uint32_t> ofs;
        while (ni < notes.size() && size_t(notes[ni].at * sr) < pos + m)
        {
            const uint8_t msg[3] = { 0x99, uint8_t(notes[ni].key), uint8_t(notes[ni].vel) };
            ysfx_midi_event_t ev {};
            ev.offset = uint32_t(size_t(notes[ni].at * sr) - pos);
            ev.size = 3;
            ev.data = msg;
            ysfx_send_midi(fx, &ev);
            ++ni;
        }
        const double* ins[2] = { z.data(), z.data() };
        double* outs[8];
        for (int c = 0; c < 8; ++c)
            outs[c] = o[c].data();
        ysfx_process_double(fx, ins, outs, 0, 8, m);
        for (uint32_t i = 0; i < m; ++i)
        {
            out[2 * (pos + i)] = o[0][i];
            out[2 * (pos + i) + 1] = o[1][i];
        }
    }
    return out;
}

// a fresh instance plays the notes, then goes
static Program once(const std::string& path, const std::string& root, double sr, bool useFile, double seconds,
                    const std::vector<Note>& notes)
{
    ysfx_t* fx = load(path, root, sr, useFile);
    if (!fx)
        return Program();
    Program p = play(fx, sr, seconds, notes);
    ysfx_free(fx);
    return p;
}

static double peakIn(const Program& a, double sr, double from, double to)
{
    double p = 0.0;
    for (size_t i = size_t(from * sr); i < size_t(to * sr) && 2 * i + 1 < a.size(); ++i)
        p = std::max(p, std::max(std::fabs(a[2 * i]), std::fabs(a[2 * i + 1])));
    return p;
}

static double maxDiff(const Program& a, const Program& b)
{
    double d = a.size() == b.size() ? 0.0 : 1e9;
    for (size_t i = 0; i < std::min(a.size(), b.size()); ++i)
        d = std::max(d, std::fabs(a[i] - b[i]));
    return d;
}

// the samples of a mono 16-bit WAV (as REAPER's file_mem gives them: / 32768)
static std::vector<double> readMono16(const std::string& path)
{
    std::vector<double> out;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f)
        return out;
    std::fseek(f, 44, SEEK_SET);
    int16_t s;
    while (std::fread(&s, 2, 1, f) == 1)
        out.push_back(s / 32768.0);
    std::fclose(f);
    return out;
}

int main(int argc, char** argv)
{
    if (argc < 3)
    {
        std::fprintf(stderr, "usage: kit_file_test <DATA/Effects/null_jsfx> <data root>\n");
        return 2;
    }
    const std::string dir = argv[1];
    std::string root = argv[2];
    if (root.back() != '/')
        root += '/';
    const std::string plain = dir + "/drum_kit.jsfx", gfx = dir + "/gfx/drum_kit_gfx.jsfx";

    for (double sr : { 44100.0, 96000.0 })
    {
        const std::string at = sr == 44100.0 ? " (44.1 kHz)" : " (96 kHz)";
        ysfx_t* fx = load(plain, root, sr, true);
        if (!fx)
            return 1;
        // each key alone, 0.5 s apart; the hats and the choke after them
        const std::vector<Note> notes = {
            { 0.0, 36, 127 }, { 0.5, 38, 50 }, { 1.0, 38, 100 }, { 1.5, 37, 100 }, { 2.0, 50, 100 },
            { 2.5, 51, 100 }, { 3.0, 39, 100 }, { 3.2, 45, 100 }, { 3.5, 49, 100 }, { 7.0, 42, 100 }, { 7.5, 42, 100 },
            { 8.0, 46, 100 }, { 8.6, 42, 100 },
        };
        const Program p = play(fx, sr, 10.0, notes);
        ysfx_free(fx);

        if (sr == 44100.0)
        {
            const std::vector<double> kick = readMono16(root + "null_jsfx_kits/user/test kit/kick.wav");
            double d = kick.empty() ? 1.0 : 0.0;
            for (size_t i = 0; i < kick.size() - 3 && i < 20000; ++i)
                d = std::max(d, std::max(std::fabs(p[2 * i] - kick[i]), std::fabs(p[2 * i + 1] - kick[i])));
            check(d < 1e-9, "the mono kick plays its samples on both sides" + at);
        }
        check(peakIn(p, sr, 0.0, 0.3) > 0.1, "key 36 plays" + at);
        check(peakIn(p, sr, 0.5, 0.7) > 0.05 && peakIn(p, sr, 1.0, 1.2) > 0.05, "key 38 plays both velocity layers" + at);
        const Program soft = once(plain, root, sr, true, 0.2, { { 0.0, 38, 80 } });
        const Program hard = once(plain, root, sr, true, 0.2, { { 0.0, 38, 81 } });
        const Program hard2 = once(plain, root, sr, true, 0.2, { { 0.0, 38, 127 } });
        check(maxDiff(soft, hard) > 0.01, "velocity 80 and 81 play different files" + at);
        // the same file at another velocity: the same shape, scaled
        double ratio = 0.0;
        for (size_t i = 0; i < hard.size(); ++i)
            if (std::fabs(hard2[i]) > 0.05)
            {
                ratio = hard[i] / hard2[i];
                break;
            }
        double shape = 0.0;
        for (size_t i = 0; i < hard.size(); ++i)
            shape = std::max(shape, std::fabs(hard[i] - ratio * hard2[i]));
        check(ratio > 0.5 && ratio < 1.0 && shape < 1e-9, "velocity 81 and 127 play the same file" + at);
        check(peakIn(p, sr, 1.5, 1.7) > 0.05, "the file named by its absolute path plays" + at);
        check(peakIn(p, sr, 2.0, 2.2) > 0.05, "the UTF-8 file name plays" + at);
        check(peakIn(p, sr, 2.5, 3.4) == 0.0, "the missing file, the .mp3 and the line without a file play nothing" + at);
        check(peakIn(p, sr, 3.5, 6.0) > 0.05, "the 96 kHz crash plays" + at);
        const Program a = once(plain, root, sr, true, 0.12, { { 0.0, 42, 100 } });
        Program b2 = once(plain, root, sr, true, 0.3, { { 0.0, 42, 100 }, { 0.15, 42, 100 } });
        Program b(b2.begin() + 2 * size_t(0.15 * sr), b2.end());
        b.resize(a.size());
        check(peakIn(a, sr, 0, 0.1) > 0.05 && maxDiff(a, b) > 0.01, "two closed hats take turns" + at);
        check(peakIn(p, sr, 8.0, 8.5) > 0.05, "the 3-channel open hat plays" + at);
        check(peakIn(p, sr, 8.75, 9.0) < 1e-6, "a closed hat chokes the open hat (its 2 ms fade aside)" + at);

        const Program off = once(plain, root, sr, false, 1.0, { { 0.0, 36, 127 } });
        check(peakIn(off, sr, 0, 1.0) == 0.0, "Use Kit File Off plays Kit (none installed: silent)" + at);

        ysfx_t* g = load(gfx, root, sr, true);
        if (g)
        {
            const Program pg = play(g, sr, 10.0, notes);
            ysfx_free(g);
            check(maxDiff(p, pg) == 0.0, "the GFX JSFX sounds the same" + at);
        }
    }
    std::printf("%s\n", g_fail ? "kit_file_test: FAILED" : "kit_file_test: all passed");
    return g_fail ? 1 : 0;
}
