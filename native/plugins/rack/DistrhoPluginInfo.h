/*
 * NULL JSFX - Rack (VST3/CLAP) metadata
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#ifndef DISTRHO_PLUGIN_INFO_H_INCLUDED
#define DISTRHO_PLUGIN_INFO_H_INCLUDED

#define DISTRHO_PLUGIN_BRAND   "NULL JSFX"
#define DISTRHO_PLUGIN_NAME    "Rack"
#define DISTRHO_PLUGIN_URI     "https://nulljsfx.tech/plugins/rack"
#define DISTRHO_PLUGIN_CLAP_ID "tech.nulljsfx.rack"

// VST3 class id is derived by DPF from these two 4-char codes (+ plugin name).
#define DISTRHO_PLUGIN_BRAND_ID  NulJ
#define DISTRHO_PLUGIN_UNIQUE_ID NRck

#ifdef NULL_NO_UI
#define DISTRHO_PLUGIN_HAS_UI        0
#else
#define DISTRHO_PLUGIN_HAS_UI        1
#endif
#define DISTRHO_PLUGIN_IS_RT_SAFE    1
#ifdef NULL_AU_STEREO // the Audio Unit keeps two inputs (scripts/au_stereo.txt): no REF there
#define DISTRHO_PLUGIN_NUM_INPUTS    2
#else
#define DISTRHO_PLUGIN_NUM_INPUTS    4 // 2026-12-08: + Reference Left/Right, a sidechain
#endif
#define DISTRHO_PLUGIN_NUM_OUTPUTS   2
#define DISTRHO_PLUGIN_WANT_LATENCY  1
#define DISTRHO_PLUGIN_WANT_PROGRAMS 1
#define DISTRHO_PLUGIN_WANT_STATE    1
#define DISTRHO_PLUGIN_WANT_FULL_STATE 1
#define DISTRHO_PLUGIN_WANT_DIRECT_ACCESS 1
#define DISTRHO_PLUGIN_WANT_TIMEPOS  1
// 4.0: a MIDI input for the MIDI modulation sources. The Audio Unit stays an effect (aufx), the
// type 3.x shipped, so no Logic project loses it (R3); AU hosts that send no MIDI to effects
// simply leave the MIDI sources at rest.
#define DISTRHO_PLUGIN_WANT_MIDI_INPUT 1
#define DISTRHO_PLUGIN_AU_TYPE aufx
#define DISTRHO_UI_USE_NANOVG        1
#define DISTRHO_UI_USER_RESIZABLE    1
#define DISTRHO_UI_DEFAULT_WIDTH     960
#define DISTRHO_UI_DEFAULT_HEIGHT    680

#define DISTRHO_PLUGIN_LV2_CATEGORY    "lv2:UtilityPlugin"
#define DISTRHO_PLUGIN_VST3_CATEGORIES "Fx|Tools"
#define DISTRHO_PLUGIN_CLAP_FEATURES   "audio-effect", "utility", "stereo"

#endif // DISTRHO_PLUGIN_INFO_H_INCLUDED
