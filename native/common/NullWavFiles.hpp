/*
 * NULL JSFX - WAV files read off the audio thread, and the folders the interfaces offer them from
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Moved here from Noise Reduction's NoiseFile.hpp (4.3) so that the Assisted plugins' Reference
 * File reads files the same way:
 *  - WavStream reads a RIFF/WAVE file in chunks (PCM 8/16/24/32-bit, IEEE float 32/64-bit, also
 *    in WAVE_FORMAT_EXTENSIBLE), scaled to -1..1 like the JSFX's file_riff + file_mem.
 *  - dataFolders(name): REAPER's Data/<name> (where a JSFX slider:/<name> looks) and <name> in the
 *    home folder for other hosts; listWavFiles(name): the .wav files in them, sorted by name.
 */

#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
# ifndef NOMINMAX
#  define NOMINMAX
# endif
# include <windows.h>
#else
# include <dirent.h>
#endif

namespace nulljsfx {

// ---- WAV in chunks ---------------------------------------------------------------------------

class WavStream {
public:
    WavStream() = default;
    WavStream(const WavStream&) = delete;
    WavStream& operator=(const WavStream&) = delete;
    ~WavStream() { close(); }

    bool open(const char* path)
    {
        close();
        fFile = path && path[0] ? std::fopen(path, "rb") : nullptr;
        if (!fFile)
            return false;
        unsigned char hdr[12];
        if (std::fread(hdr, 1, 12, fFile) != 12 || std::memcmp(hdr, "RIFF", 4) || std::memcmp(hdr + 8, "WAVE", 4))
            return fail();
        uint32_t format = 0;
        bool haveFmt = false;
        for (;;)
        {
            unsigned char ch[8];
            if (std::fread(ch, 1, 8, fFile) != 8)
                return fail();
            const uint32_t size = u32(ch + 4);
            if (!std::memcmp(ch, "fmt ", 4))
            {
                unsigned char fmt[40] = {};
                const uint32_t n = size < 40 ? size : 40;
                if (size < 16 || std::fread(fmt, 1, n, fFile) != n)
                    return fail();
                format = u16(fmt);
                fChannels = int(u16(fmt + 2));
                fRate = double(u32(fmt + 4));
                fBits = u16(fmt + 14);
                if (format == 0xFFFE && n >= 26)
                    format = u16(fmt + 24); // the sub-format GUID starts with the format tag
                haveFmt = true;
                if (!skip(uint64_t(size - n) + (size & 1)))
                    return fail();
            }
            else if (!std::memcmp(ch, "data", 4))
            {
                fBytes = (fBits + 7) / 8;
                if (!haveFmt || fChannels <= 0 || fRate <= 0.0 || fBytes == 0 || (format != 1 && format != 3) ||
                    (format == 3 && fBits != 32 && fBits != 64) || (format == 1 && fBits > 32))
                    return fail();
                fFloat = format == 3;
                fLeft = uint64_t(size / fBytes);
                fLeft -= fLeft % uint64_t(fChannels);
                return true;
            }
            else if (!skip(uint64_t(size) + (size & 1)))
                return fail();
        }
    }

    int channels() const { return fChannels; }
    double sampleRate() const { return fRate; }
    // values (frames x channels) not yet read, as the JSFX's file_avail()
    uint64_t avail() const { return fLeft; }

    // reads up to n values into dst; returns how many, as the JSFX's file_mem()
    uint64_t read(double* dst, uint64_t n)
    {
        if (!fFile)
            return 0;
        n = std::min(n, fLeft);
        uint64_t done = 0;
        unsigned char raw[4096 * 8];
        while (done < n)
        {
            const uint64_t want = std::min<uint64_t>(n - done, sizeof(raw) / fBytes);
            const uint64_t got = std::fread(raw, fBytes, size_t(want), fFile);
            const unsigned char* p = raw;
            for (uint64_t i = 0; i < got; ++i, p += fBytes)
                dst[done + i] = decode(p);
            done += got;
            if (got < want)
            {
                fLeft = 0;
                break;
            }
        }
        if (fLeft >= done)
            fLeft -= done;
        return done;
    }

