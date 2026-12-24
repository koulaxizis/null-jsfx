/*
 * NULL JSFX - Drum Kit: reads a kit as the JSFX's load_kit does
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * A kit is <name>.txt (the map: version 1, rate, channels, frames, zone count, then 11 values
 * per zone, separated by commas or newlines) and <name>.flac (the hits) in a null_jsfx_kits
 * folder: REAPER's Data/null_jsfx_kits (where the JSFX finds them; a portable REAPER's first), else null_jsfx_kits in the
 * home folder. The file names are kKitFiles (DrumKitSliders.hpp). The numbers are parsed as the
 * JSFX engine's text file_var does (one number per line or comma, lines without one skipped);
 * the hits are read through SamplerRead.hpp, with the conversions of the JSFX engine. A Kit
 * File (4.8, readKitFile) is a text file naming the user's own audio files, read as the JSFX's
 * load_kit_file reads it.
 * Not real-time safe: call it off the audio thread.
 */

#pragma once

#include "DrumKitDSP.hpp"
#include "DrumKitSliders.hpp"
#include "../sampler/SamplerFiles.hpp"
#include "../sampler/SamplerRead.hpp"

#include <cstdio>
#include <string>

namespace nulldk {

// the folder that has kit k's map, or "" when none has
inline std::string kitFolder(int k)
{
    if (k < 0 || k >= kKits)
        return std::string();
    for (const std::string& dir : nullsmp::sampleFolders("null_jsfx_kits"))
    {
#ifdef _WIN32
        const std::string path = dir + "\\" + kKitFiles[k] + ".txt";
#else
        const std::string path = dir + "/" + kKitFiles[k] + ".txt";
#endif
        if (FILE* f = nullsmp::openUtf8(path.c_str()))
        {
            std::fclose(f);
            return dir;
        }
    }
    return std::string();
}

// the numbers of a text file as file_var reads them
inline std::vector<double> readNumbers(const std::string& path)
{
    std::vector<double> out;
    FILE* f = nullsmp::openUtf8(path.c_str());
    if (!f)
        return out;
    std::string buf;
    int ch;
    do
    {
        buf.clear();
        while ((ch = std::fgetc(f)) != EOF && ch != '\n' && ch != ',')
            buf.push_back(char(ch));
        // a number at the start (after spaces), with '.' as the decimal point whatever the locale
        size_t i = 0;
        while (i < buf.size() && (buf[i] == ' ' || buf[i] == '\t' || buf[i] == '\r'))
            ++i;
        double sign = 1;
        if (i < buf.size() && (buf[i] == '-' || buf[i] == '+'))
            sign = buf[i++] == '-' ? -1 : 1;
        bool digits = false;
        double v = 0;
        while (i < buf.size() && buf[i] >= '0' && buf[i] <= '9')
        {
            v = v * 10 + (buf[i++] - '0');
            digits = true;
        }
        if (i < buf.size() && buf[i] == '.')
        {
            ++i;
            double scale = 0.1;
            while (i < buf.size() && buf[i] >= '0' && buf[i] <= '9')
            {
                v += (buf[i++] - '0') * scale;
                scale /= 10;
                digits = true;
            }
        }
        if (digits)
            out.push_back(sign * v);
    } while (ch != EOF);
    std::fclose(f);
    return out;
}

// a set's map; format 2 (Sample Keys' converted SFZ instruments) only when allowed. Clears out
// and fills its map part; false when the map does not play.
inline bool readMap(const std::string& path, Kit& out, bool format2)
{
    out.data.clear();
    out.ok = false;
    out.zones = 0;
    out.frames = 0;
    out.channels = 2;
    out.rate = 44100;
    out.format = 1;
    out.zx.clear();
    out.zg.clear();
    out.audio.clear();
    if (path.empty())
        return false;
    const std::vector<double> v = readNumbers(path);
    if (v.size() < 5 || !(v[0] == 1 || (format2 && v[0] == 2)))
        return false;
    out.rate = v[1];
    out.channels = int(v[2]);
    out.frames = v[3];
    const int nz = int(std::max(0.0, std::min(double(kZoneMax), std::floor(v[4]))));
    auto at = [&v](size_t i) { return i < v.size() ? v[i] : 0.0; };
    if (v[0] == 1)
    {
        for (int i = 0; i < nz * kZoneValues; ++i)
            out.zt[i] = at(size_t(5 + i));
    }
    else
    {
        // the audio file's path, one byte per number (read_map's #sk_path)
        const int nl = int(std::max(0.0, std::min(240.0, std::floor(at(5)))));
        size_t i = 6;
        for (int c = 0; c < nl; ++c, ++i)
            out.audio.push_back(char(int(at(i)) & 0xFF));
        out.format = 2;
        out.zx.assign(size_t(nz) * kZoneValues2, 0.0);
        for (size_t z = 0; z < out.zx.size(); ++z)
            out.zx[z] = at(i + z);
        for (int z = 0; z < nz; ++z)
            for (int j = 0; j < kZoneValues; ++j)
                out.zt[z * kZoneValues + j] = out.zx[size_t(z) * kZoneValues2 + j];
        // each zone's round robin group: the first zone with its keys, lowest velocity and
        // sequence length (load_set)
        out.zg.assign(size_t(nz), 0);
        for (int z = 0; z < nz; ++z)
        {
            const double* zb = &out.zx[size_t(z) * kZoneValues2];
            out.zg[z] = z;
            for (int j = 0; j < z; ++j)
            {
                const double* zc = &out.zx[size_t(j) * kZoneValues2];
                if (eelEq(zc[0], zb[0]) && eelEq(zc[1], zb[1]) && eelEq(zc[3], zb[3]) && eelEq(zc[28], zb[28]))
                {
                    out.zg[z] = j;
                    break;
                }
            }
        }
    }
    out.zones = nz;
    return nz > 0;
}

// a set's audio (after readMap); out.ok tells whether the set plays
inline void readAudio(const std::string& path, Kit& out)
{
    nullsmp::SampleFile file;
    if (path.empty() || !nullsmp::readSample(path.c_str(), file, kMaxValues) || file.channels <= 0 || file.sampleRate <= 0)
    {
        out.zones = 0;
        return;
    }
    const size_t n = file.data.size() - file.data.size() % size_t(file.channels);
    if (n < size_t(file.channels))
    {
        out.zones = 0;
        return;
    }
    out.data.swap(file.data);
    out.data.resize(n);
    out.channels = file.channels;
    out.rate = file.sampleRate;
    out.frames = double(n / size_t(file.channels));
    out.ok = true;
}

// a set's map (base + ".txt") and its audio (base + ".flac"); out.ok tells whether it plays
// (also read by Sample Keys, whose instruments have the same format; format 2 only there).
// base "" reads nothing.
inline void readSetFiles(const std::string& base, Kit& out, bool format2 = false)
{
    if (!readMap(base.empty() ? std::string() : base + ".txt", out, format2))
    {
        out.zones = 0;
        return;
    }
    readAudio(base + ".flac", out);
}

// ---- the Kit File (4.8): load_kit_file of the JSFX ----

static constexpr int kKitFileMax = 512;      // KF_MAX: hits
static constexpr double kKitFileLen = 20;    // KF_LEN: seconds per hit
static constexpr double kKitFileRate = 44100; // fsr of a Kit File

inline bool kfSpace(int c) { return c == 32 || c == 9 || c == 13 || c == 10; }

// kf_audio: the name ends with .wav or .flac, in any case
inline bool kfAudio(const std::string& s)
{
    auto lc = [&s](size_t i) { int c = static_cast<unsigned char>(s[i]); return c >= 65 && c <= 90 ? c + 32 : c; };
    const size_t n = s.size();
    return (n > 4 && lc(n - 4) == '.' && lc(n - 3) == 'w' && lc(n - 2) == 'a' && lc(n - 1) == 'v') ||
           (n > 5 && lc(n - 5) == '.' && lc(n - 4) == 'f' && lc(n - 3) == 'l' && lc(n - 2) == 'a' && lc(n - 1) == 'c');
}

inline bool kfAbsolute(const std::string& p)
{
    return !p.empty() && (p[0] == '/' || p[0] == '\\' || (p.size() >= 3 && p[1] == ':'));
}

inline bool kfExists(const std::string& path)
{
    if (FILE* f = nullsmp::openUtf8(path.c_str()))
    {
        std::fclose(f);
        return true;
    }
    return false;
}

// path with the separators of this system
inline std::string kfNative(std::string p)
{
    for (char& c : p)
#ifdef _WIN32
        if (c == '/')
            c = '\\';
#else
        if (c == '\\')
            c = '/';
#endif
    return p;
}

// the Kit File's path as a file to open: an absolute path as it is; a relative one (kitfiles/x.txt
// or x.txt) as it is, then below each null_jsfx_kits folder, then below their kitfiles folders
inline std::string resolveKitFile(const std::string& file)
{
    if (file.empty() || kfAbsolute(file) || kfExists(file))
        return file;
#ifdef _WIN32
    const char* sep = "\\";
#else
    const char* sep = "/";
#endif
    const std::string rel = kfNative(file);
    for (const std::string& dir : nullsmp::sampleFolders("null_jsfx_kits"))
        for (const std::string& t : { dir + sep + rel, dir + sep + "kitfiles" + sep + rel })
            if (kfExists(t))
                return t;
    return file;
}

// an audio file a Kit File names: an absolute path as it is; a relative one below the user
// folder beside the Kit File's folder (null_jsfx_kits/kitfiles/x.txt -> null_jsfx_kits/user/,
// where the JSFX reads it), else below the other null_jsfx_kits/user folders; "" when none opens
inline std::string resolveKitAudio(const std::string& name, const std::string& kitFile)
{
    if (kfAbsolute(name))
        return kfExists(name) ? name : std::string();
#ifdef _WIN32
    const char* sep = "\\";
#else
    const char* sep = "/";
#endif
    const std::string rel = kfNative(name);
    const size_t cut = kitFile.find_last_of("/\\");
    std::vector<std::string> tries;
    if (cut != std::string::npos && cut > 0) {
        const size_t up = kitFile.find_last_of("/\\", cut - 1);
        if (up != std::string::npos)
            tries.push_back(kitFile.substr(0, up + 1) + "user" + sep + rel);
    }
    for (const std::string& dir : nullsmp::sampleFolders("null_jsfx_kits"))
        tries.push_back(dir + sep + "user" + sep + rel);
    for (const std::string& t : tries)
        if (kfExists(t))
            return t;
    return std::string();
}

// load_kit_file: the Kit File's lines "<key> [<lo>-<hi>] <file>", parsed character by
// character as the JSFX does, each line's audio read as file_riff + file_mem read it (WAV or
// FLAC), to two channels, at most 20 s and at most what the kit's memory holds. out.ok tells
// whether a hit plays; out.miss counts the lines whose file did not play.
inline void readKitFile(const std::string& kitFile, Kit& out)
{
    out.data.clear();
    out.ok = false;
    out.zones = 0;
    out.frames = 0;
    out.channels = 2;
    out.rate = kKitFileRate;
    out.format = 1;
    out.zx.clear();
    out.zg.clear();
    out.audio.clear();
    out.zr.assign(size_t(kZoneMax), 1.0);
    out.miss = 0;
    out.secs = 0;
    if (kitFile.empty())
        return;
    const std::string path = resolveKitFile(kitFile);
    FILE* f = nullsmp::openUtf8(path.c_str());
    if (!f)
        return;
    double nfr = 0;
    int nz = 0, w = 0;
    std::string ln;
    while (w < 4096 && nz < kKitFileMax)
    {
        // file_string: a line with its newline (0 characters at the end of the file)
        ln.clear();
        int ch;
        while ((ch = std::fgetc(f)) != EOF)
        {
            if (ln.size() < 65536)
                ln.push_back(char(ch));
            if (ch == '\n')
                break;
        }
        if (ln.empty())
            break;
        w += 1;
        auto at = [&ln](size_t i) { return int(static_cast<unsigned char>(ln[i])); };
        size_t n = ln.size();
        while (n > 0 && kfSpace(at(n - 1)))
            n -= 1;
        size_t i = 0;
        int c = n > 0 ? at(0) : 0;
        while (i < n && kfSpace(c))
        {
            i += 1;
            c = i < n ? at(i) : 0;
        }
        double key = -1;
        if (i < n && c >= 48 && c <= 57)
        {
            key = 0;
            while (i < n && c >= 48 && c <= 57)
            {
                key = key * 10 + c - 48;
                i += 1;
                c = i < n ? at(i) : 0;
            }
        }
        bool ok = key >= 0 && key <= 127 && i < n && kfSpace(c);
        double lo = 1, hi = 127;
        if (ok)
        {
            while (i < n && kfSpace(c))
            {
                i += 1;
                c = i < n ? at(i) : 0;
            }
            // a velocity range lo-hi, followed by a space
            size_t j = i;
            double a = 0, b = 0;
            while (j < n && c >= 48 && c <= 57)
            {
                a = a * 10 + c - 48;
                j += 1;
                c = j < n ? at(j) : 0;
            }
            if (j > i && j < n && c == 45)
            {
                j += 1;
                const size_t f0 = j;
                c = j < n ? at(j) : 0;
                while (j < n && c >= 48 && c <= 57)
                {
                    b = b * 10 + c - 48;
                    j += 1;
                    c = j < n ? at(j) : 0;
                }
                if (j > f0 && j < n && kfSpace(c))
                {
                    lo = std::max(1.0, std::min(127.0, a));
                    hi = std::max(lo, std::min(127.0, b));
                    i = j;
                    while (i < n && kfSpace(c))
                    {
                        i += 1;
                        c = i < n ? at(i) : 0;
                    }
                }
            }
            ok = i < n;
        }
        if (!ok)
            continue;
        const std::string name = ln.substr(i, n - i);
        bool played = false;
        const std::string audio = kfAudio(name) ? resolveKitAudio(name, path) : std::string();
        nullsmp::SampleFile file;
        if (!audio.empty() && nullsmp::readSample(audio.c_str(), file, kMaxValues) && file.channels > 0 && file.sampleRate > 0)
        {
            const int fch = file.channels;
            const double rt = file.sampleRate;
            double fr = std::floor(double(file.data.size()) / fch);
            fr = std::min(fr, std::floor(rt * kKitFileLen));
            fr = std::min(fr, std::floor((double(kMaxValues) - nfr * 2) / std::max(2, fch)));
            if (fr >= 4)
            {
                const size_t nf = size_t(fr);
                const size_t base = out.data.size();
                out.data.resize(base + nf * 2);
                for (size_t k = 0; k < nf; ++k)
                {
                    out.data[base + 2 * k] = file.data[k * size_t(fch)];
                    out.data[base + 2 * k + 1] = file.data[k * size_t(fch) + (fch > 1 ? 1 : 0)];
                }
                // the round robin number: the earlier hits of this key and velocities, plus one
                double rr = 1;
                for (int z = 0; z < nz; ++z)
                {
                    const double* zb = out.zt + z * kZoneValues;
                    if (eelEq(zb[0], key) && eelEq(zb[3], lo) && eelEq(zb[4], hi))
                        rr += 1;
                }
                double* zb = out.zt + nz * kZoneValues;
                zb[0] = key; zb[1] = key; zb[2] = key; zb[3] = lo; zb[4] = hi; zb[5] = rr;
                zb[6] = nfr; zb[7] = fr; zb[8] = 0; zb[9] = 0;
                zb[10] = eelEq(key, 42) || eelEq(key, 44) || eelEq(key, 46) ? 1 : 0;
                out.zr[size_t(nz)] = rt / kKitFileRate;
                out.secs += fr / rt;
                nfr += fr;
                nz += 1;
                played = true;
            }
        }
        if (!played)
            out.miss += 1;
    }
    std::fclose(f);
    out.zones = nz;
    out.frames = nfr;
    out.ok = nz > 0;
}

// load_kit(k): its map, then its hits
inline void readKit(int k, Kit& out)
{
    const std::string dir = kitFolder(k);
#ifdef _WIN32
    const std::string base = dir.empty() ? std::string() : dir + "\\" + kKitFiles[k];
#else
    const std::string base = dir.empty() ? std::string() : dir + "/" + kKitFiles[k];
#endif
    readSetFiles(base, out);
}

} // namespace nulldk
