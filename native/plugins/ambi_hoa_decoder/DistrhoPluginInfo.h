/*
 * NULL JSFX - Ambi HOA Decoder (VST3/CLAP) metadata
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 */

#ifndef DISTRHO_PLUGIN_INFO_H_INCLUDED
#define DISTRHO_PLUGIN_INFO_H_INCLUDED

#define DISTRHO_PLUGIN_BRAND   "NULL JSFX"
#define DISTRHO_PLUGIN_NAME    "Ambi HOA Decoder"
#define DISTRHO_PLUGIN_URI     "https://nulljsfx.tech/plugins/ambi_hoa_decoder"
#define DISTRHO_PLUGIN_CLAP_ID "tech.nulljsfx.ambi_hoa_decoder"

// VST3 class id is derived by DPF from these two 4-char codes (+ plugin name).
#define DISTRHO_PLUGIN_BRAND_ID  NulJ
#define DISTRHO_PLUGIN_UNIQUE_ID NH3D

#ifdef NULL_NO_UI
#define DISTRHO_PLUGIN_HAS_UI        0
#else
#define DISTRHO_PLUGIN_HAS_UI        1
#endif
#define DISTRHO_PLUGIN_IS_RT_SAFE    1
#define DISTRHO_PLUGIN_NUM_INPUTS    16
#define DISTRHO_PLUGIN_NUM_OUTPUTS   16
#define DISTRHO_PLUGIN_WANT_LATENCY  0
#define DISTRHO_PLUGIN_WANT_STATE    0
#define DISTRHO_PLUGIN_WANT_DIRECT_ACCESS 1
#define DISTRHO_PLUGIN_WANT_TIMEPOS  0
#define DISTRHO_UI_USE_NANOVG        1
#define DISTRHO_UI_USER_RESIZABLE    1
#define DISTRHO_UI_DEFAULT_WIDTH     640
#define DISTRHO_UI_DEFAULT_HEIGHT    414

#define DISTRHO_PLUGIN_LV2_CATEGORY    "lv2:SpatialPlugin"
#define DISTRHO_PLUGIN_VST3_CATEGORIES "Fx|Spatial|Ambisonics"
#define DISTRHO_PLUGIN_CLAP_FEATURES   "audio-effect", "ambisonic", "surround", "mixing"

#endif // DISTRHO_PLUGIN_INFO_H_INCLUDED
