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

// a set's map (base + ".txt") and its audio (base + ".flac"); out.ok tells whether it plays
// (also read by Sample Keys, whose instruments have the same format). base "" reads nothing.
inline void readSetFiles(const std::string& base, Kit& out)
{
    out.data.clear();
    out.ok = false;
    out.zones = 0;
    out.frames = 0;
    out.channels = 2;
    out.rate = 44100;
    if (base.empty())
        return;
    const std::vector<double> v = readNumbers(base + ".txt");
    if (v.size() < 5 || v[0] != 1)
        return;
    out.rate = v[1];
    out.channels = int(v[2]);
    out.frames = v[3];
    const int nz = int(std::max(0.0, std::min(double(kZoneMax), std::floor(v[4]))));
    for (int i = 0; i < nz * kZoneValues; ++i)
        out.zt[i] = size_t(5 + i) < v.size() ? v[size_t(5 + i)] : 0.0;
    out.zones = nz;
    if (nz <= 0)
        return;
    nullsmp::SampleFile file;
    if (!nullsmp::readSample((base + ".flac").c_str(), file, kMaxValues) || file.channels <= 0 || file.sampleRate <= 0)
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