    void close()
    {
        if (fFile)
            std::fclose(fFile);
        fFile = nullptr;
        fChannels = 0;
        fRate = 0.0;
        fLeft = 0;
    }

private:
    static uint32_t u32(const unsigned char* p)
    {
        return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
    }
    static uint32_t u16(const unsigned char* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8; }

    bool fail()
    {
        close();
        return false;
    }

    // forward in steps that fit a 32-bit long (Windows)
    bool skip(uint64_t n)
    {
        while (n > 0)
        {
            const uint64_t step = n < 0x40000000u ? n : 0x40000000u;
            if (std::fseek(fFile, long(step), SEEK_CUR) != 0)
                return false;
            n -= step;
        }
        return true;
    }

    double decode(const unsigned char* p) const
    {
        if (fFloat && fBits == 32)
        {
            float x;
            std::memcpy(&x, p, 4);
            return x;
        }
        if (fFloat)
        {
            double x;
            std::memcpy(&x, p, 8);
            return x;
        }
        if (fBits <= 8)
            return (double(p[0]) - 128.0) / 128.0;
        uint32_t u = 0;
        for (uint32_t b = 0; b < fBytes; ++b)
            u |= uint32_t(p[b]) << (8 * b);
        const int32_t s = int32_t(u << (32 - 8 * fBytes)); // sign-extend via the top bits
        return double(s) / 2147483648.0;
    }

    std::FILE* fFile = nullptr;
    int fChannels = 0;
    double fRate = 0.0;
    uint32_t fBits = 0, fBytes = 0;
    bool fFloat = false;
    uint64_t fLeft = 0;
};

// ---- the files the interfaces offer ---------------------------------------------------------

inline std::vector<std::string> dataFolders(const std::string& name)
{
    std::vector<std::string> dirs;
#ifdef _WIN32
    if (const char* a = std::getenv("APPDATA"))
        dirs.push_back(std::string(a) + "\\REAPER\\Data\\" + name);
    if (const char* h = std::getenv("USERPROFILE"))
        dirs.push_back(std::string(h) + "\\" + name);
#else
    const char* h = std::getenv("HOME");
    const std::string home = h ? h : "";
# ifdef __APPLE__
    dirs.push_back(home + "/Library/Application Support/REAPER/Data/" + name);
# else
    const char* x = std::getenv("XDG_CONFIG_HOME");
    dirs.push_back((x && x[0] ? std::string(x) : home + "/.config") + "/REAPER/Data/" + name);
# endif
    dirs.push_back(home + "/" + name);
#endif
    return dirs;
}

// full paths of the .wav files in those folders, sorted by file name
inline std::vector<std::string> listWavFiles(const std::string& name)
{
    auto isWav = [](const std::string& name) {
        if (name.size() < 5 || name[0] == '.')
            return false;
        std::string ext = name.substr(name.size() - 4);
        for (char& c : ext)
            c = char(std::tolower(static_cast<unsigned char>(c)));
        return ext == ".wav";
    };
    std::vector<std::pair<std::string, std::string>> found; // (name, path)
    for (const std::string& dir : dataFolders(name))
    {
#ifdef _WIN32
        WIN32_FIND_DATAA fd;
        HANDLE hd = FindFirstFileA((dir + "\\*.wav").c_str(), &fd);
        if (hd == INVALID_HANDLE_VALUE)
            continue;
        do
        {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && isWav(fd.cFileName))
                found.emplace_back(fd.cFileName, dir + "\\" + fd.cFileName);
        } while (FindNextFileA(hd, &fd));
        FindClose(hd);
#else
        DIR* d = opendir(dir.c_str());
        if (!d)
            continue;
        while (dirent* e = readdir(d))
            if (isWav(e->d_name))
                found.emplace_back(e->d_name, dir + "/" + e->d_name);
        closedir(d);
#endif
    }
    std::sort(found.begin(), found.end());
    std::vector<std::string> paths;
    for (auto& f : found)
        paths.push_back(f.second);
    return paths;
}

} // namespace nulljsfx
