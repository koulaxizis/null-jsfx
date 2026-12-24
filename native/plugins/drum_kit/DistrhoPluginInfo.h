/*
 * NULL JSFX - Drum Kit (VST3/CLAP) metadata
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#ifndef DISTRHO_PLUGIN_INFO_H_INCLUDED
#define DISTRHO_PLUGIN_INFO_H_INCLUDED

#define DISTRHO_PLUGIN_BRAND   "NULL JSFX"
#define DISTRHO_PLUGIN_NAME    "Drum Kit"
#define DISTRHO_PLUGIN_URI     "https://nulljsfx.tech/plugins/drum_kit"
#define DISTRHO_PLUGIN_CLAP_ID "tech.nulljsfx.drum_kit"

#define DISTRHO_PLUGIN_BRAND_ID  NulJ
#define DISTRHO_PLUGIN_UNIQUE_ID NDKt

#ifdef NULL_NO_UI
#define DISTRHO_PLUGIN_HAS_UI        0
#else
#define DISTRHO_PLUGIN_HAS_UI        1
#endif
#define DISTRHO_PLUGIN_IS_RT_SAFE    1
#define DISTRHO_PLUGIN_IS_SYNTH      1
#define DISTRHO_PLUGIN_NUM_INPUTS    0
// four stereo outputs, like the JSFX pins: main (or the kick with Outputs Groups), snare,
// hats, perc
#define DISTRHO_PLUGIN_NUM_OUTPUTS   8
#define DISTRHO_PLUGIN_WANT_MIDI_INPUT 1
// every MIDI message received goes out again (like the JSFX's midisend), so instruments can be layered
#define DISTRHO_PLUGIN_WANT_MIDI_OUTPUT 1
#define DISTRHO_PLUGIN_WANT_TIMEPOS  0
#define DISTRHO_PLUGIN_WANT_LATENCY  0
// the "kitfile" state: the Kit File's path (4.8)
#define DISTRHO_PLUGIN_WANT_STATE    1
#define DISTRHO_PLUGIN_WANT_DIRECT_ACCESS 1
#define DISTRHO_UI_USE_NANOVG        1
#define DISTRHO_UI_USER_RESIZABLE    1
#define DISTRHO_UI_DEFAULT_WIDTH     640
#define DISTRHO_UI_DEFAULT_HEIGHT    420
// the status line opens DPF's own file browser (requestStateFile) to pick a Kit File, with Use
// Kit File On; only where the DGL library carries it (as Sample Keys' Set File)
#ifdef DGL_USE_FILE_BROWSER
#define DISTRHO_UI_FILE_BROWSER      1
#endif

#define DISTRHO_PLUGIN_LV2_CATEGORY    "lv2:InstrumentPlugin"
#define DISTRHO_PLUGIN_VST3_CATEGORIES "Instrument|Drum|Stereo"
#define DISTRHO_PLUGIN_CLAP_FEATURES   "instrument", "drum-machine", "sampler", "stereo"

#endif // DISTRHO_PLUGIN_INFO_H_INCLUDED
