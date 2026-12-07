/*
 * NULL JSFX - one native plugin in double precision, for native/test/exact.cpp
 * SPDX-License-Identifier: MIT
 *
 * Built with -Dfloat=double together with the plugin's Plugin.cpp and DPF's plugin core (no
 * wrapper), so the plugin's DSP runs in double from input to output, like the JSFX in ysfx. The
 * host's parameter values still come as floats (exact.cpp rounds them before they get here), so
 * a plugin that hands the host's float to its DSP shows up, and so does any difference in the
 * order of operations. Exported with C names, since the whole file sees `float` as double.
 */

#include "src/DistrhoPlugin.cpp"
#define DISTRHO_IS_STANDALONE 0
#include "src/DistrhoUtils.cpp"
#include "src/DistrhoPluginInternal.hpp"

#include <cstdint>
#include <vector>

struct NxMidi { uint32_t frame; uint8_t size, d0, d1, d2; };

START_NAMESPACE_DISTRHO

struct NxHost {
    std::vector<NxMidi> sent;
    PluginExporter* exp = nullptr;
};

static bool nxWriteMidi(void* ptr, const MidiEvent& ev)
{
    auto* h = static_cast<NxHost*>(ptr);
    const uint8_t* d = ev.size > MidiEvent::kDataSize ? ev.dataExt : ev.data;
    h->sent.push_back({ ev.frame, uint8_t(ev.size), d[0], uint8_t(ev.size > 1 ? d[1] : 0), uint8_t(ev.size > 2 ? d[2] : 0) });
    return true;
}
static bool nxRequest(void*, uint32_t, float) { return false; }
static bool nxUpdateState(void*, const char*, const char*) { return true; }

END_NAMESPACE_DISTRHO

using namespace DISTRHO;

extern "C" {

__attribute__((visibility("default"))) void* nx_new(double sr, uint32_t block)
{
    d_nextBufferSize = block;
    d_nextSampleRate = sr;
    d_nextCanRequestParameterValueChanges = false;
    auto* h = new NxHost();
    h->exp = new PluginExporter(h, nxWriteMidi, nxRequest, nxUpdateState);
    d_nextBufferSize = 0;
    d_nextSampleRate = 0.0;
    h->exp->setSampleRate(sr, true);
    h->exp->setBufferSize(block, true);
    return h;
}

__attribute__((visibility("default"))) void nx_free(void* p)
{
    auto* h = static_cast<NxHost*>(p);
    h->exp->deactivateIfNeeded();
    delete h->exp;
    delete h;
}

__attribute__((visibility("default"))) uint32_t nx_params(void* p) { return static_cast<NxHost*>(p)->exp->getParameterCount(); }
__attribute__((visibility("default"))) uint32_t nx_ins(void*) { return DISTRHO_PLUGIN_NUM_INPUTS; }
__attribute__((visibility("default"))) uint32_t nx_outs(void*) { return DISTRHO_PLUGIN_NUM_OUTPUTS; }

// the value as the host's float holds it (exact.cpp rounded it to float already)
__attribute__((visibility("default"))) void nx_set(void* p, uint32_t i, double v)
{
    static_cast<NxHost*>(p)->exp->setParameterValue(i, v);
}

// instruments: a playing transport at 120 bpm in 4/4, converted the way DPF's CLAP wrapper does
__attribute__((visibility("default"))) void nx_transport(void* p, uint64_t frame, double sr, int playing)
{
#if DISTRHO_PLUGIN_WANT_TIMEPOS
    TimePosition tp;
    tp.playing = playing != 0;
    tp.frame = frame;
    tp.bbt.beatsPerMinute = 120.0;
    tp.bbt.ticksPerBeat = 1920.0;
    if (playing) {
        const int64_t clapPos = (int64_t)std::llround(frame / sr * 2.0 * double(1ll << 31));
        const int64_t beats = clapPos >> 31;
        const double rest = double(clapPos & 0x7fffffff) / double(1ll << 31);
        tp.bbt.bar = int32_t(beats) / 4 + 1;
        tp.bbt.beat = int32_t(beats % 4) + 1;
        tp.bbt.tick = rest * tp.bbt.ticksPerBeat;
        tp.bbt.valid = true;
    } else {
        tp.bbt.valid = false;
        tp.bbt.bar = 1;
        tp.bbt.beat = 1;
        tp.bbt.tick = 0.0;
    }
    tp.bbt.beatsPerBar = 4;
    tp.bbt.beatType = 4;
    tp.bbt.barStartTick = tp.bbt.ticksPerBeat * tp.bbt.beatsPerBar * (tp.bbt.bar - 1);
    static_cast<NxHost*>(p)->exp->setTimePosition(tp);
#else
    (void)p; (void)frame; (void)sr; (void)playing;
#endif
}

// one block; MIDI in (frame within the block), MIDI out appended to *sent (frame within the block)
__attribute__((visibility("default"))) uint32_t nx_run(void* p, const double** ins, double** outs, uint32_t frames,
                                                       const NxMidi* midi, uint32_t nmidi, NxMidi* sent, uint32_t maxSent)
{
    auto* h = static_cast<NxHost*>(p);
    h->sent.clear();
#if DISTRHO_PLUGIN_WANT_MIDI_INPUT
    std::vector<MidiEvent> ev(nmidi);
    for (uint32_t k = 0; k < nmidi; ++k) {
        ev[k].frame = midi[k].frame;
        ev[k].size = midi[k].size;
        ev[k].data[0] = midi[k].d0;
        ev[k].data[1] = midi[k].d1;
        ev[k].data[2] = midi[k].d2;
        ev[k].data[3] = 0;
        ev[k].dataExt = nullptr;
    }
    h->exp->run(ins, outs, frames, ev.data(), nmidi);
#else
    (void)midi; (void)nmidi;
    h->exp->run(ins, outs, frames);
#endif
    uint32_t n = 0;
    for (; n < h->sent.size() && n < maxSent; ++n)
        sent[n] = h->sent[n];
    return n;
}

}
