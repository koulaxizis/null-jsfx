// GFX memory test (2026-12-20): the display code of a GFX JSFX must never change the sound.
// REAPER runs @gfx every frame while the window is open, but no other test runs it (ysfx is built
// without graphics, and the compare tests render the audio sections only). A display buffer placed
// inside memory the audio uses then overwrites audio state only while the window is open: Wind GFX
// (4.5) kept its breath history at 2400..2499, over the MPE channel tables (pitch jumps with MPE On).
//
// For every GFX JSFX given: a copy of it whose @gfx code runs at the end of every @block (the gfx_*
// calls are ysfx's no-op stubs, the mouse is still) renders next to the file itself, with the same
// audio and MIDI: notes on all 16 channels, per-channel pitch bend and pressure, CC 1/11/64/74 and
// an MPE configuration (RPN 6, RPN 0) as an MPE controller sends it. Each runs with the defaults and,
// when the plugin has an MPE switch, with MPE On. It fails when
//   - the two outputs (audio or MIDI) differ at all (tolerance 0, as GFX = JSFX), or
//   - the display code wrote memory that the plain JSFX holds non-zero at that moment (a display
//     buffer over an audio table), checked every 1/4 s over the first 8M slots. A buffer the audio
//     fills for the display alone (a peak the display lets fall, a hit it fades) is listed in
//     tests/gfx_shared.txt (`<file> <variable> <slots>`) and not checked.
// Usage: gfx_memory_test [--shared tests/gfx_shared.txt] gfx/<name>_gfx.jsfx ...
// Exit code is the number of plugins that failed.
#include "ysfx.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <unistd.h>
#include <vector>

static std::string g_log;
static void reporter(intptr_t, ysfx_log_level level, const char *msg)
{
    if (level == ysfx_log_error) { g_log += msg; g_log += "\n"; }
}

// the GFX file with its @gfx body moved to the end of @block (a new @block when there is none)
static bool gfx_in_block(const std::string &text, std::string &out)
{
    std::vector<std::string> lines;
    std::stringstream ss(text);
    for (std::string l; std::getline(ss, l);) lines.push_back(l);
    auto section_of = [&](size_t i) { return lines[i].size() > 1 && lines[i][0] == '@' ? lines[i].substr(0, lines[i].find_first_of(" \t\r")) : std::string(); };
    size_t g = lines.size();
    for (size_t i = 0; i < lines.size(); ++i) if (section_of(i) == "@gfx") { g = i; break; }
    if (g == lines.size()) return false;
    size_t gend = g + 1;
    while (gend < lines.size() && section_of(gend).empty()) ++gend;
    std::vector<std::string> body(lines.begin() + g + 1, lines.begin() + gend);
    lines.erase(lines.begin() + g, lines.begin() + gend);
    size_t b = lines.size();
    for (size_t i = 0; i < lines.size(); ++i) if (section_of(i) == "@block") { b = i; break; }
    if (b == lines.size()) {
        lines.push_back("@block");
        lines.insert(lines.end(), body.begin(), body.end());
    } else {
        size_t bend = b + 1;
        while (bend < lines.size() && section_of(bend).empty()) ++bend;
        lines.insert(lines.begin() + bend, body.begin(), body.end());
    }
    out.clear();
    for (auto &l : lines) { out += l; out += "\n"; }
    return true;
}

static ysfx_t *open_fx(const std::string &path, const std::string &roots_from)
{
    ysfx_config_t *cfg = ysfx_config_new();
    ysfx_guess_file_roots(cfg, roots_from.c_str());
    ysfx_register_builtin_audio_formats(cfg);
    ysfx_set_log_reporter(cfg, &reporter);
    ysfx_t *fx = ysfx_new(cfg);
    ysfx_config_free(cfg);
    g_log.clear();
    if (!ysfx_load_file(fx, path.c_str(), 0) || !ysfx_compile(fx, ysfx_compile_no_gfx)) {
        ysfx_free(fx);
        return nullptr;
    }
    return fx;
}

