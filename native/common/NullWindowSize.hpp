/*
 * NULL JSFX - the plugin window's size, kept by the plugin instance (issue #427)
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * DPF deletes the interface when the host closes the plugin window and builds a new one, at the
 * default size, when it opens again, so a window the user had made bigger came back small. The
 * plugin instance outlives its interface, so it keeps the last size here and NullUI starts the
 * next interface at it. Every NULL plugin class (NullPluginBase, the Rack's RackPluginBase)
 * derives from NullPluginWindow, and NullUI reads it through getPluginInstancePointer()
 * (DISTRHO_PLUGIN_WANT_DIRECT_ACCESS).
 *
 * The size is a factor of the default size (design size times the display scale), so it means
 * the same on a screen with another scale. It is touched only on the interface's thread, never
 * by the audio code, and it is not part of the plugin state: it lasts as long as the instance
 * (until the project is closed), and a saved project keeps no window size.
 */

#pragma once

#include "DistrhoPlugin.hpp"

START_NAMESPACE_DISTRHO

class NullPluginWindow : public Plugin
{
public:
    NullPluginWindow(uint32_t parameters, uint32_t programs, uint32_t states)
        : Plugin(parameters, programs, states) {}

    // the last window size over the default size, width and height; 0 = never resized
    double uiZoomW = 0.0;
    double uiZoomH = 0.0;
};

END_NAMESPACE_DISTRHO
