// Plays raw audio through one NULL JSFX, or two in series, for the plugin demos (tools/render_demos.py)
// and the weekly round's cloud renders. Reads interleaved stereo 32-bit float from stdin, writes the
// same to stdout.
// Usage: demo_render <plugin.jsfx> <sample rate> [index=value ...] [seconds@index=value ...]
//                    [--midi <events.txt>] [--then <second.jsfx> [index=value ...] [seconds@index=value ...]]
// index=value sets a slider (index from 0) before the start; seconds@index=value moves it at
// that time, as a user would (Tape Stop's trigger, Spectral Freeze's freeze). Slider arguments after
// --then are the second plugin's.
// --midi plays a MIDI file into the first plugin: one event per line, "seconds byte byte [byte]"
// in decimal (e.g. "2.0 144 60 100" is a C4 note-on at 2 s). With --then the first plugin's MIDI
// and audio go on into the second one, as in a REAPER chain (a MIDI effect before an instrument).
// Plugins with sidechain pins (inputs 3/4) get the input's mono sum there.
#include "ysfx.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

struct Move { double at; uint32_t slider; double value; };
struct Note { double at; uint8_t data[3]; uint32_t size; };

struct Stage {
    ysfx_t *fx = nullptr;
    std::vector<Move> moves;
};

static void reporter(intptr_t, ysfx_log_level level, const char *msg)
{
    if (level == ysfx_log_error)
        std::fprintf(stderr, "%s: %s\n", ysfx_log_level_string(level), msg);
}

static ysfx_t *load(const char *path, double sr, uint32_t block)
{
    ysfx_config_t *cfg = ysfx_config_new();
    ysfx_guess_file_roots(cfg, path);
    ysfx_register_builtin_audio_formats(cfg); // WAV and FLAC, for the samplers' sound sets
    ysfx_set_log_reporter(cfg, &reporter);
    ysfx_t *fx = ysfx_new(cfg);
    ysfx_config_free(cfg);
    if (!ysfx_load_file(fx, path, 0) || !ysfx_compile(fx, ysfx_compile_no_gfx)) {
        std::fprintf(stderr, "demo_render: %s does not compile\n", path);
        std::exit(1);
    }
    ysfx_set_sample_rate(fx, sr);
    ysfx_set_block_size(fx, block);
    ysfx_init(fx);
    return fx;
}

static std::vector<Note> read_midi(const char *path)
{
    std::vector<Note> notes;
    FILE *f = std::fopen(path, "r");
    if (!f) {
        std::fprintf(stderr, "demo_render: cannot read %s\n", path);
        std::exit(1);
    }
    char line[256];
    while (std::fgets(line, sizeof line, f)) {
        double at;
        int b[3] = {0, 0, 0};
        const int got = std::sscanf(line, "%lf %d %d %d", &at, &b[0], &b[1], &b[2]);
        if (got < 3)
            continue;
        Note n{at, {(uint8_t)b[0], (uint8_t)b[1], (uint8_t)b[2]}, (uint32_t)(got - 1)};
        notes.push_back(n);
    }
    std::fclose(f);
    std::stable_sort(notes.begin(), notes.end(), [](const Note &a, const Note &b) { return a.at < b.at; });
    return notes;
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        std::fprintf(stderr, "usage: demo_render <plugin.jsfx> <rate> [index=value ...] [--midi file] [--then plugin.jsfx ...]\n");
        return 2;
    }
    const double sr = std::atof(argv[2]);
    const uint32_t block = 256;
    std::vector<Stage> stages(1);
    stages[0].fx = load(argv[1], sr, block);
    std::vector<Note> notes;
    for (int i = 3; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--midi") && i + 1 < argc) {
            notes = read_midi(argv[++i]);
            continue;
        }
        if (!std::strcmp(argv[i], "--then") && i + 1 < argc) {
            stages.emplace_back();
            stages.back().fx = load(argv[++i], sr, block);
            continue;
        }
        const char *eq = std::strchr(argv[i], '=');
        const char *at = std::strchr(argv[i], '@');
        if (!eq)
            continue;
        Stage &s = stages.back();
        if (at && at < eq)
            s.moves.push_back({std::atof(argv[i]), (uint32_t)std::atoi(at + 1), std::atof(eq + 1)});
        else
            ysfx_slider_set_value(s.fx, (uint32_t)std::atoi(argv[i]), std::atof(eq + 1));
    }
    for (Stage &s : stages)
        ysfx_init(s.fx); // @init sees the slider values, as when REAPER loads a preset

    std::vector<float> io(block * 2);
    std::vector<double> l(block), r(block), sc(block), ol(block), orr(block);
    double *outs[2] = {ol.data(), orr.data()};
    ysfx_time_info_t ti = {120.0, ysfx_playback_playing, 0, 0, {4, 4}};
    size_t next = 0, n;
    std::vector<std::vector<uint8_t>> carried; // MIDI from one stage to the next, in this cycle
    std::vector<uint32_t> carried_at;
    while ((n = std::fread(io.data(), sizeof(float) * 2, block, stdin)) > 0) {
        for (size_t i = 0; i < block; ++i) {
            l[i] = i < n ? io[2 * i] : 0;
            r[i] = i < n ? io[2 * i + 1] : 0;
        }
        const double end = ti.time_position + block / sr;
        carried.clear();
        carried_at.clear();
        for (; next < notes.size() && notes[next].at < end; ++next) {
            const double off = (notes[next].at - ti.time_position) * sr;
            carried.emplace_back(notes[next].data, notes[next].data + notes[next].size);
            carried_at.push_back((uint32_t)std::min<double>(block - 1, std::max(0.0, off)));
        }
        for (size_t k = 0; k < stages.size(); ++k) {
            ysfx_t *fx = stages[k].fx;
            for (size_t i = 0; i < block; ++i)
                sc[i] = 0.5 * (l[i] + r[i]);
            for (size_t e = 0; e < carried.size(); ++e) {
                ysfx_midi_event_t ev{0, carried_at[e], (uint32_t)carried[e].size(), carried[e].data()};
                ysfx_send_midi(fx, &ev);
            }
            for (const Move &m : stages[k].moves)
                if (m.at >= ti.time_position && m.at < end)
                    ysfx_slider_set_value(fx, m.slider, m.value);
            const uint32_t nin = ysfx_get_num_inputs(fx) > 2 ? 4 : 2;
            const double *ins[4] = {l.data(), r.data(), sc.data(), sc.data()};
            ysfx_set_time_info(fx, &ti);
            ysfx_process_double(fx, ins, outs, nin, 2, block);
            carried.clear();
            carried_at.clear();
            ysfx_midi_event_t ev;
            while (ysfx_receive_midi(fx, &ev)) {
                carried.emplace_back(ev.data, ev.data + ev.size);
                carried_at.push_back(ev.offset);
            }
            std::copy(ol.begin(), ol.end(), l.begin());
            std::copy(orr.begin(), orr.end(), r.begin());
        }
        ti.time_position = end;
        ti.beat_position += block / sr * 2.0;
        for (size_t i = 0; i < n; ++i) {
            io[2 * i] = (float)l[i];
            io[2 * i + 1] = (float)r[i];
        }
        std::fwrite(io.data(), sizeof(float) * 2, n, stdout);
    }
    for (Stage &s : stages)
        ysfx_free(s.fx);
    return 0;
}
