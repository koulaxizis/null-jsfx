/*
 * NULL JSFX - Loop Mix (VST3/CLAP) metadata
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#ifndef DISTRHO_PLUGIN_INFO_H_INCLUDED
#define DISTRHO_PLUGIN_INFO_H_INCLUDED

#define DISTRHO_PLUGIN_BRAND   "NULL JSFX"
#define DISTRHO_PLUGIN_NAME    "Loop Mix"
#define DISTRHO_PLUGIN_URI     "https://nulljsfx.tech/plugins/loop_mix"
#define DISTRHO_PLUGIN_CLAP_ID "tech.nulljsfx.loop_mix"

#define DISTRHO_PLUGIN_BRAND_ID  NulJ
#define DISTRHO_PLUGIN_UNIQUE_ID NLmx

#ifdef NULL_NO_UI
#define DISTRHO_PLUGIN_HAS_UI        0
#else
#define DISTRHO_PLUGIN_HAS_UI        1
#endif
#define DISTRHO_PLUGIN_IS_RT_SAFE    1
#define DISTRHO_PLUGIN_IS_SYNTH      0
#define DISTRHO_PLUGIN_NUM_INPUTS    2
#define DISTRHO_PLUGIN_NUM_OUTPUTS   2
#define DISTRHO_PLUGIN_WANT_MIDI_INPUT 1
// every MIDI message received goes out again, like the JSFX's midisend
#define DISTRHO_PLUGIN_WANT_MIDI_OUTPUT 1
#define DISTRHO_PLUGIN_WANT_TIMEPOS  1
#define DISTRHO_PLUGIN_WANT_LATENCY  0
#define DISTRHO_PLUGIN_WANT_STATE    1 // "loop_a".."loop_d": the loop files (paths)
#define DISTRHO_PLUGIN_WANT_DIRECT_ACCESS 1
#define DISTRHO_UI_USE_NANOVG        1
#define DISTRHO_UI_USER_RESIZABLE    1
#define DISTRHO_UI_DEFAULT_WIDTH     560
#define DISTRHO_UI_DEFAULT_HEIGHT    410
// a lane's label opens DPF's own file browser (requestStateFile) to pick any WAV/FLAC file;
// the browser needs DGL_USE_FILE_BROWSER, which the DGL library (and so the UI, VST3 and CLAP
// targets) carries; the DSP-only target does not link DGL and needs no browser.
#ifdef DGL_USE_FILE_BROWSER
#define DISTRHO_UI_FILE_BROWSER      1
#endif

#define DISTRHO_PLUGIN_LV2_CATEGORY    "lv2:UtilityPlugin"
#define DISTRHO_PLUGIN_VST3_CATEGORIES "Fx|Tools|Stereo"
#define DISTRHO_PLUGIN_CLAP_FEATURES   "audio-effect", "glitch", "stereo"

#endif // DISTRHO_PLUGIN_INFO_H_INCLUDED
