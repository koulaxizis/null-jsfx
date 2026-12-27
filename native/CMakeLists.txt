# NULL JSFX - VST3/CLAP builds of the plugins (DPF)
# SPDX-License-Identifier: MIT
#
# Every folder in plugins/ is one plugin: DistrhoPluginInfo.h, Plugin.cpp, UI.cpp and any
# headers it needs. It builds as null_jsfx_<folder>.vst3/.clap. -DNULL_PLUGINS="tilt;louder"
# limits the build to some plugins.

cmake_minimum_required(VERSION 3.15...3.31)

# Universal macOS binaries unless the caller chose otherwise (must precede project()).
if(APPLE AND NOT DEFINED CMAKE_OSX_ARCHITECTURES)
  set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS architectures")
endif()
if(APPLE AND NOT DEFINED CMAKE_OSX_DEPLOYMENT_TARGET)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "macOS deployment target")
endif()

project(null_jsfx_native VERSION 4.8.0 LANGUAGES C CXX)

# getVersion() of every plugin reports this version (common/NullPlugin.hpp, plugins/rack/Plugin.cpp)
add_compile_definitions(NULL_JSFX_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
                        NULL_JSFX_VERSION_MINOR=${PROJECT_VERSION_MINOR}
                        NULL_JSFX_VERSION_PATCH=${PROJECT_VERSION_PATCH})

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()
# No fused multiply-add: the plugins must round like the JSFX (EEL2 never fuses). Apple Clang
# fuses by default on arm64, which moved e.g. Grit's sample-hold step by one ulp.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
  add_compile_options(-ffp-contract=off)
endif()

option(NULL_UI    "Build the NanoVG GUI (needs X11/OpenGL dev headers on Linux)" ON)
option(NULL_VST3  "Build VST3" ON)
option(NULL_CLAP  "Build CLAP" ON)
# LV2 (appended in 2.7): Linux only, where it is the native format of Ardour, Carla, Qtractor and others
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  option(NULL_LV2 "Build LV2" ON)
else()
  option(NULL_LV2 "Build LV2" OFF)
endif()
# Audio Unit (appended in 3.0.1, Bible B17): macOS only, for Logic, GarageBand and MainStage. Built and
# validated (auval) on the free macOS runner and signed ad hoc like the other macOS builds, so it
# costs nothing; DPF's AU wrapper takes the type, subtype and maker from DistrhoPluginInfo.h.
if(APPLE)
  option(NULL_AU "Build Audio Unit (v2)" ON)
else()
  option(NULL_AU "Build Audio Unit (v2)" OFF)
endif()
option(NULL_JACK  "Build standalones (JACK / native audio), handy for UI screenshots" OFF)
option(NULL_TESTS "Build the JSFX-vs-native comparison tests (needs a built ysfx)" OFF)
set(NULL_PLUGINS "" CACHE STRING "Plugins to build (folder names in plugins/); empty = all")
set(NULL_MODULES "" CACHE STRING "Rack modules to include (file names in plugins/rack/modules/ without .hpp); empty = all")

# ---------------------------------------------------------------------------------------------------------------------
# DPF, pinned. Override with -DFETCHCONTENT_SOURCE_DIR_DPF=/path/to/DPF for offline builds.

set(DPF_GIT_SHA 4238e1c7f0351bbe488d79f0899c540543ac7583) # DPF main, 2025-10-23 "Merge branch 'develop'"

include(FetchContent)