static int mpe_slider(ysfx_t *fx)
{
    for (uint32_t i = 0; i < ysfx_max_sliders; ++i) {
        if (!ysfx_slider_exists(fx, i)) continue;
        std::string n = ysfx_slider_get_name(fx, i);
        if (!n.empty() && n[0] == '-') n.erase(0, 1);
        if (n == "MPE") return (int)i;
    }
    return -1;
}

static const uint32_t kSlots = 1u << 23, kBlock = 256;

struct Run { ysfx_t *fx; std::vector<double> outL, outR; std::vector<uint8_t> midi; };

// one block of the same input for both
static void block(Run &r, uint64_t n, double sr, std::mt19937 &rng)
{
    std::vector<double> inL(kBlock), inR(kBlock), sc(kBlock);
    std::uniform_real_distribution<double> noise(-1, 1);
    for (uint32_t i = 0; i < kBlock; ++i) {
        double t = (double)(n + i) / sr;
        double env = (std::fmod(t, 0.5) < 0.25) ? 1.0 : 0.3;
        inL[i] = 0.25 * env * (std::sin(2 * M_PI * 220 * t) + 0.3 * noise(rng));
        inR[i] = 0.25 * env * (std::sin(2 * M_PI * 330 * t) + 0.3 * noise(rng));
        double tk = std::fmod(t, 0.25);
        sc[i] = 0.8 * std::exp(-tk * 20) * std::sin(2 * M_PI * 60 * tk);
    }
    ysfx_time_info_t ti = {120.0, ysfx_playback_playing, n / sr, n / sr * 2, {4, 4}};
    ysfx_set_time_info(r.fx, &ti);
    // MIDI: the MPE configuration first, then a note every 1/16 s on the next channel (1..16),
    // held 3/16 s, with its own bend and pressure moving, and CCs on the master channel
    std::vector<std::vector<uint8_t>> ev;
    std::vector<uint32_t> at;
    auto add = [&](uint32_t off, uint8_t a, uint8_t b, uint8_t c) { ev.push_back({a, b, c}); at.push_back(off); };
    if (n == 0) {
        add(0, 0xB0, 101, 0); add(0, 0xB0, 100, 6); add(0, 0xB0, 6, 15);     // MPE zone, 15 members
        for (uint8_t c = 1; c < 16; ++c) { add(0, 0xB0 | c, 101, 0); add(0, 0xB0 | c, 100, 0); add(0, 0xB0 | c, 6, 24); add(0, 0xB0 | c, 38, 0); add(0, 0xB0 | c, 101, 127); add(0, 0xB0 | c, 100, 127); }
    }
    const uint64_t every = (uint64_t)(sr / 16);
    for (uint64_t k = (n + every - 1) / every; k * every < n + kBlock; ++k) {
        uint32_t off = (uint32_t)(k * every - n);
        uint8_t ch = (uint8_t)(k % 16), note = (uint8_t)(36 + (k * 7) % 48);
        add(off, 0x90 | ch, note, (uint8_t)(40 + (k * 37) % 88));
        if (k >= 3) { uint64_t j = k - 3; add(off, 0x80 | (uint8_t)(j % 16), (uint8_t)(36 + (j * 7) % 48), 0); }
        add(off, 0xB0, 64, (k / 8) % 2 ? 127 : 0);
    }
    if (n % (kBlock * 4) == 0) {
        uint64_t s = n / kBlock;
        for (uint8_t c = 0; c < 16; ++c) {
            int bend = 8192 + (int)(4000 * std::sin(0.05 * s + c));
            add(0, 0xE0 | c, (uint8_t)(bend & 127), (uint8_t)(bend >> 7));
            add(0, 0xD0 | c, (uint8_t)(64 + 60 * std::sin(0.07 * s + 2 * c)), 0);
        }
        add(0, 0xB0, 1, (uint8_t)(s % 128)); add(0, 0xB0, 11, (uint8_t)(127 - s % 128)); add(0, 0xB0, 74, (uint8_t)((s * 3) % 128));
    }
    for (size_t i = 0; i < ev.size(); ++i) {
        uint32_t size = (ev[i][0] & 0xF0) == 0xD0 ? 2 : 3;
        ysfx_midi_event_t e = {0, at[i], size, ev[i].data()};
        ysfx_send_midi(r.fx, &e);
    }
    std::vector<double> oL(kBlock), oR(kBlock);
    const uint32_t nin = std::min<uint32_t>(ysfx_get_num_inputs(r.fx), 4);
    const double *ins[4] = {inL.data(), inR.data(), sc.data(), sc.data()};
    std::vector<double> extra(kBlock);
    const uint32_t nout = std::max<uint32_t>(ysfx_get_num_outputs(r.fx), 2);
    std::vector<std::vector<double>> outs(nout, std::vector<double>(kBlock));
    std::vector<double *> op(nout);
    for (uint32_t c = 0; c < nout; ++c) op[c] = outs[c].data();
    ysfx_process_double(r.fx, ins, op.data(), nin, nout, kBlock);
    r.outL.insert(r.outL.end(), outs[0].begin(), outs[0].end());
    r.outR.insert(r.outR.end(), outs[1].begin(), outs[1].end());
    ysfx_midi_event_t me;
    while (ysfx_receive_midi(r.fx, &me)) {
        r.midi.push_back((uint8_t)(me.offset & 255));
        r.midi.insert(r.midi.end(), me.data, me.data + me.size);
    }
}

