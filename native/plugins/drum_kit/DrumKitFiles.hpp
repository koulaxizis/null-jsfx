/*
 * NULL JSFX - Drum Kit: reads a kit as the JSFX's load_kit does
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * A kit is <name>.txt (the map: version 1, rate, channels, frames, zone count, then 11 values
 * per zone, separated by commas or newlines) and <name>.flac (the hits) in a null_jsfx_kits
 * folder: REAPER's Data/null_jsfx_kits (where the JSFX finds them), else null_jsfx_kits in the
 * home folder. The file names are kKitFiles (DrumKitSliders.hpp). The numbers are parsed as the
 * JSFX engine's text file_var does (one number per line or comma, lines without one skipped);
 * the hits are read through SamplerRead.hpp, with the conversions of the JSFX engine.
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
