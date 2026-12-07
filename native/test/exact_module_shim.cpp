/*
 * NULL JSFX - the Rack's modules in double precision, for native/test/exact.cpp (module:<id>)
 * SPDX-License-Identifier: MIT
 *
 * Built with exact_pre.hpp included first (`float` means double) together with every module
 * (generated NullModules.hpp), so a module runs in double from input to output. It is driven as
 * compare.cpp's module test drives it: values first (as the host's float), then the sample rate,
 * no transport.
 */

#include "NullModules.hpp"

#include <cstring>

extern "C" {

__attribute__((visibility("default"))) void* nxm_new(const char* id)
{
    for (uint32_t i = 0; i < nullrack::kNumModules; ++i)
        if (!std::strcmp(id, nullrack::kModules[i]->id))
            return nullrack::kModules[i]->create();
    return nullptr;
}
__attribute__((visibility("default"))) uint32_t nxm_values(const char* id)
{
    for (uint32_t i = 0; i < nullrack::kNumModules; ++i)
        if (!std::strcmp(id, nullrack::kModules[i]->id))
            return nullrack::kModules[i]->numSliders;
    return 0;
}
__attribute__((visibility("default"))) void nxm_free(void* m) { delete static_cast<nulljsfx::Module*>(m); }
__attribute__((visibility("default"))) void nxm_set(void* m, uint32_t i, double v) { static_cast<nulljsfx::Module*>(m)->setValue(i, v); }
__attribute__((visibility("default"))) void nxm_rate(void* m, double sr) { static_cast<nulljsfx::Module*>(m)->setSampleRate(sr); }
__attribute__((visibility("default"))) void nxm_process(void* m, const double* inL, const double* inR, double* outL, double* outR, uint32_t n)
{
    const nulljsfx::ModuleTime time;
    static_cast<nulljsfx::Module*>(m)->process(inL, inR, outL, outR, n, time);
}

}
