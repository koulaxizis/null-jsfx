// NULL JSFX - checks what the shared Learn analysis of the Assisted plugins (4.3) makes of real
// kinds of sound: the source it guesses (Auto Source), the pitch it reads and the windows its
// relative gate keeps.
// SPDX-License-Identifier: MIT
//
// usage: assisted_corpus_test <dir with assisted_eq.jsfx and the instruments> [corpus dir]
//
// The corpus is made here, so it needs no recordings and no licences:
//   * our own instruments, played from MIDI through ysfx: Drum Machine (House at 124 bpm, Boom
//     Bap at 90 bpm), Bass (a saw bass line from E1), Keys (Tine EP chords), Synth (a saw lead
//     melody);
//   * two voices made from a glottal pulse train through three vowel formants, with consonant
//     noise between the syllables and pauses (a man speaking at about 115 Hz, a woman singing
//     held notes around 260 Hz with vibrato), over a room noise floor at -62 dBFS;
//   * a mix of the drums, the bass, the keys and the singing.
// Each runs 16 s through Assisted EQ with Learn and Auto Source On; the test reads the learned
// source, voiced share and pitch back from its hidden sliders. A corpus dir may add recordings:
// <name>.wav (16-bit or float, mono or stereo) with <name>.txt holding the expected source
// (Vocal, Drums, Bass, Instrument or Mix); they are checked the same way.
// Exit code 0 when every check passes.
//
// build: g++ -O2 -std=c++17 -I <ysfx>/include tests/assisted_corpus_test.cpp libysfx.a -lpthread -ldl

#include <ysfx.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <functional>
#include <random>
#include <string>
#include <vector>

static int g_fail = 0;

static void check(bool ok, const std::string& what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok)
        ++g_fail;
}

static const double kSr = 48000;
static const char* const kSources[] = { "Vocal", "Drums", "Bass", "Instrument", "Mix" };

struct Stereo {
    std::vector<double> l, r;
    explicit Stereo(size_t n = 0) : l(n), r(n) {}
};

static ysfx_t* load(const std::string& path)
{
    ysfx_config_t* cfg = ysfx_config_new();
    ysfx_guess_file_roots(cfg, path.c_str());
    ysfx_t* fx = ysfx_new(cfg);
    ysfx_config_free(cfg);
    if (!ysfx_load_file(fx, path.c_str(), 0) || !ysfx_compile(fx, ysfx_compile_no_gfx))
    {
        std::printf("FAIL %s does not compile\n", path.c_str());
        ++g_fail;
        ysfx_free(fx);
        return nullptr;
    }
    ysfx_set_sample_rate(fx, kSr);
    ysfx_set_block_size(fx, 512);
    ysfx_init(fx);
    return fx;
}

struct Note {
    double t, len;
    int key, vel;
};

