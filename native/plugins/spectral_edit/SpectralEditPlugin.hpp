/*
 * NULL JSFX - Spectral Edit: the plugin base the interface reads (direct access), and the edit
 * list's state text
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "NullPlugin.hpp"
#include "SpectralEditDSP.hpp"
#include "SpectralEditSliders.hpp"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace nullspedit {

// the input the interface draws as a spectrogram: mono samples by the item's sample index
struct SpecTap {
    static constexpr uint32_t kLen = 16384;
    float ring[kLen] = {};
    std::atomic<double> last { 0.0 };    // the item's index after the newest sample
    std::atomic<double> start { 0.0 };   // where tracking last started
    std::atomic<double> rate { 1.0 };
    std::atomic<bool> tracking { false };
};

// state "edits": "a b lo hi g;" per edit, %.17g (seconds of the item, Hz, dB)
inline std::string encodeEdits(const std::vector<Edit>& e)
{
    std::string s;
    char buf[160];
    for (const Edit& x : e)
    {
        std::snprintf(buf, sizeof(buf), "%.17g %.17g %.17g %.17g %.17g;", x.a, x.b, x.lo, x.hi, x.g);
        s += buf;
    }
    return s;
}

inline std::vector<Edit> decodeEdits(const char* s)
{
    std::vector<Edit> out;
    while (s && *s && out.size() < size_t(kMaxEdits))
    {
        double v[5];
        char* end = nullptr;
        int k = 0;
        for (; k < 5; ++k)
        {
            v[k] = std::strtod(s, &end);
            if (end == s)
                break;
            s = end;
        }
        if (k < 5)
            break;
        out.push_back({ v[0], v[1], v[2], v[3], v[4] });
        while (*s == ' ' || *s == ';')
            ++s;
    }
    return out;
}

} // namespace nullspedit

START_NAMESPACE_DISTRHO

class SpectralEditBase : public NullMultiPlugin
{
public:
    SpectralEditBase() : NullMultiPlugin(nullspedit::kSliders, nullspedit::kNumSliders, 1) {}
    nullspedit::SpecTap spec;
};

END_NAMESPACE_DISTRHO
