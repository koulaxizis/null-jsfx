/*
 * NULL JSFX - Sample Keys: reads an instrument as the JSFX's load_set does
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * An instrument is <name>.txt (the map) and <name>.flac (the notes) in a null_jsfx_keys folder:
 * REAPER's Data/null_jsfx_keys (where the JSFX finds them; a portable REAPER's first), else null_jsfx_keys in the home
 * folder. The file names are kSetFiles (SampleKeysSliders.hpp). The format and the reading are
 * the Drum Kit's (DrumKitFiles.hpp), plus format 2 (converted SFZ instruments, also chosen on
 * Set File). Not real-time safe: call it off the audio thread.
 */

#pragma once

#include "SampleKeysSliders.hpp"
#include "../drum_kit/DrumKitFiles.hpp"

#include <cctype>
#include <cstdio>
#include <string>

namespace nullsk {

// the folder that has instrument k's map, or "" when none has
inline std::string setFolder(int k)
{
    if (k < 0 || k >= kSets)
        return std::string();
    for (const std::string& dir : nullsmp::sampleFolders("null_jsfx_keys"))
    {
#ifdef _WIN32
        const std::string path = dir + "\\" + kSetFiles[k] + ".txt";
#else
        const std::string path = dir + "/" + kSetFiles[k] + ".txt";
#endif
        if (FILE* f = nullsmp::openUtf8(path.c_str()))
        {
            std::fclose(f);
            return dir;
        }
    }
    return std::string();
}

// load_set(k): its map, then its notes; out.ok tells whether it plays
inline void readSet(int k, Kit& out)
{
    const std::string dir = setFolder(k);
#ifdef _WIN32
    const std::string base = dir.empty() ? std::string() : dir + "\\" + kSetFiles[k];
#else
    const std::string base = dir.empty() ? std::string() : dir + "/" + kSetFiles[k];
#endif
    nulldk::readSetFiles(base, out, true);
}

// true when path names its file from a root: /x, \x (also \\server\x), C:\x or C:/x
inline bool isAbsolutePath(const std::string& path)
{
    if (!path.empty() && (path[0] == '/' || path[0] == '\\'))
        return true;
    return path.size() >= 3 && std::isalpha(static_cast<unsigned char>(path[0])) && path[1] == ':'
        && (path[2] == '/' || path[2] == '\\');
}

// the Set File's map as a file to open: an absolute path as it is; a relative one (studio/x.txt,
// as orOS Studio writes it) first as it is, then below each null_jsfx_keys folder in order
// (REAPER's Data/null_jsfx_keys/studio/x.txt first), with / and \ both as separators; the path
// as it is when none of them opens
inline std::string resolveSetFile(const std::string& map)
{
    if (map.empty() || isAbsolutePath(map))
        return map;
    if (FILE* f = nullsmp::openUtf8(map.c_str()))
    {
        std::fclose(f);
        return map;
    }
    std::string rel = map;
    for (char& c : rel)
#ifdef _WIN32
        if (c == '/')
            c = '\\';
#else
        if (c == '\\')
            c = '/';
#endif
    for (const std::string& dir : nullsmp::sampleFolders("null_jsfx_keys"))
    {
#ifdef _WIN32
        const std::string path = dir + "\\" + rel;
#else
        const std::string path = dir + "/" + rel;
#endif
        if (FILE* f = nullsmp::openUtf8(path.c_str()))
        {
            std::fclose(f);
            return path;
        }
    }
    return map;
}

// the set chosen on Set File: its map (a .txt of format 2, any folder; a relative path found by
// resolveSetFile), its audio the file the map names inside null_jsfx_keys (where the JSFX finds
// it: Data/null_jsfx_keys/<path>), else the same path below the map's folder (studio/audio/x.wav:
// <map folder>/audio/x.wav), else next to the map
inline void readSetFile(const std::string& setFile, Kit& out)
{
    const std::string map = resolveSetFile(setFile);
    if (!nulldk::readMap(map, out, true) || out.format != 2)
    {
        out.zones = 0;
        return;
    }
    std::vector<std::string> tries;
    for (const std::string& dir : nullsmp::sampleFolders("null_jsfx_keys"))
#ifdef _WIN32
        tries.push_back(dir + "\\" + out.audio);
#else
        tries.push_back(dir + "/" + out.audio);
#endif
    const size_t cut = map.find_last_of("/\\");
    const std::string dir = cut == std::string::npos ? std::string() : map.substr(0, cut + 1);
    const size_t first = out.audio.find('/');
    if (first != std::string::npos)
        tries.push_back(dir + out.audio.substr(first + 1));
    const size_t name = out.audio.find_last_of('/');
    tries.push_back(dir + (name == std::string::npos ? out.audio : out.audio.substr(name + 1)));
    for (const std::string& t : tries)
        if (FILE* f = nullsmp::openUtf8(t.c_str()))
        {
            std::fclose(f);
            nulldk::readAudio(t, out);
            return;
        }
    out.zones = 0;
}

} // namespace nullsk
