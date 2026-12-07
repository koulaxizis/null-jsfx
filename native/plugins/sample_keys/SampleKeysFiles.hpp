/*
 * NULL JSFX - Sample Keys: reads an instrument as the JSFX's load_set does
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * An instrument is <name>.txt (the map) and <name>.flac (the notes) in a null_jsfx_keys folder:
 * REAPER's Data/null_jsfx_keys (where the JSFX finds them), else null_jsfx_keys in the home
 * folder. The file names are kSetFiles (SampleKeysSliders.hpp). The format and the reading are
 * the Drum Kit's (DrumKitFiles.hpp). Not real-time safe: call it off the audio thread.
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
    nulldk::readSetFiles(base, out);
}

} // namespace nullsk