// the addresses where the display code (b against a) wrote memory that the plain JSFX (p) holds
// non-zero, outside the shared buffers
static void overlap(ysfx_t *a, ysfx_t *b, ysfx_t *p, const std::vector<bool> &shared, std::vector<bool> &bad)
{
    const uint32_t chunk = 65536;
    std::vector<double> va(chunk), vb(chunk), vp(chunk);
    for (uint32_t base = 0; base < kSlots; base += chunk) {
        ysfx_read_vmem(a, base, va.data(), chunk);
        ysfx_read_vmem(b, base, vb.data(), chunk);
        ysfx_read_vmem(p, base, vp.data(), chunk);
        for (uint32_t i = 0; i < chunk; ++i)
            if (va[i] != vb[i] && vp[i] != 0 && !(std::isnan(va[i]) && std::isnan(vb[i])) && !shared[base + i]) bad[base + i] = true;
    }
}

// the buffers of tests/gfx_shared.txt for this file, by the address each variable holds after @init
static std::vector<std::pair<std::string, unsigned>> g_shared_list;
static std::vector<bool> shared_slots(ysfx_t *fx, const std::string &name)
{
    std::vector<bool> s(kSlots, false);
    for (auto &e : g_shared_list) {
        if (e.first.compare(0, name.size() + 1, name + " ") != 0) continue;
        ysfx_real *v = ysfx_find_var(fx, e.first.substr(name.size() + 1).c_str());
        if (!v || *v < 0) continue;
        for (uint32_t k = 0; k < e.second && (uint32_t)*v + k < kSlots; ++k) s[(uint32_t)*v + k] = true;
    }
    return s;
}

static void read_shared(const char *path)
{
    std::ifstream in(path);
    for (std::string l; std::getline(in, l);) {
        if (l.empty() || l[0] == '#') continue;
        char file[256], var[64]; unsigned count = 0;
        if (sscanf(l.c_str(), "%255s %63s %u", file, var, &count) == 3) g_shared_list.push_back({std::string(file) + " " + var, count});
    }
}

static std::string ranges(const std::vector<bool> &bad)
{
    std::string s;
    int shown = 0;
    for (uint32_t i = 0; i < kSlots; ++i) {
        if (!bad[i]) continue;
        uint32_t j = i;
        while (j + 1 < kSlots && bad[j + 1]) ++j;
        if (shown++ < 8) s += (s.empty() ? "" : ", ") + std::to_string(i) + (j > i ? ".." + std::to_string(j) : "");
        i = j;
    }
    if (shown > 8) s += ", ...";
    return s;
}

