// NULL JSFX - force-included first by native/test/exact.sh when it builds a plugin in double
// (exact_shim.cpp): every system header a plugin or DPF's core may use comes in here, before
// `float` becomes double, so only our code and DPF's sees the change.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <cfloat>
#include <chrono>
#include <climits>
#include <cmath>
#include <complex>
#include <condition_variable>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <deque>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <numeric>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>
#include <fenv.h>
#include <math.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/time.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
#include <dlfcn.h>
#if defined(__x86_64__) || defined(__i386__)
#include <immintrin.h>
#endif
// Sampler's FLAC reader (and the plugins that share it) keeps float as float
#ifdef NX_DRFLAC
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_OGG
#define DRFLAC_API static
#define DRFLAC_PRIVATE static
#include "../sampler/dr_flac.h"
// the reader's buffer is double here
static inline drflac_uint64 drflac_read_pcm_frames_f32(drflac* f, drflac_uint64 n, double* out)
{
    std::vector<float> tmp(size_t(n) * f->channels);
    const drflac_uint64 got = drflac_read_pcm_frames_f32(f, n, tmp.data());
    for (size_t i = 0; i < size_t(got) * f->channels; ++i)
        out[i] = tmp[i];
    return got;
}
#endif
#define float double
