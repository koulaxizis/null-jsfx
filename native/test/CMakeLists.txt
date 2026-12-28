# JSFX-vs-native comparison tests (Linux/macOS; uses dlopen + ysfx). Build ysfx first,
# e.g. with tests/run.sh at the repo root.
#
# Per plugin: compare_<name> runs DATA/Effects/null_jsfx/<name>.jsfx against the CLAP build,
# presets_<name> does the same with each factory preset (<name>.jsfx.rpl), gfx_<name> runs it
# against DATA/Effects/null_jsfx/gfx/<name>_gfx.jsfx, state_<name> checks its state round trip
# (state_test.cpp, needs no ysfx), reset_<name> that reset() clears it at once (reset_test.cpp, needs
# no ysfx), instreset_<name> that an instrument plays after notes, a Stop and reset() like a fresh
# instance (instrument_reset_test.cpp, 2026-12-22), midi_hang_test that Euclid and Beat Gen end a
# note sounding at a reset (midi_hang_test.cpp, 2026-12-22), vst3params_<name> its parameters set while the host calls no process()
# (vst3_param_test.cpp, needs no ysfx), vst3bend_<name> its pitch bend at full up and elsewhere
# (vst3_param_test.cpp --pitchbend, 2026-12-21), presetlist_<name> its factory presets in the host's own
# list (preset_list_test.cpp, 2026-12-27). A plugin that follows the host's beat position
# also gets tsig98_<name> and tsig78_<name> (the CLAP against the JSFX in 9/8 and 7/8), tsigmap_<name>
# (the same through 2/4, 3/8, 5/16 and 3/4 in one render, 2026-12-19), clapfloor_<name> and
# clapceil_<name> (4/4 with the CLAP's fixed-point position cut down or up, 2026-12-22) and
# vst3tsig_<name> (the VST3 in 9/8, 7/8, 6/8, 5/8 and 2/2 against itself in 4/4). vst3take_spectral_edit
# checks the VST3 as a REAPER take FX against itself at the take's time (2026-12-20). A plugin can pass
# extra arguments (e.g. --tol 1e-4) in plugins/<name>/compare_args.txt.

