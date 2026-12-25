/*
 * NULL JSFX - the REAPER Data folders where the native plugins look for their files
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * A JSFX file slider (slider:/null_jsfx_kits and the like) reads REAPER's resource path:
 * the folder of reaper.exe when a reaper.ini lies beside it (a portable install), else the
 * user's REAPER folder (%APPDATA%\REAPER, ~/.config/REAPER, ~/Library/Application Support/
 * REAPER). reaperDataFolders() gives the Data folders in that order, so a VST3/CLAP/LV2 in a
 * portable REAPER finds the same files as the JSFX beside it (4.8: before, the natives only
 * looked in the user's REAPER folder and the home folder, and Drum Kit, Sample Keys and
 * Sampler were silent in a portable REAPER while the JSFX played).
 *  - the host's own folder counts only when reaper.ini lies there: any other host (or REAPER
 *    installed normally) adds nothing;
 *  - REAPER's plugin bridge (reaper_host64.exe and the like) lies in REAPER's folder too;
 *  - on macOS the folder that holds REAPER.app is tried too.
 * The callers add the folder name (null_jsfx_kits, ...) and the home folder after these.
 * Not real-time safe: call it off the audio thread.
 */

#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#ifdef _WIN32
# ifndef NOMINMAX
#  define NOMINMAX
# endif
# include <windows.h>
#elif defined(__APPLE__)
# include <climits>
# include <mach-o/dyld.h>
#else
# include <climits>
# include <unistd.h>
#endif

namespace nulljsfx {

#ifdef _WIN32
inline constexpr char kDirSep = '\\';
#else
inline constexpr char kDirSep = '/';
#endif

// the full path of the host's executable, "" when it cannot be read
inline std::string hostExecutable()
{
#ifdef _WIN32
    char buf[MAX_PATH * 4];
    const DWORD n = GetModuleFileNameA(nullptr, buf, DWORD(sizeof(buf)));
    if (n == 0 || n >= sizeof(buf))
        return std::string();
    return std::string(buf, n);
#elif defined(__APPLE__)
    char buf[PATH_MAX * 4];
    uint32_t size = sizeof(buf);
    if (_NSGetExecutablePath(buf, &size) != 0)
        return std::string();
    char real[PATH_MAX];
    if (realpath(buf, real))
        return std::string(real);
    return std::string(buf);
#else
    char buf[PATH_MAX * 4];
    const ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n <= 0)
        return std::string();
    return std::string(buf, size_t(n));
#endif
}

// the folder of a path, without its last separator; "" when it has none
inline std::string parentFolder(const std::string& path)
{
    const size_t cut = path.find_last_of("/\\");
    return cut == std::string::npos ? std::string() : path.substr(0, cut);
}

inline bool fileExists(const std::string& path)
{
    if (std::FILE* f = std::fopen(path.c_str(), "rb"))
    {
        std::fclose(f);
        return true;
    }
    return false;
}

// the portable REAPER's resource folder the host runs from, "" when it is no portable REAPER
inline std::string portableReaperFolder()
{
    const std::string dir = parentFolder(hostExecutable());
    if (dir.empty())
        return std::string();
    if (fileExists(dir + kDirSep + "reaper.ini"))
        return dir;
#ifdef __APPLE__
    // .../REAPER.app/Contents/MacOS/REAPER: the folder that holds REAPER.app
    const std::string tail = ".app/Contents/MacOS";
    if (dir.size() > tail.size() && dir.compare(dir.size() - tail.size(), tail.size(), tail) == 0)
    {
        const std::string outer = parentFolder(dir.substr(0, dir.size() - tail.size()));
        if (!outer.empty() && fileExists(outer + "/reaper.ini"))
            return outer;
    }
#endif
    return std::string();
}

// REAPER's Data folders, where a JSFX file slider looks: the portable REAPER's first (when the
// host is one), then the user's REAPER folder's
inline std::vector<std::string> reaperDataFolders()
{
    std::vector<std::string> dirs;
    const std::string portable = portableReaperFolder();
    if (!portable.empty())
        dirs.push_back(portable + kDirSep + "Data");
#ifdef _WIN32
    if (const char* a = std::getenv("APPDATA"))
        dirs.push_back(std::string(a) + "\\REAPER\\Data");
#else
    const char* h = std::getenv("HOME");
    const std::string home = h ? h : "";
# ifdef __APPLE__
    dirs.push_back(home + "/Library/Application Support/REAPER/Data");
# else
    const char* x = std::getenv("XDG_CONFIG_HOME");
    dirs.push_back((x && x[0] ? std::string(x) : home + "/.config") + "/REAPER/Data");
# endif
#endif
    if (dirs.size() == 2 && dirs[0] == dirs[1])
        dirs.pop_back();
    return dirs;
}

// the home folder (USERPROFILE on Windows, HOME elsewhere), "" when unset
inline std::string homeFolder()
{
#ifdef _WIN32
    const char* h = std::getenv("USERPROFILE");
#else
    const char* h = std::getenv("HOME");
#endif
    return h ? std::string(h) : std::string();
}

// <Data>/<name> for each REAPER Data folder, then <home>/<name>: where the natives look for the
// files of a JSFX slider:/<name>
inline std::vector<std::string> dataFolders(const std::string& name)
{
    std::vector<std::string> dirs;
    for (const std::string& d : reaperDataFolders())
        dirs.push_back(d + kDirSep + name);
#ifdef _WIN32
    if (std::getenv("USERPROFILE"))
        dirs.push_back(homeFolder() + kDirSep + name);
#else
    dirs.push_back(homeFolder() + kDirSep + name);
#endif
    return dirs;
}

} // namespace nulljsfx
