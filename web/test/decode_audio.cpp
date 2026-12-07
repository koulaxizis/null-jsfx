// Decodes a WAV or FLAC file as the JSFX engine's file_riff + file_mem read it, for the null
// test's files of filename:N lines (Drum Kit's kits). It uses the native plugins' reader
// (native/plugins/sampler/SamplerRead.hpp: dr_wav/dr_flac's conversions, which the native
// comparison tests hold to the JSFX engine's values).
// Usage: decode_audio <file> <out.f32>   prints "<channels> <rate> <values>", writes the values
// (interleaved, 32-bit float, little-endian)
#include "../../native/plugins/sampler/SamplerRead.hpp"

#include <cstdio>

int main(int argc, char **argv)
{
    if (argc < 3) {
        std::fprintf(stderr, "usage: decode_audio <file> <out.f32>\n");
        return 2;
    }
    nullsmp::SampleFile f;
    if (!nullsmp::readSample(argv[1], f, size_t(1) << 31)) {
        std::printf("0 0 0\n");
        return 1;
    }
    FILE *o = std::fopen(argv[2], "wb");
    if (!o) return 3;
    std::fwrite(f.data.data(), sizeof(float), f.data.size(), o);
    std::fclose(o);
    std::printf("%d %.17g %zu\n", f.channels, f.sampleRate, f.data.size());
    return 0;
}