int main(int argc, char **argv)
{
    int failed = 0;
    const double sr = 48000, seconds = 3;
    int first_arg = 1;
    if (argc > 2 && !strcmp(argv[1], "--shared")) { read_shared(argv[2]); first_arg = 3; }
    for (int a = first_arg; a < argc; ++a) {
        const std::string path = argv[a];
        std::string name = path.substr(path.find_last_of('/') + 1);
        std::ifstream in(path, std::ios::binary);
        std::stringstream buf; buf << in.rdbuf();
        std::string moved;
        if (!gfx_in_block(buf.str(), moved)) { printf("FAIL %s\n    error: no @gfx section\n", name.c_str()); ++failed; continue; }
        // the copy sits beside the file, so that its imports resolve the same way
        const std::string dir = path.substr(0, path.find_last_of('/') + 1);
        // the plain JSFX: <dir>/../<name without _gfx>
        std::string plain = dir + "../" + name.substr(0, name.size() - 9) + ".jsfx";
        if (name.size() < 10 || name.compare(name.size() - 9, 9, "_gfx.jsfx") != 0) plain = path;
        const std::string copy = dir + ".gfxmem_" + std::to_string(getpid()) + "_" + name;
        { std::ofstream o(copy, std::ios::binary); o << moved; }
        std::vector<std::string> errors;
        for (int mode = 0; mode < 2; ++mode) {
            Run A{open_fx(path, path)}, B{open_fx(copy, path)}, P{open_fx(plain, plain)};
            if (!A.fx || !B.fx || !P.fx) {
                errors.push_back(std::string(!A.fx ? "the file" : !B.fx ? "the copy with @gfx in @block" : "the plain JSFX " + plain) + " does not compile:\n" + g_log);
                for (Run *r : {&A, &B, &P}) if (r->fx) ysfx_free(r->fx);
                break;
            }
            const int ms = mpe_slider(A.fx), pms = mpe_slider(P.fx);
            if (mode == 1 && ms < 0) { for (Run *r : {&A, &B, &P}) ysfx_free(r->fx); break; }
            for (Run *r : {&A, &B, &P}) {
                ysfx_set_sample_rate(r->fx, sr);
                ysfx_set_block_size(r->fx, kBlock);
                ysfx_init(r->fx);
                if (mode == 1) ysfx_slider_set_value(r->fx, r == &P ? pms : ms, 1);
            }
            const std::vector<bool> shared = shared_slots(A.fx, name);
            std::vector<bool> bad(kSlots, false);
            std::mt19937 ra(7), rb(7), rp(7);
            const uint64_t total = (uint64_t)(sr * seconds), check = (uint64_t)(sr / 4) / kBlock * kBlock;
            for (uint64_t n = 0; n < total; n += kBlock) {
                block(A, n, sr, ra);
                block(B, n, sr, rb);
                block(P, n, sr, rp);
                if ((n + kBlock) % check == 0) overlap(A.fx, B.fx, P.fx, shared, bad);
            }
            const char *where = mode ? "MPE On" : "defaults";
            size_t first = 0;
            while (first < A.outL.size() && A.outL[first] == B.outL[first] && A.outR[first] == B.outR[first]) ++first;
            if (first < A.outL.size()) {
                char m[160];
                snprintf(m, sizeof m, "the display code changes the sound (%s): first at sample %zu, %.9g vs %.9g", where, first, A.outL[first], B.outL[first]);
                errors.push_back(m);
            }
            if (A.midi != B.midi) errors.push_back(std::string("the display code changes the MIDI out (") + where + ")");
            std::string r = ranges(bad);
            if (!r.empty()) errors.push_back(std::string("the display code writes audio memory (") + where + "): " + r);
            for (Run *r : {&A, &B, &P}) ysfx_free(r->fx);
        }
        unlink(copy.c_str());
        printf("%s %s\n", errors.empty() ? "ok  " : "FAIL", name.c_str());
        for (auto &e : errors) printf("    error: %s\n", e.c_str());
        failed += !errors.empty();
    }
    printf("\n%d of %d GFX plugins failed\n", failed, argc - first_arg);
    return failed;
}