// an instrument played from MIDI (or, with no notes, its own sequencer while the host plays)
static Stereo play(const std::string& path, const std::vector<std::pair<uint32_t, double>>& sliders,
                   const std::vector<Note>& notes, double seconds, double bpm)
{
    const size_t n = size_t(seconds * kSr);
    Stereo out(n);
    ysfx_t* fx = load(path);
    if (!fx)
        return out;
    for (auto [i, v] : sliders)
        ysfx_slider_set_value(fx, i, v);
    // note on and off events in sample order
    struct Ev { size_t at; uint8_t b0, b1, b2; };
    std::vector<Ev> evs;
    for (const Note& nt : notes)
    {
        evs.push_back({ size_t(nt.t * kSr), 0x90, uint8_t(nt.key), uint8_t(nt.vel) });
        evs.push_back({ size_t((nt.t + nt.len) * kSr), 0x80, uint8_t(nt.key), 0 });
    }
    std::stable_sort(evs.begin(), evs.end(), [](const Ev& a, const Ev& b) { return a.at < b.at; });
    size_t e = 0;
    std::vector<double> zl(512, 0.0), zr(512, 0.0), ol(512), orr(512);
    for (size_t pos = 0; pos < n; pos += 512)
    {
        ysfx_time_info_t ti {};
        ti.tempo = bpm;
        ti.playback_state = ysfx_playback_playing;
        ti.time_signature[0] = 4;
        ti.time_signature[1] = 4;
        ti.time_position = double(pos) / kSr;
        ti.beat_position = ti.time_position * bpm / 60;
        ysfx_set_time_info(fx, &ti);
        std::vector<std::vector<uint8_t>> bytes;
        for (; e < evs.size() && evs[e].at < pos + 512; ++e)
        {
            bytes.push_back({ evs[e].b0, evs[e].b1, evs[e].b2 });
            ysfx_midi_event_t ev {};
            ev.offset = uint32_t(evs[e].at - pos);
            ev.size = 3;
            ev.data = bytes.back().data();
            ysfx_send_midi(fx, &ev);
        }
        const double* ins[2] = { zl.data(), zr.data() };
        double* outs[2] = { ol.data(), orr.data() };
        ysfx_process_double(fx, ins, outs, 2, 2, 512);
        for (size_t i = 0; i < 512 && pos + i < n; ++i)
        {
            out.l[pos + i] = ol[i];
            out.r[pos + i] = orr[i];
        }
    }
    ysfx_free(fx);
    return out;
}

