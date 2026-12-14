/*
 * NULL JSFX - Room Tone: the learnt profile in the saved state (4.3)
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * Off the audio thread only. The "roomtoneprofile" state string (and the Rack module's data):
 * base64 of version 1, three zero bytes, the sample rate (float32), the number of frames learnt
 * (float32) and the summed power left, right and the summed cross spectrum real, imaginary
 * (1025 float32 each), all little-endian: the values room_tone.jsfx's @serialize writes, in the
 * same single precision. "" = nothing learnt. The base64 is the one of
 * native/plugins/noise_reduction/NoiseFile.hpp.
 */

#pragma once

#include "RoomToneDSP.hpp"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace nullrt {

static constexpr size_t kBlobBytes = 4 + 4 + 4 + 4 * 4 * size_t(kNB);

inline std::string encodeBase64(const unsigned char* d, size_t n)
{
    static const char* const t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string s;
    s.reserve((n + 2) / 3 * 4);
    for (size_t i = 0; i < n; i += 3)
    {
        const uint32_t v = uint32_t(d[i]) << 16 | (i + 1 < n ? uint32_t(d[i + 1]) << 8 : 0) | (i + 2 < n ? d[i + 2] : 0);
        s += t[v >> 18 & 63];
        s += t[v >> 12 & 63];
        s += i + 1 < n ? t[v >> 6 & 63] : '=';
        s += i + 2 < n ? t[v & 63] : '=';
    }
    return s;
}

inline bool decodeBase64(const char* s, std::vector<unsigned char>& out)
{
    out.clear();
    uint32_t acc = 0;
    int bits = 0;
    for (; s && *s; ++s)
    {
        const char c = *s;
        int v;
        if (c >= 'A' && c <= 'Z')
            v = c - 'A';
        else if (c >= 'a' && c <= 'z')
            v = c - 'a' + 26;
        else if (c >= '0' && c <= '9')
            v = c - '0' + 52;
        else if (c == '+')
            v = 62;
        else if (c == '/')
            v = 63;
        else if (c == '=' || c == '\n' || c == '\r' || c == ' ')
            continue;
        else
            return false;
        acc = acc << 6 | uint32_t(v);
        bits += 6;
        if (bits >= 8)
        {
            bits -= 8;
            out.push_back(static_cast<unsigned char>(acc >> bits & 0xFF));
        }
    }
    return true;
}

inline void putF32(unsigned char* p, float f)
{
    uint32_t u;
    std::memcpy(&u, &f, 4);
    for (int b = 0; b < 4; ++b)
        p[b] = static_cast<unsigned char>(u >> (8 * b) & 0xFF);
}

inline float getF32(const unsigned char* p)
{
    const uint32_t u = uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
    float f;
    std::memcpy(&f, &u, 4);
    return f;
}

// the state string of a saved profile ("" when nothing is learnt)
inline std::string encodeProfile(const SavedProfile& s)
{
    if (!s.ok)
        return std::string();
    std::vector<unsigned char> b(kBlobBytes);
    b[0] = 1;
    putF32(&b[4], s.sampleRate);
    putF32(&b[8], s.count);
    for (int k = 0; k < 4 * kNB; ++k)
        putF32(&b[12 + 4 * size_t(k)], s.sums[k]);
    return encodeBase64(b.data(), b.size());
}

// false for an empty, unknown or damaged string (then out.ok is false: nothing changes)
inline bool decodeProfile(const char* str, SavedProfile& out)
{
    out = SavedProfile();
    std::vector<unsigned char> b;
    if (!str || !str[0] || !decodeBase64(str, b) || b.size() != kBlobBytes || b[0] != 1)
        return false;
    const float sr = getF32(&b[4]), cnt = getF32(&b[8]);
    if (!(sr > 0.0f) || !std::isfinite(sr) || !(cnt >= 1.0f) || !std::isfinite(cnt))
        return false;
    for (int k = 0; k < 4 * kNB; ++k)
    {
        const float v = getF32(&b[12 + 4 * size_t(k)]);
        if (!std::isfinite(v))
            return false;
        out.sums[k] = v;
    }
    out.sampleRate = sr;
    out.count = cnt;
    out.ok = true;
    return true;
}

} // namespace nullrt
