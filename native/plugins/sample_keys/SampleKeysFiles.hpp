/*
 * NULL JSFX - Sample Keys: reads an instrument as the JSFX's load_set does
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * An instrument is <name>.txt (the map) and <name>.flac (the notes) in a null_jsfx_keys folder:
 * REAPER's Data/null_jsfx_keys (where the JSFX finds them), else null_jsfx_keys in the home
 * folder. The file names are kSetFiles (SampleKeysSliders.hpp). The format and the reading are
 * the Drum Kit's (DrumKitFiles.hpp), plus format 2 (converted SFZ instruments, also chosen on
 * Set File). Not real-time safe: call it off the audio thread.
 */

#pragma once

#include "SampleKeysSliders.hpp"
#include "../drum_kit/DrumKitFiles.hpp"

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

// the set chosen on Set File: its map (a .txt of format 2, any folder), its audio the file the map
// names inside null_jsfx_keys (where the JSFX finds it: Data/null_jsfx_keys/<path>), else the
// same path below the map's folder (studio/audio/x.wav: <map folder>/audio/x.wav), else next to
// the map
inline void readSetFile(const std::string& map, Kit& out)
{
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
