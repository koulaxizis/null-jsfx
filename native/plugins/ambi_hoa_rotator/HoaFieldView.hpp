/*
 * NULL JSFX - the field view of the HOA plugins (Ambi HOA Rotator, Ambi HOA Decoder): the last
 * 512 samples of 16 channels, which the audio thread writes and the interface reads, and the
 * energy of the field at 48 directions around the head from above and 48 in the vertical plane
 * front to back, as fv_energy() in their GFX
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <atomic>
#include <cmath>
#include <cstdint>

namespace nullfv {

// the ring the audio thread fills (relaxed: a picture, not a measurement)
struct Ring {
    std::atomic<float> s[512 * 16] {};
    std::atomic<uint32_t> pos { 0 };

    void write(const double* x)
    {
        const uint32_t p = pos.load(std::memory_order_relaxed);
        for (int c = 0; c < 16; ++c)
            s[p * 16 + uint32_t(c)].store(float(x[c]), std::memory_order_relaxed);
        pos.store((p + 1) & 511, std::memory_order_relaxed);
    }
};

// the 16 SN3D harmonics (ACN order) of the unit vector x y z
inline void sh(double x, double y, double z, double* d)
{
    d[0] = 1; d[1] = y; d[2] = z; d[3] = x;
    d[4] = std::sqrt(3.0) * x * y; d[5] = std::sqrt(3.0) * y * z; d[6] = 0.5 * (3 * z * z - 1);
    d[7] = std::sqrt(3.0) * x * z; d[8] = std::sqrt(3.0) / 2 * (x * x - y * y);
    d[9] = std::sqrt(5.0 / 8) * y * (3 * x * x - y * y); d[10] = std::sqrt(15.0) * x * y * z;
    d[11] = std::sqrt(3.0 / 8) * y * (5 * z * z - 1); d[12] = 0.5 * z * (5 * z * z - 3);
    d[13] = std::sqrt(3.0 / 8) * x * (5 * z * z - 1); d[14] = std::sqrt(15.0) / 2 * z * (x * x - y * y);
    d[15] = std::sqrt(5.0 / 8) * x * (x * x - 3 * y * y);
}

// the energy at the 96 directions into fe (0-47 from above, 48-95 the side), nc channels;
// returns the loudest
inline double energy(const Ring& r, int nc, double* fe)
{
    const uint32_t p = r.pos.load(std::memory_order_relaxed);
    double y[16], mx = 0;
    for (int d = 0; d < 96; ++d)
    {
        const double t = (d % 48) * 2 * M_PI / 48;
        if (d < 48)
            sh(std::cos(t), -std::sin(t), 0, y);
        else
            sh(std::cos(t), 0, std::sin(t), y);
        double e = 0;
        for (uint32_t s = 0; s < 128; ++s)
        {
            const uint32_t k = ((p - 1 - s * 4) & 511) * 16;
            double b = 0;
            for (int j = 0; j < nc; ++j)
                b += y[j] * double(r.s[k + uint32_t(j)].load(std::memory_order_relaxed));
            e += b * b;
        }
        fe[d] = e;
        mx = std::fmax(mx, e);
    }
    return mx;
}

} // namespace nullfv