if(MSVC)
  # MSVC ships only OpenGL 1.1 headers; NanoVG needs the GL 2.0 types from Khronos (MIT)
  include_directories(BEFORE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/khronos")
endif()
# Every third_party/dpf/*.patch is applied on top of the pinned commit, in name order (a local --dpf
# checkout needs them applied by hand). The reset (and the clean, for files a patch adds) first
# makes the step idempotent.
#   ambisonic-bus.patch  a VST3 bus of 4 ports in a group with the symbol "ambix_foa" is first-order
#                     Ambisonics in ACN order (kAmbi1stOrderACN), not quadraphonic; 16 ports in a
#                     group "ambix_hoa3" are third order (kAmbi3rdOrderACN); DPF calls initPortGroup()
#                     only for a group id below the number of groups, so a plugin whose only group
#                     is the Ambisonics one gives it the id 0
#   clap-reset.patch  CLAP reset() clears the plugin at once (deactivate + activate, as VST3's
#                     setProcessing does) instead of asking the host for a restart, which REAPER
#                     carried out mid-render and left a latency-long gap of silence
#   null-jsfx.patch   the CLAP wrapper calls clap_host_latency::changed() only inside activate(), as
#                     the CLAP spec requires, no output sample is subnormal (clap-validator), and
#                     run() flushes denormals (FTZ/DAZ) and restores the host's mode afterwards
#   program-state.patch  VST3 state load: the Current Program parameter reports the restored program
#   render-mode.patch  Plugin::isOfflineProcessing(): the host renders offline (VST3 setupProcessing
#                     with kOffline, the CLAP render extension set to OFFLINE)
#   single-sample-blocks.patch  a host block of 1 sample is legal: no DPF assertion message
#   state-load.patch  CLAP/VST3 state load: a string cut by a short stream read is not ended early
#   state-reject.patch  CLAP state load: a state with none of the wrapper's sections is rejected
#   surround-bus.patch  a 12-channel VST3 bus is a 7.1.4 speaker arrangement, a 16-channel one 9.1.6
#                     (Steinberg k91_6_W: the 7.1.4 bed, then Tsl Tsr Lw Rw)
#   time-signature.patch  bar/beat/tick count the time signature's beats in VST3 (a 9/8 bar is 4.5
#                     quarters, not 4) and in CLAP (song_pos_beats is in quarters), as in LV2
#   transport-frame.patch  the frame is the song position: CLAP song_pos_seconds (else song_pos_beats at
#                     the tempo), never steady_time; VST3 always project_time_in_samples; before 0 it is 0
#   vst3-idle-params.patch  VST3 setParamNormalized reaches the plugin without a process() call
#                     (REAPER with its audio engine stopped), as DPF's separate controller already did
#   vst3-pitchbend.patch  VST3 pitch bend from the host's MIDI controller parameter: full up (1.0) is
#                     16383, not 16384 (an MSB of 128, which plugins got as full down)
#   vst3-reaper-take.patch  in REAPER, a take FX's frame is the take's time (project position - item
#                     position + start offset / playrate, through IReaperHostApplication), as REAPER gives
#                     a JSFX (play_position) and a CLAP; REAPER gives a VST3 the project position
#   wrapper-presets.patch  the factory presets in the host's own preset list (DISTRHO_NULL_PRESETS, Bible
#                     B45): VST3 IUnitInfo with one program list and a program-change parameter after
#                     every other parameter (no id moves); CLAP preset-discovery factory and preset-load
file(GLOB _dpf_patches "${CMAKE_CURRENT_SOURCE_DIR}/third_party/dpf/*.patch")
list(SORT _dpf_patches)
set(_dpf_patch_command PATCH_COMMAND git reset -q --hard ${DPF_GIT_SHA} COMMAND git clean -fdq)
foreach(_dpf_patch IN LISTS _dpf_patches)
  list(APPEND _dpf_patch_command COMMAND git apply "${_dpf_patch}")
endforeach()
FetchContent_Declare(dpf
  GIT_REPOSITORY https://github.com/DISTRHO/DPF.git
  GIT_TAG        ${DPF_GIT_SHA}
  GIT_SUBMODULES "dgl/src/pugl-upstream"
  GIT_SHALLOW    FALSE
  GIT_CONFIG     core.autocrlf=false
  ${_dpf_patch_command})
set(DPF_LIBRARIES OFF CACHE BOOL "" FORCE)
set(DPF_EXAMPLES  OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(dpf)

# ---------------------------------------------------------------------------------------------------------------------
# Noto Sans (SIL OFL 1.1, common/fonts/OFL.txt), embedded in every interface so the text looks the same on every OS
# and matches the GFX JSFX, which ask REAPER for "Noto Sans". The embedded copy is common/fonts/embedded: the
# characters the interfaces draw, without hinting (tools/subset_fonts.py, Bible B33), about 130 KB a weight instead of
# 620 KB; tests/font_subset_test.c proves it draws them exactly like the full font. The header is rewritten only when
# its contents change, so a new font reaches an existing build directory without rebuilding everything every time.

set(_fonts_h "${CMAKE_CURRENT_BINARY_DIR}/generated/NullFonts.h")
set(_out "// generated by CMakeLists.txt from common/fonts/embedded (Noto Sans, SIL OFL 1.1)\n#pragma once\n")
foreach(_w Regular Bold)
  set(_ttf "${CMAKE_CURRENT_SOURCE_DIR}/common/fonts/embedded/NotoSans-${_w}.ttf")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_ttf}")
  file(READ "${_ttf}" _hex HEX)
  string(LENGTH "${_hex}" _len)
  math(EXPR _bytes "${_len} / 2")
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _hex "${_hex}")
  string(APPEND _out "static const unsigned char kNotoSans${_w}[${_bytes}] = {${_hex}};\n")
