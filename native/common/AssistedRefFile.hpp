/*
 * NULL JSFX - Assisted plugins: the Reference File (4.3)
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Learn Reference with Reference From on File learns from a WAV file in place of inputs 3/4: the
 * JSFX's al_rf_open / al_rf_next (tools/assisted_learn.eel). The plugin reads the file off the
 * audio thread (setState "referencefile") into a RefFile, the first kRefMaxSeconds at the file's
 * own rate, and hands it to the audio thread (NullMailbox.hpp). RefFeed then plays it at the
 * plugin's rate with the JSFX's linear resampling, in the same order of operations.
 *
 * The JSFX reads the whole file at once in @block; the native plugins feed kRefStep samples per
 * block so the audio thread never stalls. The sample sequence is the same, so is what Learn
 * Reference learns; only the moment it finishes differs (about two seconds later).
 *
 * The samples are kept as float: exact for 8, 16 and 24-bit PCM and 32-bit float files.
 */

#pragma once

#include "NullWavFiles.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace nullassisted {

static constexpr double kRefMaxSeconds = 30; // al_rfmax
static constexpr int kRefStep = 8192;        // file samples fed per block
static constexpr const char* kRefFolder = "null_jsfx_reference";

// the first kRefMaxSeconds of a WAV file, frames x channels at the file's rate
struct RefFile {
    std::vector<float> data;
    int channels = 0;
    double rate = 0;
    int64_t frames = 0;
};

// reads path into f (not on the audio thread); an unreadable file leaves f empty
inline void loadRefFile(const char* path, RefFile& f)
{
    f.data.clear();
    f.channels = 0;
    f.rate = 0;
    f.frames = 0;
    nulljsfx::WavStream w;
    if (!w.open(path) || w.channels() <= 0 || !(w.sampleRate() > 0))
        return;
    const int nch = w.channels();
    const double fsr = w.sampleRate();
    // al_rftot = min(floor(file_avail / nch), floor(al_rfmax * fsr))
    const double tot = std::min(std::floor(double(w.avail()) / nch), std::floor(kRefMaxSeconds * fsr));
    if (!(tot > 0))
        return;
    std::vector<double> buf(size_t(tot) * size_t(nch));
    const uint64_t got = w.read(buf.data(), uint64_t(buf.size()));
    w.close();
    const int64_t frames = int64_t(got / uint64_t(nch));
    if (frames <= 0)
        return;
    f.data.assign(buf.begin(), buf.begin() + frames * nch);
    f.channels = nch;
    f.rate = fsr;
    f.frames = frames;
}

// al_rf_open / al_rf_next over a loaded RefFile (audio thread: no allocation)
class RefFeed {
public:
    // al_rf_open: true when there is something to play at sample rate sr
    bool open(const RefFile& f, double sr)
    {
        fFile = &f;
        fI = 0;
        fOut = 0;
        if (f.channels <= 0 || !(f.rate > 0) || f.frames <= 0 || !(sr > 0))
            return false;
        fRat = f.rate / sr;
        fOut = std::floor(double(f.frames) / fRat);
        return fOut > 0;
    }

    // al_rf_next: the next sample in l, r (a mono file feeds both); false after the last one
    bool next(double& l, double& r)
    {
        if (!fFile || fI >= fOut)
            return false;
        const RefFile& f = *fFile;
        const int ch = f.channels;
        double p = fI * fRat;
        const double fr = p - std::floor(p);
        p = std::floor(p);
        const double q = std::min(p + 1, double(f.frames) - 1);
        const size_t a = size_t(p) * size_t(ch);
        const size_t c = size_t(q) * size_t(ch);
        l = double(f.data[a]) * (1 - fr) + double(f.data[c]) * fr;
        r = ch > 1 ? double(f.data[a + 1]) * (1 - fr) + double(f.data[c + 1]) * fr : l;
        fI += 1;
        return true;
    }

private:
    const RefFile* fFile = nullptr;
    double fI = 0, fOut = 0, fRat = 1;
};

} // namespace nullassisted