set(YSFX_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/.build/ysfx" CACHE PATH "ysfx source tree with build/libysfx.a")
set(_jsfx_dir "${CMAKE_CURRENT_SOURCE_DIR}/../../DATA/Effects/null_jsfx")

add_executable(compare compare.cpp)
target_include_directories(compare PRIVATE "${YSFX_ROOT}/include" "${dpf_SOURCE_DIR}/distrho/src")
target_link_libraries(compare PRIVATE "${YSFX_ROOT}/build/libysfx.a" ${CMAKE_DL_LIBS} pthread)
if(APPLE)
  # ysfx is built for the host arch only; the plugins themselves stay universal.
  set_target_properties(compare PROPERTIES OSX_ARCHITECTURES "${CMAKE_HOST_SYSTEM_PROCESSOR}")
endif()

# state_test: state_<name> saves random parameter values and loads them back through streams that
# move a few bytes per call (like clap-validator's state-reproducibility-buffered)
add_executable(state_test state_test.cpp)
target_include_directories(state_test PRIVATE "${dpf_SOURCE_DIR}/distrho/src")
target_link_libraries(state_test PRIVATE ${CMAKE_DL_LIBS})
if(APPLE)
  set_target_properties(state_test PROPERTIES OSX_ARCHITECTURES "${CMAKE_HOST_SYSTEM_PROCESSOR}")
endif()

# reset_test: reset_<name> calls clap_plugin::reset() between two blocks and checks that the plugin
# clears itself at once, with no restart request (DPF patch clap-reset.patch); reset_set_<name> the
# same with every parameter at 37% of its range (Riser kept its state through a reset, 2026-12-22);
# late_<name> hands those values after activation, before the first block, and checks that the
# plugin starts at them as if they were set before (Tilt's CLAP glided to them, 2026-12-22)
add_executable(reset_test reset_test.cpp)
target_include_directories(reset_test PRIVATE "${dpf_SOURCE_DIR}/distrho/src")
target_link_libraries(reset_test PRIVATE ${CMAKE_DL_LIBS})
if(APPLE)
  set_target_properties(reset_test PROPERTIES OSX_ARCHITECTURES "${CMAKE_HOST_SYSTEM_PROCESSOR}")
endif()

# instrument_reset_test: instreset_<name> plays notes with a playing transport, stops, calls reset()
# and checks that the instrument then plays like a fresh instance (REAPER resets the CLAP at every
# Play and render, Bible B43); an effect is skipped
add_executable(instrument_reset_test instrument_reset_test.cpp)
target_include_directories(instrument_reset_test PRIVATE "${dpf_SOURCE_DIR}/distrho/src")
target_link_libraries(instrument_reset_test PRIVATE ${CMAKE_DL_LIBS})
if(APPLE)
  set_target_properties(instrument_reset_test PROPERTIES OSX_ARCHITECTURES "${CMAKE_HOST_SYSTEM_PROCESSOR}")
endif()

# vst3_param_test: vst3params_<name> sets every parameter through the VST3 edit controller while
# process() is never called (REAPER with its audio engine stopped) and checks that the plugin, its
# saved state and the next block all have the new values (DPF patch vst3-idle-params.patch)
add_executable(vst3_param_test vst3_param_test.cpp)
target_include_directories(vst3_param_test PRIVATE "${dpf_SOURCE_DIR}/distrho/src")
target_link_libraries(vst3_param_test PRIVATE ${CMAKE_DL_LIBS})
if(APPLE)
  set_target_properties(vst3_param_test PROPERTIES OSX_ARCHITECTURES "${CMAKE_HOST_SYSTEM_PROCESSOR}")
endif()
# preset_list_test: presetlist_<name> checks the factory presets the host lists (DPF patch
# wrapper-presets.patch, 2026-12-27): CLAP preset discovery and preset-load, VST3 IUnitInfo and a
# program-change parameter after every other one (no id moves), the same values in both formats
add_executable(preset_list_test preset_list_test.cpp)
target_include_directories(preset_list_test PRIVATE "${dpf_SOURCE_DIR}/distrho/src")
target_link_libraries(preset_list_test PRIVATE ${CMAKE_DL_LIBS})
if(APPLE)
  set_target_properties(preset_list_test PROPERTIES OSX_ARCHITECTURES "${CMAKE_HOST_SYSTEM_PROCESSOR}")
endif()
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$")
  set(_vst3_arch x86_64)
else()
  set(_vst3_arch ${CMAKE_SYSTEM_PROCESSOR})
endif()

# params_dump: params_<name> writes what the CLAP stores for its parameters (DPF symbols from its
# own saved state, ranges, options, state keys) to params/<name>.json; param_symbols then checks
# native/param_symbols.json against them (native/scripts/param_symbols.py, --write updates it)
add_executable(params_dump params_dump.cpp)
target_include_directories(params_dump PRIVATE "${dpf_SOURCE_DIR}/distrho/src")
target_link_libraries(params_dump PRIVATE ${CMAKE_DL_LIBS})
if(APPLE)
  set_target_properties(params_dump PROPERTIES OSX_ARCHITECTURES "${CMAKE_HOST_SYSTEM_PROCESSOR}")
endif()
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/params")

# module_compare: compare.cpp with the Rack's modules linked in; module_<id> checks each module
# against its JSFX like compare_<id> checks the plugin
if(NULL_RACK_MODULES)
  add_executable(module_compare compare.cpp)
  target_compile_definitions(module_compare PRIVATE NULL_MODULE_TEST=1)
  target_include_directories(module_compare PRIVATE "${YSFX_ROOT}/include" "${dpf_SOURCE_DIR}/distrho/src"
    "${dpf_SOURCE_DIR}/distrho" "${CMAKE_CURRENT_SOURCE_DIR}/module_info" "${CMAKE_CURRENT_SOURCE_DIR}/../common"
    "${CMAKE_BINARY_DIR}/generated")
  target_link_libraries(module_compare PRIVATE "${YSFX_ROOT}/build/libysfx.a" ${CMAKE_DL_LIBS} pthread)
  if(APPLE)
    set_target_properties(module_compare PROPERTIES OSX_ARCHITECTURES "${CMAKE_HOST_SYSTEM_PROCESSOR}")
  endif()
  foreach(_id ${NULL_RACK_MODULES})
    set(_args)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../plugins/${_id}/compare_args.txt")
      file(READ "${CMAKE_CURRENT_SOURCE_DIR}/../plugins/${_id}/compare_args.txt" _a)
      string(STRIP "${_a}" _a)
      separate_arguments(_args UNIX_COMMAND "${_a}")
    endif()
    add_test(NAME module_${_id} COMMAND module_compare "${_jsfx_dir}/${_id}.jsfx" "module:${_id}" ${_args})
  endforeach()

  # rack_test: the Rack's engine (plugins/rack/RackEngine.hpp) with the same modules: presets,
  # bit-exactness, bands, channels, modulation. A build limited by NULL_MODULES skips the presets
  # whose modules it lacks; a full build fails on them.
  add_executable(rack_test "${CMAKE_CURRENT_SOURCE_DIR}/../plugins/rack/test/rack_test.cpp")
  target_include_directories(rack_test PRIVATE "${dpf_SOURCE_DIR}/distrho/src" "${dpf_SOURCE_DIR}/distrho"
    "${CMAKE_CURRENT_SOURCE_DIR}/module_info" "${CMAKE_CURRENT_SOURCE_DIR}/../common"
    "${CMAKE_CURRENT_SOURCE_DIR}/../plugins/rack" "${CMAKE_BINARY_DIR}/generated")
  target_link_libraries(rack_test PRIVATE pthread)
  if(NOT NULL_MODULES)
    target_compile_definitions(rack_test PRIVATE RACK_FULL_BUILD=1)
  endif()
  if(APPLE)
    set_target_properties(rack_test PROPERTIES OSX_ARCHITECTURES "${CMAKE_HOST_SYSTEM_PROCESSOR}")
  endif()
  add_test(NAME rack_test COMMAND rack_test)
endif()

# midi_hang_test (2026-12-22, B43): Euclid's and Beat Gen's DSP reset while a note sounds (Run
# Always, REAPER resets the plugin at Play) ends that note at once and leaves none open; needs no
# plugin binary
if("euclid" IN_LIST NULL_BUILT_PLUGINS OR "beat_gen" IN_LIST NULL_BUILT_PLUGINS)
  add_executable(midi_hang_test midi_hang_test.cpp)
  if(APPLE)
    set_target_properties(midi_hang_test PROPERTIES OSX_ARCHITECTURES "${CMAKE_HOST_SYSTEM_PROCESSOR}")
  endif()
  add_test(NAME midi_hang_test COMMAND midi_hang_test)
endif()

foreach(_p ${NULL_BUILT_PLUGINS})
  set(_args)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../plugins/${_p}/compare_args.txt")
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/../plugins/${_p}/compare_args.txt" _a)
    string(STRIP "${_a}" _a)
    separate_arguments(_args UNIX_COMMAND "${_a}")
  endif()
  if(APPLE)
    set(_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_${_p}.clap/Contents/MacOS/null_jsfx_${_p}")
  else()
    set(_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_${_p}.clap")
  endif()
  if(TARGET null_jsfx_${_p}-clap AND EXISTS "${_jsfx_dir}/${_p}.jsfx")
    add_test(NAME compare_${_p} COMMAND compare "${_jsfx_dir}/${_p}.jsfx" "${_bin}" ${_args})
    # the factory presets (tools/build_presets.py): every preset sounds the same in the CLAP
    if(EXISTS "${_jsfx_dir}/${_p}.jsfx.rpl")
      add_test(NAME presets_${_p} COMMAND compare "${_jsfx_dir}/${_p}.jsfx" "${_bin}" ${_args} --rpl "${_jsfx_dir}/${_p}.jsfx.rpl")
    endif()
  endif()
  # the saved state comes back exactly, whatever size the host's stream reads and writes are
  if(TARGET null_jsfx_${_p}-clap)
    add_test(NAME state_${_p} COMMAND state_test "${_bin}")
    add_test(NAME reset_${_p} COMMAND reset_test "${_bin}")
    # the same with every parameter at 37% of its range, so plugins silent at their defaults count too
    add_test(NAME reset_set_${_p} COMMAND reset_test "${_bin}" --set)
    # values handed after activation, before the first block, play as if set before it (Tilt glided)
    add_test(NAME late_${_p} COMMAND reset_test "${_bin}" --late)
    add_test(NAME instreset_${_p} COMMAND instrument_reset_test "${_bin}")
    set_tests_properties(instreset_${_p} PROPERTIES SKIP_RETURN_CODE 77)
    add_test(NAME params_${_p} COMMAND params_dump "${_bin}" "${CMAKE_BINARY_DIR}/params/${_p}.json")
    set_tests_properties(params_${_p} PROPERTIES FIXTURES_SETUP param_dumps)
  endif()
  # a parameter the host sets while it calls no process() reaches the plugin and its state
  if(TARGET null_jsfx_${_p}-vst3)
    if(APPLE)
      set(_vst3 "${CMAKE_BINARY_DIR}/bin/null_jsfx_${_p}.vst3/Contents/MacOS/null_jsfx_${_p}")
    else()
      set(_vst3 "${CMAKE_BINARY_DIR}/bin/null_jsfx_${_p}.vst3/Contents/${_vst3_arch}-linux/null_jsfx_${_p}.so")
    endif()
    add_test(NAME vst3params_${_p} COMMAND vst3_param_test "${_vst3}")
    # the factory presets in the host's own list, the same in the CLAP and the VST3 (B45, 2026-12-27);
    # the Rack (DPF's own programs) skips it
    if(TARGET null_jsfx_${_p}-clap)
      add_test(NAME presetlist_${_p} COMMAND preset_list_test "${_bin}" "${_vst3}")
      set_tests_properties(presetlist_${_p} PROPERTIES SKIP_RETURN_CODE 77)
    endif()
    # the pitch bend a host hands over as a normalised parameter reaches the plugin as the right
    # 14-bit value, full up (1.0) included (2026-12-21, DPF patch vst3-pitchbend.patch); a plugin
    # without MIDI input skips it
    add_test(NAME vst3bend_${_p} COMMAND vst3_param_test "${_vst3}" --pitchbend)
    set_tests_properties(vst3bend_${_p} PROPERTIES SKIP_RETURN_CODE 77)
    # a REAPER take FX gets the take's time as its position, as the JSFX and the CLAP do
    # (2026-12-20, DPF patch vst3-reaper-take.patch); Spectral Edit with one edit, so it is audible
    if(_p STREQUAL "spectral_edit")
      add_test(NAME vst3take_${_p} COMMAND vst3_param_test "${_vst3}" --take edits "4.5 5.5 20 20000 -40;")
    endif()
  endif()
  if(EXISTS "${_jsfx_dir}/gfx/${_p}_gfx.jsfx")
    add_test(NAME gfx_${_p} COMMAND compare "${_jsfx_dir}/${_p}.jsfx" "${_jsfx_dir}/gfx/${_p}_gfx.jsfx" --tol 0)
  endif()
  # plugins that follow the host's beat position: in 9/8 and 7/8 the CLAP still sounds like the
  # JSFX (REAPER's beat_position counts eighths there), and the VST3 like itself in 4/4 at the
  # same quarter-note position (2026-12-16, common/NullBeatClock.hpp nullQuarterPosition)
  set(_src "${CMAKE_CURRENT_SOURCE_DIR}/../plugins/${_p}/Plugin.cpp")
  if(EXISTS "${_src}")
    file(READ "${_src}" _code)
    string(FIND "${_code}" "nullQuarterPosition" _beat)
    if(NOT _beat EQUAL -1)
      if(TARGET null_jsfx_${_p}-clap AND EXISTS "${_jsfx_dir}/${_p}.jsfx")
        add_test(NAME tsig98_${_p} COMMAND compare "${_jsfx_dir}/${_p}.jsfx" "${_bin}" ${_args} --play 1 --tsig 9/8)
        add_test(NAME tsig78_${_p} COMMAND compare "${_jsfx_dir}/${_p}.jsfx" "${_bin}" ${_args} --play 1 --tsig 7/8)
        # a project whose signature changes three times (2026-12-19): the JSFX learns the changes
        add_test(NAME tsigmap_${_p} COMMAND compare "${_jsfx_dir}/${_p}.jsfx" "${_bin}" ${_args} --play 1 --tsig-map 2/4:1,3/8:1,5/16:1,3/4)
        # 4/4 playing, the JSFX with the exact double beat position and the CLAP with song_pos_beats
        # cut down or up to its fixed point (2026-12-22, REAPER stable round 1: steps and LFO peaks
        # on grid points fell a sample or a 64-sample tick apart)
        add_test(NAME clapfloor_${_p} COMMAND compare "${_jsfx_dir}/${_p}.jsfx" "${_bin}" ${_args} --play 1 --clap-pos floor)
        add_test(NAME clapceil_${_p} COMMAND compare "${_jsfx_dir}/${_p}.jsfx" "${_bin}" ${_args} --play 1 --clap-pos ceil)
      endif()
      if(TARGET null_jsfx_${_p}-vst3)
        add_test(NAME vst3tsig_${_p} COMMAND vst3_param_test "${_vst3}" --tsig)
      endif()
    endif()
  endif()
endforeach()

# Drum Kit and Sample Keys read their sets from a null_jsfx_kits or null_jsfx_keys folder: the
# JSFX from the Data folder next to Effects (DATA/Data, filled by tools/fetch_sounds.sh), the
# CLAP from REAPER's Data folder or the home folder. The CLAP's tests get a home and config folder
# of their own that point to DATA/Data. Without the sounds (no fetch) both are silent and the
# tests still compare.
set(_sounds_home "${CMAKE_CURRENT_BINARY_DIR}/kits_home")
foreach(_sp drum_kit:kits sample_keys:keys)
  string(REPLACE ":" ";" _sp "${_sp}")
  list(GET _sp 0 _p)
  list(GET _sp 1 _kind)
  if(TARGET null_jsfx_${_p}-clap AND EXISTS "${_jsfx_dir}/${_p}.jsfx")
    get_filename_component(_sets "${_jsfx_dir}/../../Data/null_jsfx_${_kind}" ABSOLUTE)
    file(MAKE_DIRECTORY "${_sounds_home}/REAPER/Data" "${_sounds_home}/Library/Application Support/REAPER/Data")
    foreach(_l "${_sounds_home}/null_jsfx_${_kind}" "${_sounds_home}/REAPER/Data/null_jsfx_${_kind}"
               "${_sounds_home}/Library/Application Support/REAPER/Data/null_jsfx_${_kind}")
      if(NOT EXISTS "${_l}" AND NOT IS_SYMLINK "${_l}")
        file(CREATE_LINK "${_sets}" "${_l}" SYMBOLIC)
      endif()
    endforeach()
    set_tests_properties(compare_${_p} presets_${_p} PROPERTIES
      ENVIRONMENT "HOME=${_sounds_home};XDG_CONFIG_HOME=${_sounds_home}")
    # a kit or instrument change while it renders offline (REAPER, 2026-12-24): the CLAP reads
    # the new set in the block where it changes, as the JSFX does in @slider, instead of falling
    # silent until its loader thread delivers it (NullRenderSpeed.hpp). changes_: the blocks come
    # faster than real time (the changes at 1 s and 2 s); offline_: the host says so (clap.render)
    set(_a)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../plugins/${_p}/compare_args.txt")
      file(READ "${CMAKE_CURRENT_SOURCE_DIR}/../plugins/${_p}/compare_args.txt" _a)
      string(STRIP "${_a}" _a)
      separate_arguments(_a UNIX_COMMAND "${_a}")
    endif()
    if(APPLE)
      set(_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_${_p}.clap/Contents/MacOS/null_jsfx_${_p}")
    else()
      set(_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_${_p}.clap")
    endif()
    add_test(NAME changes_${_p} COMMAND compare "${_jsfx_dir}/${_p}.jsfx" "${_bin}" ${_a} --changes 1)
    add_test(NAME offline_${_p} COMMAND compare "${_jsfx_dir}/${_p}.jsfx" "${_bin}" ${_a} --changes 1 --offline 1)
    set_tests_properties(changes_${_p} offline_${_p} PROPERTIES
      ENVIRONMENT "HOME=${_sounds_home};XDG_CONFIG_HOME=${_sounds_home}")
  endif()
endforeach()

# every dumped plugin must match native/param_symbols.json (symbols, order, ranges, options)
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
  add_test(NAME param_symbols COMMAND Python3::Interpreter
    "${CMAKE_CURRENT_SOURCE_DIR}/../scripts/param_symbols.py" --check "${CMAKE_BINARY_DIR}/params")
  set_tests_properties(param_symbols PROPERTIES FIXTURES_REQUIRED param_dumps)
endif()

# rt_test: realtime-safety checks of the DSP cores (plugins/*/<Name>DSP.hpp, no host): the lazy
# buffer clear of Slicer and Half Speed against a full clear, and Convolution's staged IR build
add_executable(rt_test rt_test.cpp)
target_include_directories(rt_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../common"
  "${CMAKE_CURRENT_SOURCE_DIR}/../plugins/slicer" "${CMAKE_CURRENT_SOURCE_DIR}/../plugins/half_speed"
  "${CMAKE_CURRENT_SOURCE_DIR}/../plugins/convolution")
if(APPLE)
  set_target_properties(rt_test PROPERTIES OSX_ARCHITECTURES "${CMAKE_HOST_SYSTEM_PROCESSOR}")
endif()
add_test(NAME rt_test COMMAND rt_test)

# Convolution builds a new IR step by step while it plays: the same sliders changed mid-render
# (--changes) must give the same output in the JSFX, the GFX JSFX, the CLAP and the Rack module
if(TARGET null_jsfx_convolution-clap)
  if(APPLE)
    set(_conv_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_convolution.clap/Contents/MacOS/null_jsfx_convolution")
  else()
    set(_conv_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_convolution.clap")
  endif()
  add_test(NAME changes_convolution COMMAND compare "${_jsfx_dir}/convolution.jsfx" "${_conv_bin}" --changes 1)
endif()
add_test(NAME changes_gfx_convolution COMMAND compare "${_jsfx_dir}/convolution.jsfx" "${_jsfx_dir}/gfx/convolution_gfx.jsfx" --tol 0 --changes 1)
if(NULL_RACK_MODULES AND "convolution" IN_LIST NULL_RACK_MODULES)
  add_test(NAME changes_module_convolution COMMAND module_compare "${_jsfx_dir}/convolution.jsfx" "module:convolution" --changes 1)
endif()

# Room Tone learns, then fills: Learn On, then Fill gaps, then Constant bed heard alone (Listen
# Fill only), changed mid-render, must give the same output in the JSFX, the GFX JSFX, the CLAP
# and the Rack module
set(_rt_sets "1,-50,0,40,80,0,0;0,-20,-3,10,0,0,0;0,-50,6,200,500,1,1;1,-30,-10,100,200,1,1")
if(TARGET null_jsfx_room_tone-clap)
  if(APPLE)
    set(_rt_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_room_tone.clap/Contents/MacOS/null_jsfx_room_tone")
  else()
    set(_rt_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_room_tone.clap")
  endif()
  add_test(NAME changes_room_tone COMMAND compare "${_jsfx_dir}/room_tone.jsfx" "${_rt_bin}" --changes 1 --sets "${_rt_sets}")
endif()
add_test(NAME changes_gfx_room_tone COMMAND compare "${_jsfx_dir}/room_tone.jsfx" "${_jsfx_dir}/gfx/room_tone_gfx.jsfx" --tol 0 --changes 1 --sets "${_rt_sets}")
if(NULL_RACK_MODULES AND "room_tone" IN_LIST NULL_RACK_MODULES)
  add_test(NAME changes_module_room_tone COMMAND module_compare "${_jsfx_dir}/room_tone.jsfx" "module:room_tone" --changes 1 --sets "${_rt_sets}")
endif()

# 2026-12-19: an instrument (Bass) and a MIDI effect (Strum) hear sliders moved while they play,
# like the effects above: the harness hands a MIDI plugin's CLAP its parameter changes together
# with its MIDI (before, it got the MIDI alone and kept the first setting)
foreach(_p bass strum)
  if(TARGET null_jsfx_${_p}-clap)
    if(APPLE)
      set(_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_${_p}.clap/Contents/MacOS/null_jsfx_${_p}")
    else()
      set(_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_${_p}.clap")
    endif()
    add_test(NAME changes_${_p} COMMAND compare "${_jsfx_dir}/${_p}.jsfx" "${_bin}" --changes 1)
  endif()
endforeach()

# Π14 (B39, 4.7): Percussion's World Groove (Zeibekiko), a Drum Machine pattern (Boom Bap) and
# Bass's World Phrase start their cycle again at each change of time signature, learnt in the
# block that starts after it (qn_org in the JSFX transport block, NullSectionOrigin natively):
# the CLAP and the GFX JSFX against the JSFX over 3/4 -> 9/8 and 2/4 -> 5/8 -> 3/4
if(TARGET null_jsfx_percussion-clap)
  if(APPLE)
    set(_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_percussion.clap/Contents/MacOS/null_jsfx_percussion")
  else()
    set(_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_percussion.clap")
  endif()
  add_test(NAME section_percussion COMMAND compare "${_jsfx_dir}/percussion.jsfx" "${_bin}" --sets "1,0,50,50,0,15,50,0,0,0,50,15,0,0,50,-15,0,0,50,35,0,0,50,25,0,0,50,-35,0,0,50,40,0,0,50,-20,0,0,50,10,0,0,50,-45,0,0,50,45,0,0,50,-30,3,0,0,0,0,0,0,0,0,0,0,0" --play 1 --tsig-map 3/4:1,9/8)
  add_test(NAME section2_percussion COMMAND compare "${_jsfx_dir}/percussion.jsfx" "${_bin}" --sets "1,0,50,50,0,15,50,0,0,0,50,15,0,0,50,-15,0,0,50,35,0,0,50,25,0,0,50,-35,0,0,50,40,0,0,50,-20,0,0,50,10,0,0,50,-45,0,0,50,45,0,0,50,-30,3,0,0,0,0,0,0,0,0,0,0,0" --play 1 --tsig-map 2/4:1,5/8:1,3/4)
endif()
add_test(NAME section_gfx_percussion COMMAND compare "${_jsfx_dir}/percussion.jsfx" "${_jsfx_dir}/gfx/percussion_gfx.jsfx" --tol 0 --sets "1,0,50,50,0,15,50,0,0,0,50,15,0,0,50,-15,0,0,50,35,0,0,50,25,0,0,50,-35,0,0,50,40,0,0,50,-20,0,0,50,10,0,0,50,-45,0,0,50,45,0,0,50,-30,3,0,0,0,0,0,0,0,0,0,0,0" --play 1 --tsig-map 3/4:1,9/8)
if(TARGET null_jsfx_drum_machine-clap)
  if(APPLE)
    set(_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_drum_machine.clap/Contents/MacOS/null_jsfx_drum_machine")
  else()
    set(_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_drum_machine.clap")
  endif()
  add_test(NAME section_drum_machine COMMAND compare "${_jsfx_dir}/drum_machine.jsfx" "${_bin}" --sets "4,50,50,0,0,0,0,0,50,50,0,0,0,50,50,0,0,0,50,50,0,0,0,50,0,-15,0,0,50,30,20,0,0,50,30,20,0,0,50,30,-25,0,0,50,30,25,0,0,50,50,-10,0,0,50,50,10,100,1,0,50,0,0,0,0" --play 1 --tsig-map 3/4:1,9/8)
  add_test(NAME section2_drum_machine COMMAND compare "${_jsfx_dir}/drum_machine.jsfx" "${_bin}" --sets "4,50,50,0,0,0,0,0,50,50,0,0,0,50,50,0,0,0,50,50,0,0,0,50,0,-15,0,0,50,30,20,0,0,50,30,20,0,0,50,30,-25,0,0,50,30,25,0,0,50,50,-10,0,0,50,50,10,100,1,0,50,0,0,0,0" --play 1 --tsig-map 2/4:1,5/8:1,3/4)
endif()
add_test(NAME section_gfx_drum_machine COMMAND compare "${_jsfx_dir}/drum_machine.jsfx" "${_jsfx_dir}/gfx/drum_machine_gfx.jsfx" --tol 0 --sets "4,50,50,0,0,0,0,0,50,50,0,0,0,50,50,0,0,0,50,50,0,0,0,50,0,-15,0,0,50,30,20,0,0,50,30,20,0,0,50,30,-25,0,0,50,30,25,0,0,50,50,-10,0,0,50,50,10,100,1,0,50,0,0,0,0" --play 1 --tsig-map 3/4:1,9/8)
if(TARGET null_jsfx_bass-clap)
  if(APPLE)
    set(_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_bass.clap/Contents/MacOS/null_jsfx_bass")
  else()
    set(_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_bass.clap")
  endif()
  add_test(NAME section_bass COMMAND compare "${_jsfx_dir}/bass.jsfx" "${_bin}" --sets "1,0,0,30,30,10,900,20,40,250,2,400,70,80,0,30,50,0,0,0,0,0,48,3" --play 1 --tsig-map 3/4:1,9/8)
  add_test(NAME section2_bass COMMAND compare "${_jsfx_dir}/bass.jsfx" "${_bin}" --sets "1,0,0,30,30,10,900,20,40,250,2,400,70,80,0,30,50,0,0,0,0,0,48,3" --play 1 --tsig-map 2/4:1,5/8:1,3/4)
endif()
add_test(NAME section_gfx_bass COMMAND compare "${_jsfx_dir}/bass.jsfx" "${_jsfx_dir}/gfx/bass_gfx.jsfx" --tol 0 --sets "1,0,0,30,30,10,900,20,40,250,2,400,70,80,0,30,50,0,0,0,0,0,48,3" --play 1 --tsig-map 3/4:1,9/8)
# 4.8: Glitch FX's Auto Pattern counts its bars from the meter section's start (qn_org)
if(TARGET null_jsfx_glitch_fx-clap)
  if(APPLE)
    set(_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_glitch_fx.clap/Contents/MacOS/null_jsfx_glitch_fx")
  else()
    set(_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_glitch_fx.clap")
  endif()
  add_test(NAME section_glitch_fx COMMAND compare "${_jsfx_dir}/glitch_fx.jsfx" "${_bin}" --sets "4,16,1,80,1,0,0,0,1,300,0,200,0,70,0,1,2,50,1,800,6" --play 1 --tsig-map 3/4:1,9/8)
  add_test(NAME section2_glitch_fx COMMAND compare "${_jsfx_dir}/glitch_fx.jsfx" "${_bin}" --sets "4,16,1,80,1,0,0,0,1,300,0,200,0,70,0,1,2,50,1,800,6" --play 1 --tsig-map 2/4:1,5/8:1,3/4)
endif()
add_test(NAME section_gfx_glitch_fx COMMAND compare "${_jsfx_dir}/glitch_fx.jsfx" "${_jsfx_dir}/gfx/glitch_fx_gfx.jsfx" --tol 0 --sets "4,16,1,80,1,0,0,0,1,300,0,200,0,70,0,1,2,50,1,800,6" --play 1 --tsig-map 3/4:1,9/8)

# 4.3: Spectral Edit acts only while the transport plays, on the edits of its state (the JSFX's
# @serialize, the CLAP's "edits"). compare_args.txt plays the transport, gives both the same two
# edits and adds settings that move the item (anchor sliders), solo an edit and turn Edits Off;
# the GFX JSFX gets the same, and --changes moves the sliders mid-play (a restart of the frames).
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/../plugins/spectral_edit/compare_args.txt" _se_a)
string(STRIP "${_se_a}" _se_a)
separate_arguments(_se_args UNIX_COMMAND "${_se_a}")
if(TARGET null_jsfx_spectral_edit-clap)
  if(APPLE)
    set(_se_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_spectral_edit.clap/Contents/MacOS/null_jsfx_spectral_edit")
  else()
    set(_se_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_spectral_edit.clap")
  endif()
  add_test(NAME changes_spectral_edit COMMAND compare "${_jsfx_dir}/spectral_edit.jsfx" "${_se_bin}" ${_se_args} --changes 1)
  # 2026-12-19: the CLAP's position is the song position (song_pos_seconds, else song_pos_beats at
  # the tempo), never steady_time, which REAPER runs on its own and a host may leave at -1
  # (third_party/dpf/transport-frame.patch). Before the fix no edit applied in REAPER.
  add_test(NAME steady_none_spectral_edit COMMAND compare "${_jsfx_dir}/spectral_edit.jsfx" "${_se_bin}" ${_se_args} --steady -1)
  add_test(NAME beats_timeline_spectral_edit COMMAND compare "${_jsfx_dir}/spectral_edit.jsfx" "${_se_bin}" ${_se_args} --timeline beats)
endif()
add_test(NAME edits_gfx_spectral_edit COMMAND compare "${_jsfx_dir}/spectral_edit.jsfx" "${_jsfx_dir}/gfx/spectral_edit_gfx.jsfx" --tol 0 ${_se_args})
add_test(NAME changes_gfx_spectral_edit COMMAND compare "${_jsfx_dir}/spectral_edit.jsfx" "${_jsfx_dir}/gfx/spectral_edit_gfx.jsfx" --tol 0 ${_se_args} --changes 1)

# NULLState (web/runtime/null-state.js): the state a plugin saved in the web runtime, turned into
# DPF state keys, must make the CLAP sound like the JSFX that loads the same @serialize numbers.
# web/test/state_check.js makes the state (Learn on fixed noise, an edited pattern, edits) and
# runs compare with --jsfx-state and --clap-state. Needs Node.js; skipped without it.
find_program(NULL_NODE node)
if(NULL_NODE)
  foreach(_p noise_reduction room_tone drum_machine spectral_edit sampler riff pattern_morph)
    if(TARGET null_jsfx_${_p}-clap)
      if(APPLE)
        set(_sm_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_${_p}.clap/Contents/MacOS/null_jsfx_${_p}")
      else()
        set(_sm_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_${_p}.clap")
      endif()
      add_test(NAME statemap_${_p} COMMAND "${NULL_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/../../web/test/state_check.js"
        ${_p} $<TARGET_FILE:compare> "${_jsfx_dir}/${_p}.jsfx" "${_sm_bin}")
    endif()
  endforeach()
  # (4.8) Drum Machine's step conditions, ratchets and track speeds, with the settings
  # changing while it plays, and the GFX JSFX with the same state (tolerance 0)
  if(TARGET null_jsfx_drum_machine-clap)
    if(APPLE)
      set(_sm_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_drum_machine.clap/Contents/MacOS/null_jsfx_drum_machine")
    else()
      set(_sm_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_drum_machine.clap")
    endif()
    add_test(NAME statemap_changes_drum_machine COMMAND "${NULL_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/../../web/test/state_check.js"
      drum_machine $<TARGET_FILE:compare> "${_jsfx_dir}/drum_machine.jsfx" "${_sm_bin}" --changes 1)
  endif()
  add_test(NAME statemap_gfx_drum_machine COMMAND "${NULL_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/../../web/test/state_check.js"
    drum_machine $<TARGET_FILE:compare> "${_jsfx_dir}/drum_machine.jsfx" "${_jsfx_dir}/gfx/drum_machine_gfx.jsfx" --tol 0)
  # 2026-12-23: the Sampler's loop is off with Slices on (the JSFX's update() sets sl_n before
  # lp_on). With the sample of the state above and Loop On (10-60 %), Slices moves mid-play
  # (--changes) on its own, as a host sends it (--changed-only): Off -> 4 -> Off. Before the fix
  # the CLAP kept the old loop state until the next change, so its slices looped (and the loop
  # stayed off going back to Off).
  if(TARGET null_jsfx_sampler-clap)
    if(APPLE)
      set(_sm_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_sampler.clap/Contents/MacOS/null_jsfx_sampler")
    else()
      set(_sm_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_sampler.clap")
    endif()
    set(_sl_off "0,1,60,0,0,1,800,100,250,20000,0,0,300,1,10,60,0,0,100,2,0,0,36,0,0,0,50,2")
    set(_sl_4 "0,1,60,0,0,1,800,100,250,20000,0,0,300,1,10,60,0,0,100,2,0,1,36,0,0,0,50,2")
    add_test(NAME slices_loop_sampler COMMAND "${NULL_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/../../web/test/state_check.js"
      sampler $<TARGET_FILE:compare> "${_jsfx_dir}/sampler.jsfx" "${_sm_bin}" --changes 1 --changed-only 1 --sets "${_sl_off};${_sl_4};${_sl_off}")
  endif()
endif()

# 4.2: Noise Reduction learns its profile from a Noise File. The fixed noise files of
# tests/make_noise_wavs.py (a: 44.1 kHz stereo 16-bit, b: 48 kHz mono float, c: 65 s at
# 22.05 kHz) go to the JSFX as slider10 (Data folder --data-root) and to the CLAP as its
# "noisefile" state; the generated settings turn Use Noise File On, and --sets plays the file's
# profile with Learn, Auto and Listen around it. tests/noise_file_test.cpp checks the profiles,
# the saved state and the 60 s cut in more detail.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
  set(_nf_dir "${CMAKE_CURRENT_BINARY_DIR}/noise_files")
  add_test(NAME noise_files_make COMMAND Python3::Interpreter
    "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/make_noise_wavs.py" "${_nf_dir}")
  set_tests_properties(noise_files_make PROPERTIES FIXTURES_SETUP noise_files)
  set(_nf_files a_room_44k_stereo16.wav b_room_48k_mono_f32.wav c_long_22k_mono16.wav)
  # every slider in order, the Noise File (slider10) too: --file sets it; the last set has
  # Auto Mode Pauses (slider12, 4.7)
  set(_nf_sets "0,0,18,3,50,10,150,0,100,0,1,0;0,0,30,0,80,5,300,1,100,0,1,0;1,0,18,3,50,10,150,0,100,0,1,0;0,1,12,6,20,20,100,0,70,0,1,0;0,1,18,6,50,5,60,0,100,0,1,1")
  if(TARGET null_jsfx_noise_reduction-clap)
    if(APPLE)
      set(_nr_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_noise_reduction.clap/Contents/MacOS/null_jsfx_noise_reduction")
    else()
      set(_nr_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_noise_reduction.clap")
    endif()
  endif()
  set(_k 0)
  foreach(_f ${_nf_files})
    if(TARGET null_jsfx_noise_reduction-clap)
      add_test(NAME noisefile_${_k}_noise_reduction COMMAND compare "${_jsfx_dir}/noise_reduction.jsfx" "${_nr_bin}"
        --data-root "${_nf_dir}" --file 10=${_k} --clap-state "noisefile=${_nf_dir}/null_jsfx_noise/${_f}"
        --sets "${_nf_sets}")
      set_tests_properties(noisefile_${_k}_noise_reduction PROPERTIES FIXTURES_REQUIRED noise_files)
    endif()
    add_test(NAME noisefile_${_k}_gfx_noise_reduction COMMAND compare "${_jsfx_dir}/noise_reduction.jsfx"
      "${_jsfx_dir}/gfx/noise_reduction_gfx.jsfx" --tol 0 --data-root "${_nf_dir}" --file 10=${_k} --changes 1
      --sets "${_nf_sets}")
    set_tests_properties(noisefile_${_k}_gfx_noise_reduction PROPERTIES FIXTURES_REQUIRED noise_files)
    math(EXPR _k "${_k} + 1")
  endforeach()

  # 2026-12-23: Loop Mix plays four loop files, the same noise files copied to a null_jsfx_loops
  # folder (a 0, b 1, c 2): the JSFX gets them as slider1..slider4 (--file), the CLAP as its
  # "loop_a".."loop_d" states, a stereo 44.1 kHz, a mono float 48 kHz and a 65 s mono file mixed
  # by slice with the transport playing.
  add_test(NAME loop_files_make COMMAND "${CMAKE_COMMAND}" -E copy_directory
    "${_nf_dir}/null_jsfx_noise" "${_nf_dir}/null_jsfx_loops")
  set_tests_properties(loop_files_make PROPERTIES FIXTURES_REQUIRED noise_files FIXTURES_SETUP loop_files)
  set(_lm_files --data-root "${_nf_dir}" --file 1=0 --file 2=1 --file 3=2 --file 4=1)
  if(TARGET null_jsfx_loop_mix-clap)
    if(APPLE)
      set(_lm_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_loop_mix.clap/Contents/MacOS/null_jsfx_loop_mix")
    else()
      set(_lm_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_loop_mix.clap")
    endif()
    add_test(NAME loopfiles_loop_mix COMMAND compare "${_jsfx_dir}/loop_mix.jsfx" "${_lm_bin}" ${_lm_files}
      --clap-state "loop_a=${_nf_dir}/null_jsfx_loops/a_room_44k_stereo16.wav"
      --clap-state "loop_b=${_nf_dir}/null_jsfx_loops/b_room_48k_mono_f32.wav"
      --clap-state "loop_c=${_nf_dir}/null_jsfx_loops/c_long_22k_mono16.wav"
      --clap-state "loop_d=${_nf_dir}/null_jsfx_loops/b_room_48k_mono_f32.wav" --play 1)
    set_tests_properties(loopfiles_loop_mix PROPERTIES FIXTURES_REQUIRED loop_files)
  endif()
  if(EXISTS "${_jsfx_dir}/loop_mix.jsfx")
    add_test(NAME loopfiles_gfx_loop_mix COMMAND compare "${_jsfx_dir}/loop_mix.jsfx"
      "${_jsfx_dir}/gfx/loop_mix_gfx.jsfx" --tol 0 ${_lm_files} --play 1 --changes 1)
    set_tests_properties(loopfiles_gfx_loop_mix PROPERTIES FIXTURES_REQUIRED loop_files)
  endif()
endif()

# Voice Keys plays a word from a file (tests/make_voice_wavs.py): the JSFX gets slider1 (--data-root,
# --file), the CLAP the same file as its "sample" state; the GFX version the same file as well
if(Python3_Interpreter_FOUND AND EXISTS "${_jsfx_dir}/voice_keys.jsfx")
  set(_vk_dir "${CMAKE_CURRENT_BINARY_DIR}/voice_files")
  add_test(NAME voice_files_make COMMAND Python3::Interpreter
    "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/make_voice_wavs.py" "${_vk_dir}")
  set_tests_properties(voice_files_make PROPERTIES FIXTURES_SETUP voice_files)
  set(_k 0)
  foreach(_f a_word_44k_stereo16.wav b_word_48k_mono_f32.wav)
    if(TARGET null_jsfx_voice_keys-clap)
      if(APPLE)
        set(_vk_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_voice_keys.clap/Contents/MacOS/null_jsfx_voice_keys")
      else()
        set(_vk_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_voice_keys.clap")
      endif()
      add_test(NAME wordfile_${_k}_voice_keys COMMAND compare "${_jsfx_dir}/voice_keys.jsfx" "${_vk_bin}"
        --data-root "${_vk_dir}" --file 1=${_k} --clap-state "sample=${_vk_dir}/null_jsfx_samples/${_f}")
      set_tests_properties(wordfile_${_k}_voice_keys PROPERTIES FIXTURES_REQUIRED voice_files)
    endif()
    add_test(NAME wordfile_${_k}_gfx_voice_keys COMMAND compare "${_jsfx_dir}/voice_keys.jsfx"
      "${_jsfx_dir}/gfx/voice_keys_gfx.jsfx" --tol 0 --data-root "${_vk_dir}" --file 1=${_k} --changes 1)
    set_tests_properties(wordfile_${_k}_gfx_voice_keys PROPERTIES FIXTURES_REQUIRED voice_files)
    math(EXPR _k "${_k} + 1")
  endforeach()
endif()

# 4.3: Sample Keys plays a converted SFZ instrument (a set of format 2) with Source on Set File.
# tests/sfz_set.js converts its test instrument (every opcode of the subset) into a Data folder of
# its own, which the JSFX gets as slider13 (--data-root, --file) and the CLAP as its "setfile"
# state (a home of its own without instruments: the CLAP finds the audio below the map's folder).
# The sets play it with Source Set File and the sliders that change format 2 (Velocity, Attack,
# Release, Transpose, Fine, the pedal, Expression, the mod wheel's dynamics, Width).
find_program(NODE_EXECUTABLE node)
if(NODE_EXECUTABLE AND EXISTS "${_jsfx_dir}/sample_keys.jsfx")
  set(_sfz_dir "${CMAKE_CURRENT_BINARY_DIR}/sfz_data")
  set(_sfz_home "${CMAKE_CURRENT_BINARY_DIR}/sfz_home")
  file(MAKE_DIRECTORY "${_sfz_home}")
  add_test(NAME sfz_set_make COMMAND "${NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/sfz_set.js" "${_sfz_dir}")
  set_tests_properties(sfz_set_make PROPERTIES FIXTURES_SETUP sfz_set)
  set(_sfz_sets "0,-6,70,0,0,0,300,0,100,1,0,1,0,0,0,0,48;0,-3,100,7,25,40,900,0,80,1,1,1,0,0,0,0,48;0,-6,30,-12,-40,0,20,1,150,0,0,1,0,0,0,0,48;0,0,0,0,0,250,5000,0,0,1,1,1,0,0,0,0,48;0,-6,70,0,0,0,300,0,100,1,0,1,0,4,2,0,48;0,-6,70,0,0,0,300,0,100,1,0,1,0,0,0,1,24")
  if(TARGET null_jsfx_sample_keys-clap)
    if(APPLE)
      set(_sk_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_sample_keys.clap/Contents/MacOS/null_jsfx_sample_keys")
    else()
      set(_sk_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_sample_keys.clap")
    endif()
    add_test(NAME setfile_sample_keys COMMAND compare "${_jsfx_dir}/sample_keys.jsfx" "${_sk_bin}" --cc 1
      --data-root "${_sfz_dir}" --file 13=0 --clap-state "setfile=${_sfz_dir}/null_jsfx_keys/studio/sfz-test.txt"
      --sets "${_sfz_sets}")
    set_tests_properties(setfile_sample_keys PROPERTIES FIXTURES_REQUIRED sfz_set
      ENVIRONMENT "HOME=${_sfz_home};XDG_CONFIG_HOME=${_sfz_home};APPDATA=${_sfz_home};USERPROFILE=${_sfz_home}")
    # 4.7: a relative "setfile" (studio/sfz-test.txt, as orOS Studio writes it) is found below
    # the null_jsfx_keys folders in order: setfile_rel has the set in REAPER's Data folder of its
    # home, setfile_relhome only in the home folder (no Data folder) and names it with \.
    set(_sfz_rel_home "${CMAKE_CURRENT_BINARY_DIR}/sfz_rel_home")
    if(APPLE)
      set(_sfz_rel_data "${_sfz_rel_home}/Library/Application Support/REAPER/Data")
    else()
      set(_sfz_rel_data "${_sfz_rel_home}/REAPER/Data")
    endif()
    add_test(NAME sfz_set_make_rel COMMAND "${NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/sfz_set.js" "${_sfz_rel_data}")
    set_tests_properties(sfz_set_make_rel PROPERTIES FIXTURES_SETUP sfz_set_rel)
    add_test(NAME setfile_rel_sample_keys COMMAND compare "${_jsfx_dir}/sample_keys.jsfx" "${_sk_bin}" --cc 1
      --data-root "${_sfz_dir}" --file 13=0 --clap-state "setfile=studio/sfz-test.txt" --sets "${_sfz_sets}")
    set_tests_properties(setfile_rel_sample_keys PROPERTIES FIXTURES_REQUIRED "sfz_set;sfz_set_rel"
      ENVIRONMENT "HOME=${_sfz_rel_home};XDG_CONFIG_HOME=${_sfz_rel_home};APPDATA=${_sfz_rel_home};USERPROFILE=${_sfz_rel_home}")
    set(_sfz_relhome "${CMAKE_CURRENT_BINARY_DIR}/sfz_relhome")
    add_test(NAME sfz_set_make_relhome COMMAND "${NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/sfz_set.js" "${_sfz_relhome}")
    set_tests_properties(sfz_set_make_relhome PROPERTIES FIXTURES_SETUP sfz_set_relhome)
    add_test(NAME setfile_relhome_sample_keys COMMAND compare "${_jsfx_dir}/sample_keys.jsfx" "${_sk_bin}" --cc 1
      --data-root "${_sfz_dir}" --file 13=0 --clap-state "setfile=studio\\sfz-test.txt" --sets "${_sfz_sets}")
    set_tests_properties(setfile_relhome_sample_keys PROPERTIES FIXTURES_REQUIRED "sfz_set;sfz_set_relhome"
      ENVIRONMENT "HOME=${_sfz_relhome};XDG_CONFIG_HOME=${_sfz_relhome}/none;APPDATA=${_sfz_relhome}/none;USERPROFILE=${_sfz_relhome}")
  endif()
  add_test(NAME setfile_gfx_sample_keys COMMAND compare "${_jsfx_dir}/sample_keys.jsfx"
    "${_jsfx_dir}/gfx/sample_keys_gfx.jsfx" --tol 0 --cc 1 --data-root "${_sfz_dir}" --file 13=0 --sets "${_sfz_sets}")
  set_tests_properties(setfile_gfx_sample_keys PROPERTIES FIXTURES_REQUIRED sfz_set)
endif()

# 4.8: Drum Kit plays a Kit File (a text file naming the user's own WAV and FLAC files, Bible
# II.1) with Use Kit File On. tests/make_kit_file.py writes its test kit (every rule of the format)
# into a Data folder of its own, which the JSFX gets as slider57 (--data-root, --file) and the CLAP
# as its "kitfile" state (a home of its own without kits: the CLAP finds the audio in the user folder beside
# the kit file's kitfiles folder). The sets play it with Use Kit File On (and other Volume, Velocity, Tune, Decay,
# Humanize) and Found Objects (Kit 15) with it Off.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND AND EXISTS "${_jsfx_dir}/drum_kit.jsfx")
  set(_kf_dir "${CMAKE_CURRENT_BINARY_DIR}/kit_file_data")
  set(_kf_home "${CMAKE_CURRENT_BINARY_DIR}/kit_file_home")
  file(MAKE_DIRECTORY "${_kf_home}")
  add_test(NAME kit_file_make COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/make_kit_file.py" "${_kf_dir}")
  set_tests_properties(kit_file_make PROPERTIES FIXTURES_SETUP kit_file)
  set(_kf_sets "0,0,50,0,100,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1;3,-6,90,5,40,30,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1;0,0,0,-7,100,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1;14,0,50,0,100,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0;14,0,80,3,100,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0")
  if(TARGET null_jsfx_drum_kit-clap)
    if(APPLE)
      set(_dk_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_drum_kit.clap/Contents/MacOS/null_jsfx_drum_kit")
    else()
      set(_dk_bin "${CMAKE_BINARY_DIR}/bin/null_jsfx_drum_kit.clap")
    endif()
    add_test(NAME kitfile_drum_kit COMMAND compare "${_jsfx_dir}/drum_kit.jsfx" "${_dk_bin}"
      --data-root "${_kf_dir}" --file 57=0 --clap-state "kitfile=${_kf_dir}/null_jsfx_kits/kitfiles/test-kit.txt"
      --sets "${_kf_sets}")
    set_tests_properties(kitfile_drum_kit PROPERTIES FIXTURES_REQUIRED kit_file
      ENVIRONMENT "HOME=${_kf_home};XDG_CONFIG_HOME=${_kf_home};APPDATA=${_kf_home};USERPROFILE=${_kf_home}")
    # 4.8: in a portable REAPER (reaper.ini beside the host) the CLAP finds a bare Kit File name
    # in that REAPER's Data/null_jsfx_kits/user, as the JSFX does; the home has no kits, so the
    # CLAP is silent and the test fails when it looks only in the user's REAPER folder and home
    set(_pr_dir "${CMAKE_CURRENT_BINARY_DIR}/portable_reaper")
    add_test(NAME portable_reaper_make COMMAND "${CMAKE_COMMAND}" "-DEXE=$<TARGET_FILE:compare>"
      "-DDIR=${_pr_dir}" "-DKITS=${_kf_dir}/null_jsfx_kits" -P "${CMAKE_CURRENT_SOURCE_DIR}/portable_setup.cmake")
    set_tests_properties(portable_reaper_make PROPERTIES FIXTURES_REQUIRED kit_file FIXTURES_SETUP portable_reaper)
    add_test(NAME portable_drum_kit COMMAND "${_pr_dir}/$<TARGET_FILE_NAME:compare>" "${_jsfx_dir}/drum_kit.jsfx" "${_dk_bin}"
      --data-root "${_kf_dir}" --file 57=0 --clap-state "kitfile=test-kit.txt" --sets "${_kf_sets}")
    set_tests_properties(portable_drum_kit PROPERTIES FIXTURES_REQUIRED "kit_file;portable_reaper"
      ENVIRONMENT "HOME=${_kf_home};XDG_CONFIG_HOME=${_kf_home};APPDATA=${_kf_home};USERPROFILE=${_kf_home}")
  endif()
  add_test(NAME kitfile_gfx_drum_kit COMMAND compare "${_jsfx_dir}/drum_kit.jsfx"
    "${_jsfx_dir}/gfx/drum_kit_gfx.jsfx" --tol 0 --data-root "${_kf_dir}" --file 57=0 --sets "${_kf_sets}")
  set_tests_properties(kitfile_gfx_drum_kit PROPERTIES FIXTURES_REQUIRED kit_file)
endif()

# 4.5: the Tuning slots User 1-8 read Scala text from Data/null_jsfx_tuning/user-0N.txt. A Data folder
# of their own holds tuning/user-08.txt (ratios, cents, a comment after a pitch, a blank description),
# which the JSFX gets with --data-root and the CLAP as $XDG_CONFIG_HOME/REAPER/Data; compare's
# single-slider runs play Tuning = 16 (User 8) with it, the other slots have no file (Equal).
set(_tun_home "${CMAKE_CURRENT_BINARY_DIR}/tuning_home")
set(_tun_data "${_tun_home}/REAPER/Data")
file(MAKE_DIRECTORY "${_tun_data}/null_jsfx_tuning")
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/tuning/user-08.txt" "${_tun_data}/null_jsfx_tuning/user-08.txt" COPYONLY)
foreach(_p bass string_ensemble mallets synth)
  if(TARGET null_jsfx_${_p}-clap AND NOT APPLE)
    set(_args)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../plugins/${_p}/compare_args.txt")
      file(READ "${CMAKE_CURRENT_SOURCE_DIR}/../plugins/${_p}/compare_args.txt" _a)
      string(STRIP "${_a}" _a)
      separate_arguments(_args UNIX_COMMAND "${_a}")
    endif()
    add_test(NAME tuning_user_${_p} COMMAND compare "${_jsfx_dir}/${_p}.jsfx" "${CMAKE_BINARY_DIR}/bin/null_jsfx_${_p}.clap"
      --data-root "${_tun_data}" ${_args})
    set_tests_properties(tuning_user_${_p} PROPERTIES
      ENVIRONMENT "HOME=${_tun_home};XDG_CONFIG_HOME=${_tun_home};APPDATA=${_tun_home};USERPROFILE=${_tun_home}")
  endif()
endforeach()

# ui_size_test: uisize_<name> / uisize_vst3_<name> open a plugin's window in a stand-in X11 host,
# make it bigger, close it and open it again: it must come back at the bigger size, and a second
# instance at the default (issue #427, native/common/NullWindowSize.hpp). Linux only; it needs an
# X display, so it skips (77) without one and CI runs it under Xvfb (native.yml, ctest -R uisize_).
# One plugin of each interface kind: One Slider, knobs, the Rack, Assisted, a pattern editor, a
# full-window display.
if(UNIX AND NOT APPLE)
  find_package(X11 QUIET)
  if(X11_FOUND)
    add_executable(ui_size_test ui_size_test.cpp)
    target_include_directories(ui_size_test PRIVATE "${dpf_SOURCE_DIR}/distrho/src" ${X11_INCLUDE_DIR})
    target_link_libraries(ui_size_test PRIVATE ${X11_LIBRARIES} ${CMAKE_DL_LIBS})
    foreach(_p tilt delay rack assisted_comp drum_machine visualizer)
      if(TARGET null_jsfx_${_p}-clap)
        add_test(NAME uisize_${_p} COMMAND ui_size_test "${CMAKE_BINARY_DIR}/bin/null_jsfx_${_p}.clap")
        set_tests_properties(uisize_${_p} PROPERTIES SKIP_RETURN_CODE 77)
      endif()
      if(TARGET null_jsfx_${_p}-vst3)
        add_test(NAME uisize_vst3_${_p} COMMAND ui_size_test --vst3
          "${CMAKE_BINARY_DIR}/bin/null_jsfx_${_p}.vst3/Contents/${_vst3_arch}-linux/null_jsfx_${_p}.so")
        set_tests_properties(uisize_vst3_${_p} PROPERTIES SKIP_RETURN_CODE 77)
      endif()
    endforeach()
  endif()
endif()