endforeach()
file(WRITE "${_fonts_h}.new" "${_out}")
configure_file("${_fonts_h}.new" "${_fonts_h}" COPYONLY)
include_directories("${CMAKE_CURRENT_BINARY_DIR}/generated")

# ---------------------------------------------------------------------------------------------------------------------
# Plugins

set(_targets)
foreach(_t JACK LV2 VST3 CLAP AU)
  if(NULL_${_t})
    string(TOLOWER ${_t} _lt)
    list(APPEND _targets ${_lt})
  endif()
endforeach()

if(NULL_PLUGINS)
  set(_plugins ${NULL_PLUGINS})
else()
  file(GLOB _dirs LIST_DIRECTORIES true RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}/plugins" "${CMAKE_CURRENT_SOURCE_DIR}/plugins/*")
  set(_plugins)
  foreach(_d ${_dirs})
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/plugins/${_d}/Plugin.cpp")
      list(APPEND _plugins ${_d})
    endif()
  endforeach()
  list(SORT _plugins)
endif()

# The Rack's module list: every plugins/rack/modules/<id>.hpp, in file-name order, as
# generated/NullModules.hpp (kModules[], kNumModules); -DNULL_MODULES="tilt;delay" limits it
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/plugins/rack/modules")
  if(NULL_MODULES)
    set(_mods)
    foreach(_m ${NULL_MODULES})
      list(APPEND _mods "${_m}.hpp")
    endforeach()
  else()
    file(GLOB _mods RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}/plugins/rack/modules" "${CMAKE_CURRENT_SOURCE_DIR}/plugins/rack/modules/*.hpp")
  endif()
  list(SORT _mods)
  set(NULL_RACK_MODULES)
  set(_inc "")
  set(_list "")
  foreach(_m ${_mods})
    string(REGEX REPLACE "\\.hpp$" "" _id "${_m}")
    string(APPEND _inc "#include \"${CMAKE_CURRENT_SOURCE_DIR}/plugins/rack/modules/${_m}\"\n")
    string(APPEND _list "    &nullrack::${_id}::kDesc,\n")
    list(APPEND NULL_RACK_MODULES ${_id})
  endforeach()
  set(_out "// generated by CMakeLists.txt from plugins/rack/modules\n#pragma once\n\n${_inc}\nnamespace nullrack {\n\nstatic const nulljsfx::ModuleDesc* const kModules[] = {\n${_list}};\nstatic constexpr uint32_t kNumModules = sizeof(kModules) / sizeof(kModules[0]);\n\n} // namespace nullrack\n")
  set(_mods_h "${CMAKE_CURRENT_BINARY_DIR}/generated/NullModules.hpp")
  if(EXISTS "${_mods_h}")
    file(READ "${_mods_h}" _old)
  else()
    set(_old "")
  endif()
  if(NOT _old STREQUAL _out)
    file(WRITE "${_mods_h}" "${_out}")
  endif()
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/plugins/rack/modules")
endif()

# Plugins whose Audio Unit is built apart with two inputs (scripts/au_stereo.txt): their VST3/CLAP
# have a reference or sidechain input that auval -strict rejects in DPF's AU, and their AU shipped
# before that input came, so it keeps working without it (NULL_AU_STEREO=1; scripts/build.sh puts
# null_jsfx_<p>_austereo.component in the package as null_jsfx_<p>.component).
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/scripts/au_stereo.txt" _au_lines)
set(_au_stereo)
foreach(_l ${_au_lines})
  string(REGEX REPLACE "[ \t]*#.*" "" _l "${_l}")
  if(_l)
    list(APPEND _au_stereo ${_l})
  endif()
endforeach()

set(NULL_BUILT_PLUGINS "")
foreach(_p ${_plugins})
  set(_dir "${CMAKE_CURRENT_SOURCE_DIR}/plugins/${_p}")
  set(_ui)
  if(NULL_UI AND EXISTS "${_dir}/UI.cpp")
    set(_ui "${_dir}/UI.cpp")
  endif()
  set(_pt ${_targets})
  set(_names null_jsfx_${_p})
  if("au" IN_LIST _pt AND _p IN_LIST _au_stereo)
    list(REMOVE_ITEM _pt au)
    dpf_add_plugin(null_jsfx_${_p}_austereo
      TARGETS au
      UI_TYPE opengl
      FILES_DSP "${_dir}/Plugin.cpp"
      FILES_UI  ${_ui})
    target_compile_definitions(null_jsfx_${_p}_austereo PUBLIC NULL_AU_STEREO=1)
    list(APPEND _names null_jsfx_${_p}_austereo)
  endif()
  # MONOLITHIC: the LV2 is one binary (null_jsfx_<p>.so) holding the DSP and the UI. Every plugin sets
  # DISTRHO_PLUGIN_WANT_DIRECT_ACCESS (the UI reads the Taps of its plugin instance), which makes DPF
  # write the LV2 manifest for a single object (ui:binary = lv2:binary); without MONOLITHIC the DSP
  # binary had no lv2ui_descriptor and Carla and other LV2 hosts showed no interface (issue #297).
  # Only the LV2 build changes; VST3, CLAP, AU and JACK are built the same way with or without it.
  # the factory presets the VST3 and CLAP list to the host (common/NullFactoryPresets.cpp, DPF patch
  # wrapper-presets.patch); the Rack has DPF's own programs (RackPresets.hpp)
  set(_presets)
  if(EXISTS "${_dir}/FactoryPresets.hpp" AND NOT _p STREQUAL "rack")
    set(_presets "${CMAKE_CURRENT_SOURCE_DIR}/common/NullFactoryPresets.cpp")
  endif()
  dpf_add_plugin(null_jsfx_${_p}
    TARGETS ${_pt}
    MONOLITHIC
    UI_TYPE opengl
    FILES_DSP "${_dir}/Plugin.cpp" ${_presets}
    FILES_UI  ${_ui})
  foreach(_n ${_names})
    target_include_directories(${_n} PUBLIC "${_dir}" "${CMAKE_CURRENT_SOURCE_DIR}/common")
    if(NOT _ui)
      target_compile_definitions(${_n} PUBLIC NULL_NO_UI=1)
    endif()
    if(_presets)
      target_compile_definitions(${_n} PUBLIC DISTRHO_NULL_PRESETS=1)
    endif()
  endforeach()
  list(APPEND NULL_BUILT_PLUGINS ${_p})
endforeach()

# ---------------------------------------------------------------------------------------------------------------------
# Tests: each plugin against its JSFX (and the GFX JSFX against the plain one)

if(NULL_TESTS AND NOT WIN32)
  enable_testing()
  add_subdirectory(test)
endif()