// RBJ band-pass (constant 0 dB peak) on one sample
struct Bp {
    double b0 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void set(double f, double q)
    {
        const double w = 2 * M_PI * f / kSr, al = std::sin(w) / (2 * q), a0 = 1 + al;
        b0 = al / a0; b2 = -al / a0; a1 = -2 * std::cos(w) / a0; a2 = (1 - al) / a0;
    }
    double run(double x)
    {
        const double y = b0 * x + z1;
        z1 = -a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

// a voice: syllables of a consonant (noise above 4 kHz) and a vowel (a glottal pulse train
// through three formants), phrases with pauses; sung = long notes with vibrato
static Stereo voice(double seconds, double f0, bool female, bool sung, unsigned seed)
{
    const size_t n = size_t(seconds * kSr);
    Stereo out(n);
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> uni(-1.0, 1.0);
    static const double kVowels[5][3] = { { 700, 1220, 2600 }, { 270, 2290, 3010 }, { 530, 1840, 2480 },
                                         { 570, 840, 2410 }, { 300, 870, 2240 } };
    const double fscale = female ? 1.17 : 1.0;
    static const int kScale[] = { 0, 2, 4, 5, 7, 9, 7, 4 };
    Bp f1, f2, f3, hp;
    hp.set(6000, 0.7);
    double phase = 0, t = 0;
    size_t i = 0;
    int syl = 0;
    double room = 0;
    Bp roomf;
    roomf.set(300, 0.5);
    while (i < n)
    {
        // a pause every 7 syllables
        if (syl > 0 && syl % 7 == 0)
        {
            const size_t len = size_t(0.35 * kSr);
            for (size_t k = 0; k < len && i < n; ++k, ++i)
                out.l[i] = 0;
        }
        const int v = int(rng() % 5);
        f1.set(kVowels[v][0] * fscale, 6);
        f2.set(kVowels[v][1] * fscale, 8);
        f3.set(kVowels[v][2] * fscale, 10);
        // the consonant: s (long) or t (short)
        const bool s = rng() % 2 == 0;
        const size_t clen = size_t((s ? 0.09 : 0.025) * kSr);
        for (size_t k = 0; k < clen && i < n; ++k, ++i)
        {
            const double env = std::min(1.0, std::min(double(k), double(clen - k)) / (0.005 * kSr));
            out.l[i] = (s ? 0.25 : 0.4) * env * hp.run(uni(rng));
        }
        // the vowel
        const double vlen = sung ? 0.42 : 0.12 + 0.08 * (rng() % 3);
        const double note = sung ? f0 * std::pow(2.0, kScale[syl % 8] / 12.0) : f0 * (1 + 0.12 * std::sin(0.9 * t));
        const size_t len = size_t(vlen * kSr);
        for (size_t k = 0; k < len && i < n; ++k, ++i, t += 1 / kSr)
        {
            double f = note;
            if (sung)
                f *= 1 + 0.012 * std::sin(2 * M_PI * 5.5 * t);
            else
                f *= 1 - 0.15 * double(k) / double(len);  // falling inflection
            phase += f / kSr;
            if (phase >= 1)
                phase -= 1;
            double g = 0;
            const int harm = std::min(40, int(0.45 * kSr / f));
            for (int h = 1; h <= harm; ++h)
                g += std::sin(2 * M_PI * h * phase) / std::pow(double(h), 1.2);
            const double env = std::min(1.0, std::min(double(k), double(len - k)) / (0.015 * kSr));
            const double y = f1.run(g) + 0.5 * f2.run(g) + 0.25 * f3.run(g);
            out.l[i] = 0.35 * env * y;
        }
        ++syl;
    }
    for (size_t k = 0; k < n; ++k)
    {
        room = roomf.run(uni(rng));
        out.l[k] += 0.0008 * room * 4;  // room noise, around -62 dBFS
        out.r[k] = out.l[k];
    }
    return out;
}

static void add(Stereo& a, const Stereo& b, double g)
{
    for (size_t i = 0; i < a.l.size() && i < b.l.size(); ++i)
    {
        a.l[i] += g * b.l[i];
        a.r[i] += g * b.r[i];
    }
}

static double rmsDb(const Stereo& s)
{
    double e = 0;
    for (size_t i = 0; i < s.l.size(); ++i)
        e += 0.5 * (s.l[i] * s.l[i] + s.r[i] * s.r[i]);
    return 10 * std::log10(e / std::max<size_t>(1, s.l.size()) + 1e-30);
}

static void normalize(Stereo& s, double db)
{
    const double g = std::pow(10.0, (db - rmsDb(s)) / 20);
    for (size_t i = 0; i < s.l.size(); ++i)
    {
        s.l[i] *= g;
        s.r[i] *= g;
    }
}

struct Learned {
    int src = -1;
    bool kept = false;  // the signs conflicted, so Learn kept the Source it had
    double voiced = 0, f0 = 0, f0lo = 0, sib = 0;
    double res[3] = {}, resx[3] = {};
    double low = 0, high = 0, crest = 0, onr = 0, cons = 0, pspread = 0, hspread = 0, level = -200;
};

// Learn on Assisted EQ with Auto Source On; the signal loops
static std::string g_name;
static int g_kept = 0;

static Learned learn(const std::string& eq, const Stereo& sig)
{
    Learned r;
    ysfx_t* fx = load(eq);
    if (!fx || sig.l.empty())
        return r;
    ysfx_slider_set_value(fx, 16, 1);  // Auto Source
    ysfx_slider_set_value(fx, 0, 1);   // Learn
    std::vector<double> l(512), rr(512), ol(512), orr(512);
    // Learn counts only windows with signal, so a signal with pauses needs longer: at most 40 s,
    // then Learn is turned off, which finishes with what it heard
    const size_t n = size_t(40 * kSr);
    for (size_t pos = 0; pos < n && ysfx_slider_get_value(fx, 8) < 0.5; pos += 512)
    {
        if (pos + 512 >= n)
            ysfx_slider_set_value(fx, 0, 0);
        for (size_t i = 0; i < 512; ++i)
        {
            l[i] = sig.l[(pos + i) % sig.l.size()];
            rr[i] = sig.r[(pos + i) % sig.r.size()];
        }
        const double* ins[2] = { l.data(), rr.data() };
        double* outs[2] = { ol.data(), orr.data() };
        ysfx_process_double(fx, ins, outs, 2, 2, 512);
    }
    auto var = [fx](const char* name) {
        const ysfx_real* p = ysfx_find_var(fx, name);
        return p ? double(*p) : 0.0;
    };
    r.low = var("al_low");
    r.high = var("al_high");
    r.crest = var("al_crest");
    r.onr = var("al_onr");
    r.cons = var("al_cons");
    r.pspread = var("al_pspread");
    r.hspread = var("al_hspread");
    r.level = rmsDb(sig);
    r.kept = var("al_kept") >= 0.5;
    // the analysis windows, for tuning the rules: ASSISTED_CORPUS_WINDOWS=<file> appends them
    if (const char* wf = std::getenv("ASSISTED_CORPUS_WINDOWS"))
    {
        const int nw = int(var("al_nw"));
        const uint32_t base = uint32_t(var("al_base"));
        std::vector<ysfx_real> a(5 * 320);
        ysfx_read_vmem(fx, base, a.data(), 5 * 320);
        std::ofstream f(wf, std::ios::app);
        f << "# " << g_name << " " << nw << "\n";
        for (int i = 0; i < nw; ++i)
            f << a[i] << " " << a[320 + i] << " " << a[640 + i] << " " << a[960 + i] << " " << a[1280 + i] << "\n";
    }
    if (ysfx_slider_get_value(fx, 8) >= 0.5)
    {
        r.src = int(ysfx_slider_get_value(fx, 1));
        r.voiced = ysfx_slider_get_value(fx, 18);
        r.f0 = ysfx_slider_get_value(fx, 19);
        r.f0lo = ysfx_slider_get_value(fx, 20);
        r.sib = ysfx_slider_get_value(fx, 21);
        for (int j = 0; j < 3; ++j)
        {
            r.res[j] = ysfx_slider_get_value(fx, uint32_t(22 + 2 * j));
            r.resx[j] = ysfx_slider_get_value(fx, uint32_t(23 + 2 * j));
        }
    }
    ysfx_free(fx);
    return r;
}

static void report(const std::string& name, const Learned& r)
{
    std::printf("     %-28s src %-10s voiced %3.0f%% pitch %4.0f Hz (low %4.0f) sib %4.1f dB res %5.0f/%4.1f %5.0f/%4.1f %5.0f/%4.1f\n",
                name.c_str(), r.kept ? "(kept)" : r.src >= 0 ? kSources[r.src] : "-", r.voiced, r.f0, r.f0lo, r.sib, r.res[0], r.resx[0],
                r.res[1], r.resx[1], r.res[2], r.resx[2]);
    std::printf("     %-28s level %6.1f dB  low %.2f  high %.3f  crest %4.1f dB  onsets %4.2f/s  consonants %.2f  pitch spread %4.1f st  high spread %4.1f dB\n", "",
                r.level, r.low, r.high, r.crest, r.onr, r.cons, r.pspread, r.hspread);
}

static void expect(const std::string& name, const Learned& r, int src, double f0 = 0, double tol = 0.1)
{
    report(name, r);
    check(r.src == src, name + ": reads as " + kSources[src]);
    if (f0 > 0)
    {
        char buf[96];
        std::snprintf(buf, sizeof(buf), ": median pitch %.0f Hz (expected %.0f)", r.f0, f0);
        check(std::fabs(r.f0 / f0 - 1) <= tol, name + buf);
    }
}

// writes a float 32 stereo WAV (for listening to the corpus: ASSISTED_CORPUS_DUMP=<dir>)
static void writeWav(const std::string& path, const Stereo& s)
{
    std::ofstream f(path, std::ios::binary);
    auto u32 = [&f](uint32_t v) { f.write(reinterpret_cast<const char*>(&v), 4); };
    auto u16 = [&f](uint16_t v) { f.write(reinterpret_cast<const char*>(&v), 2); };
    const uint32_t bytes = uint32_t(s.l.size() * 8);
    f.write("RIFF", 4); u32(36 + bytes); f.write("WAVEfmt ", 8); u32(16); u16(3); u16(2);
    u32(uint32_t(kSr)); u32(uint32_t(kSr) * 8); u16(8); u16(32); f.write("data", 4); u32(bytes);
    for (size_t i = 0; i < s.l.size(); ++i)
    {
        const float v[2] = { float(s.l[i]), float(s.r[i]) };
        f.write(reinterpret_cast<const char*>(v), 8);
    }
}

// a WAV file (PCM 16/24 bit or float 32), mono or stereo, at any rate (resampled linearly)
static bool readWav(const std::string& path, Stereo& out)
{
    std::ifstream f(path, std::ios::binary);
    std::vector<char> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (d.size() < 44 || std::memcmp(d.data(), "RIFF", 4) || std::memcmp(d.data() + 8, "WAVE", 4))
        return false;
    int fmt = 0, ch = 0, bits = 0;
    double rate = 0;
    size_t p = 12;
    while (p + 8 <= d.size())
    {
        uint32_t len;
        std::memcpy(&len, d.data() + p + 4, 4);
        if (!std::memcmp(d.data() + p, "fmt ", 4))
        {
            uint16_t a, c, b;
            uint32_t sr;
            std::memcpy(&a, d.data() + p + 8, 2);
            std::memcpy(&c, d.data() + p + 10, 2);
            std::memcpy(&sr, d.data() + p + 12, 4);
            std::memcpy(&b, d.data() + p + 22, 2);
            fmt = a; ch = c; rate = sr; bits = b;
        }
        else if (!std::memcmp(d.data() + p, "data", 4) && ch > 0)
        {
            const size_t bps = size_t(bits / 8), frames = std::min<size_t>(len, d.size() - p - 8) / (bps * ch);
            std::vector<double> l(frames), r(frames);
            for (size_t i = 0; i < frames; ++i)
            {
                for (int c = 0; c < std::min(ch, 2); ++c)
                {
                    const char* s = d.data() + p + 8 + (i * ch + c) * bps;
                    double v = 0;
                    if (fmt == 3 && bits == 32) { float x; std::memcpy(&x, s, 4); v = x; }
                    else if (bits == 16) { int16_t x; std::memcpy(&x, s, 2); v = x / 32768.0; }
                    else if (bits == 24) { int32_t x = (uint8_t(s[0]) << 8 | uint8_t(s[1]) << 16 | int8_t(s[2]) << 24) >> 8; v = x / 8388608.0; }
                    (c == 0 ? l : r)[i] = v;
                }
                if (ch == 1)
                    r[i] = l[i];
            }
            const size_t n = size_t(double(frames) * kSr / rate);
            out = Stereo(n);
            for (size_t i = 0; i < n; ++i)
            {
                const double x = double(i) * rate / kSr;
                const size_t a = size_t(x);
                const double fr = x - double(a);
                const size_t b = std::min(a + 1, frames - 1);
                out.l[i] = l[a] * (1 - fr) + l[b] * fr;
                out.r[i] = r[a] * (1 - fr) + r[b] * fr;
            }
            return n > 0;
        }
        p += 8 + len + (len & 1);
    }
    return false;
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf(stderr, "usage: %s <dir with assisted_eq.jsfx> [corpus dir]\n", argv[0]);
        return 2;
    }
    const std::string dir = argv[1], eq = dir + "/assisted_eq.jsfx";
    const double secs = 16;

    // our instruments
    std::vector<Note> bassLine, chords, lead;
    {
        static const int kLine[] = { 28, 28, 40, 31, 33, 33, 45, 35, 36, 36, 31, 33 };
        for (int i = 0; i < 64; ++i)
            bassLine.push_back({ i * 0.3, 0.26, kLine[i % 12], 100 });
        static const int kChords[4][3] = { { 60, 64, 67 }, { 57, 60, 64 }, { 53, 57, 60 }, { 55, 59, 62 } };
        for (int i = 0; i < 16; ++i)
            for (int k = 0; k < 3; ++k)
                chords.push_back({ i * 1.0, 0.9, kChords[i % 4][k], 90 });
        static const int kMel[] = { 69, 72, 74, 76, 74, 72, 69, 67, 69, 72, 76, 79 };
        for (int i = 0; i < 48; ++i)
            lead.push_back({ i * 0.333, 0.3, kMel[i % 12], 100 });
    }
    Stereo house = play(dir + "/drum_machine.jsfx", { { 0, 2 } }, {}, secs, 124);
    Stereo boom = play(dir + "/drum_machine.jsfx", { { 0, 4 } }, {}, secs, 90);
    Stereo bass = play(dir + "/bass.jsfx", {}, bassLine, secs, 120);
    Stereo keys = play(dir + "/keys.jsfx", {}, chords, secs, 120);
    Stereo synth = play(dir + "/synth.jsfx", {}, lead, secs, 120);
    Stereo man = voice(secs, 115, false, false, 7);
    Stereo woman = voice(secs, 262, true, true, 11);
    for (Stereo* s : { &house, &boom, &bass, &keys, &synth, &man, &woman })
        normalize(*s, -20);
    Stereo mix(size_t(secs * kSr));
    add(mix, house, 0.8);
    add(mix, bass, 0.7);
    add(mix, keys, 0.5);
    add(mix, woman, 0.8);

    if (const char* dump = std::getenv("ASSISTED_CORPUS_DUMP"))
    {
        const std::pair<const char*, const Stereo*> all[] = { { "drums_house", &house }, { "drums_boombap", &boom },
            { "bass", &bass }, { "keys", &keys }, { "synth", &synth }, { "man", &man }, { "woman", &woman }, { "mix", &mix } };
        for (const auto& [nm, sig] : all)
            writeWav(std::string(dump) + "/" + nm + ".wav", *sig);
    }

    g_name = "Drum Machine House";
    expect("Drum Machine House", learn(eq, house), 1);
    g_name = "Drum Machine Boom Bap";
    expect("Drum Machine Boom Bap", learn(eq, boom), 1);
    g_name = "Bass saw line from E1";
    expect("Bass saw line from E1", learn(eq, bass), 2);
    g_name = "Keys Tine EP chords";
    expect("Keys Tine EP chords", learn(eq, keys), 3);
    g_name = "Synth saw lead";
    expect("Synth saw lead", learn(eq, synth), 3, 440 * std::pow(2.0, 3 / 12.0), 0.15);
    g_name = "man speaking (synthetic)";
    expect("man speaking (synthetic)", learn(eq, man), 0, 115 * 0.92, 0.12);
    g_name = "woman singing (synthetic)";
    expect("woman singing (synthetic)", learn(eq, woman), 0, 262 * std::pow(2.0, 5 / 12.0), 0.15);
    g_name = "mix";
    expect("mix", learn(eq, mix), 4);

    // more styles of the same sources
    struct Kit { const char* name; double pattern, bpm, kickDecay; };
    static const Kit kKits[] = { { "Drum Machine Techno", 3, 130, 50 }, { "Drum Machine Trap", 7, 140, 50 },
                                 { "Drum Machine Breakbeat", 6, 170, 50 }, { "Drum Machine Rock", 12, 110, 50 },
                                 { "Drum Machine Funk", 13, 100, 50 }, { "Drum Machine House tight kick", 2, 124, 15 } };
    for (const Kit& k : kKits)
    {
        Stereo d = play(dir + "/drum_machine.jsfx", { { 0, k.pattern }, { 8, k.kickDecay } }, {}, secs, k.bpm);
        normalize(d, -20);
        g_name = k.name;
        expect(k.name, learn(eq, d), 1);
    }
    struct Inst { const char* name; const char* file; double osc; int kind; };  // kind 0 chords, 1 melody, 2 bass
    static const Inst kInsts[] = { { "Modal Piano chords", "modal_piano", -1, 0 }, { "Organ chords", "organ", -1, 0 },
                                   { "String Ensemble chords", "string_ensemble", -1, 0 }, { "Choir chords", "choir", -1, 0 },
                                   { "Pluck melody", "pluck", -1, 1 }, { "Wind melody", "wind", -1, 1 },
                                   { "Mallets melody", "mallets", -1, 1 }, { "FM melody", "fm", -1, 1 },
                                   { "Bass Sub line", "bass", 0, 2 }, { "Bass 808 line", "bass", 3, 2 } };
    for (const Inst& in : kInsts)
    {
        std::vector<std::pair<uint32_t, double>> sl;
        if (in.osc >= 0)
            sl.push_back({ 0, in.osc });
        Stereo x = play(dir + "/" + in.file + ".jsfx", sl, in.kind == 0 ? chords : in.kind == 1 ? lead : bassLine, secs, 120);
        normalize(x, -20);
        g_name = in.name;
        expect(in.name, learn(eq, x), in.kind == 2 ? 2 : 3);
    }
    {
        std::vector<Note> line;
        static const int kLine2[] = { 33, 45, 33, 43, 38, 38, 40, 43 };
        for (int i = 0; i < 64; ++i)
            line.push_back({ i * 0.25, 0.2, kLine2[i % 8], 110 });
        Stereo b = play(dir + "/bass.jsfx", {}, line, secs, 120);
        normalize(b, -20);
        g_name = "Bass line from A1";
        expect(g_name, learn(eq, b), 2);
        Stereo v = voice(secs, 95, false, false, 3);
        normalize(v, -20);
        g_name = "low man speaking (synthetic)";
        expect(g_name, learn(eq, v), 0, 95 * 0.92, 0.12);
        v = voice(secs, 210, true, false, 5);
        normalize(v, -20);
        g_name = "woman speaking (synthetic)";
        expect(g_name, learn(eq, v), 0, 210 * 0.92, 0.12);
        v = voice(secs, 131, false, true, 9);
        normalize(v, -20);
        g_name = "man singing (synthetic)";
        expect(g_name, learn(eq, v), 0, 131 * std::pow(2.0, 5 / 12.0), 0.15);
    }

    // recordings, when given
    if (argc > 2)
    {
        if (DIR* dp = opendir(argv[2]))
        {
            std::vector<std::string> names;
            while (dirent* de = readdir(dp))
            {
                const std::string f = de->d_name;
                if (f.size() > 4 && f.substr(f.size() - 4) == ".wav")
                    names.push_back(f.substr(0, f.size() - 4));
            }
            closedir(dp);
            std::sort(names.begin(), names.end());
            for (const std::string& nm : names)
            {
                std::ifstream t(std::string(argv[2]) + "/" + nm + ".txt");
                std::string want;
                t >> want;
                Stereo s;
                if (!readWav(std::string(argv[2]) + "/" + nm + ".wav", s))
                {
                    check(false, nm + ".wav: readable");
                    continue;
                }
                int src = -1;
                for (int k = 0; k < 5; ++k)
                    if (want == kSources[k])
                        src = k;
                if (src < 0)
                    report(nm, learn(eq, s));
                else
                {
                    g_name = nm;
                    const Learned r = learn(eq, s);
                    // a recording whose signs conflict keeps the user's Source: not wrong, counted apart
                    if (r.kept)
                    {
                        report(nm, r);
                        std::printf("kept %s: the signs conflict, Learn keeps the Source it has\n", nm.c_str());
                        ++g_kept;
                    }
                    else
                        expect(nm, r, src);
                }
            }
        }
    }
    if (g_kept)
        std::printf("\n%d recording(s) kept the Source it had", g_kept);
    std::printf("\n%d check(s) failed\n", g_fail);
    return g_fail ? 1 : 0;
}
