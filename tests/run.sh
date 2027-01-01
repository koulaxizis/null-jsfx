#!/usr/bin/env bash
# Builds the ysfx engine (once) and runs the NULL JSFX checks:
#   1. tests/lint.py      - header and code conventions
#   2. tests/jsfx_test    - compiles and renders every plugin (and GFX version) at 44.1/48/96 kHz
#                           (NULL_TEST_RATES="8000,22050" sets other rates)
#   3. tests/chain_test   - renders every FX chain in DATA/FXChains (only when no plugins are given)
#   4. tests/gfx_hist_test.jsfx - A/B and undo/redo of the GFX library (only when no plugins are given)
#      tests/gfx_keys_test.jsfx - (2026-12-25) the keyboard of the GFX library: focus, Tab order and
#                           the keys on each kind of control (only when no plugins are given)
#   5. tests/assisted_test - the Learn rules of the Assisted plugins, and their native DSP against
#                           the JSFX (only when no plugins are given)
#      tests/assisted_corpus_test - (4.3) the shared Learn analysis on our own instruments and drum
#                           machine and on synthetic voices: the source it suggests and the pitch it
#                           hears (only when no plugins are given; NULL_ASSISTED_CORPUS=<dir> adds
#                           labelled WAV files)
#   6. tests/preset_test  - every factory preset of the plain JSFX given: finite, no blow-up, and no
#                           level jump from Default beyond tests/preset_levels.txt
#   7. tests/noise_file_test - (4.2) Noise Reduction's Noise File and saved profile: the JSFX, the
#                           GFX JSFX and the native DSP on the fixed noise files of
#                           tests/make_noise_wavs.py (when no plugins are given, or noise_reduction is)
#   8. tests/room_tone_state_test - (4.3) Room Tone's learnt profile in the saved state: the JSFX, the
#                           GFX JSFX and the native DSP (when no plugins are given, or room_tone is)
#   9. tests/monitor_correction_test - Assisted Monitor Correction in simulated rooms: what Learn
#                           measures and corrects, the GFX JSFX and the native DSP (when no plugins
#                           are given, or assisted_monitor_correction is)
#  10. tests/sampler_path_test - Sampler's dropped file: a full path in the saved state plays
#                           as Sample File does, round-trips, and the GFX JSFX matches (when no
#                           plugins are given, or sampler is)
#      tests/sampler_slices_test - Sampler's Slice Mode (Equal, Transient, Beat) on a drum loop:
#                           the slices found, the GFX JSFX, the native DSP, and Equal as before
#                           (when no plugins are given, or sampler is)
#      tests/harmonizer_latency_test - (4.9) Harmonizer's Latency and Stabilizer: the Formant
#                           voices' delay per setting, the lowest tracked voice, Stabilizer, a
#                           Latency change while playing, the GFX JSFX and the native DSP (when no
#                           plugins are given, or harmonizer is)
#      tests/glitch_notes_test - Glitch FX's held notes F#3..G#3 (Filter Sweep, Crush, Half Speed):
#                           what each does, the GFX JSFX and the native DSP (when no plugins are
#                           given, or glitch_fx is)
#  11. tests/feedback_finder_test - Feedback Finder on synthetic ring-outs: the rings it lists,
#                           Latch, Clear, Listen, the GFX JSFX and the native DSP (when no plugins
#                           are given, or feedback_finder is)
#  11b. tests/assisted_feedback_suppressor_test - (P12) Assisted Feedback Suppressor in simulated
#                           closed loops (speaker, room, microphone) at 44.1, 48 and 96 kHz: Learn's
#                           fixed notches against the best placement, the saved notches, Live in the
#                           show, a voice and held notes that set none, the GFX JSFX (0) and the
#                           native DSP (1e-5) (when no plugins are given, or the suppressor is)
#  11c. tests/ambi_hoa_test - (P14) the Ambisonics plugins up to third order: the Encoder's
#                           harmonics and Spread, Order 1 against the FOA plugins, the Binaural's
#                           7-design, decoder and head tracking (CC, Centre, Invert, a turned head),
#                           the Rotator's exact rotations, N3D and tracking, the Decoder against Ambi
#                           Decoder and its energy and direction on 7.1.4 and 9.1.6, Ambi Rotator's
#                           head tracking, the GFX JSFX (0) and the native DSP (1e-5) (when no
#                           plugins are given, or an Ambi HOA plugin or Ambi Rotator is)
#  12. tests/riff_edit_test - (4.5) Riff's edited pattern in the saved state: ties, rests, accents
#                           and velocities, the GFX JSFX and the native DSP, an older project
#                           (when no plugins are given, or riff is)
#      tests/follow_test - Follow (Key, Changes) in Riff and Arpeggiator: the pattern moved within
#                           the scale, the follow notes passed on or not, the GFX JSFX and the
#                           native DSP (when no plugins are given, or riff or arpeggiator is)
#  12b. tests/looper_test - Looper's recording, overdub, playback, bars, MIDI Control and transport,
#                           the GFX JSFX and the native DSP (when no plugins are given, or looper is)
#  13. tests/gfx_memory_test - (2026-12-20) every GFX JSFX given with its @gfx code run every block, as
#                           REAPER does with the window open: the sound and MIDI stay the same (0), and
#                           the display writes no memory the plain JSFX uses (tests/gfx_shared.txt
#                           lists the buffers the audio fills for the display alone)
#  14. tests/srate_change_test - (2026-12-20) every JSFX given (plain and GFX) after a sample rate
#                           change while loaded, as REAPER does it under ext_noinit (@init does not
#                           run again, only srate moves): 44.1 -> 48 kHz sounds like a fresh 48 kHz
#                           instance (0), defaults, all at maximum and a random slider set
#  15. tests/transport_reset_test - (2026-12-21) every JSFX given (plain and GFX; instruments since
#                           2026-12-22, MIDI effects only with null_tr): after Stop and Play from 0 it
#                           sounds like a fresh instance (0), as REAPER resets the VST3/CLAP there
#  16. tests/midi_flood_test - (2026-12-23) every JSFX given (plain and GFX): a block of 256 MIDI
#                           events (the size of the instruments' MIDI queue) changes nothing that
#                           follows (0): a queue that runs into other memory sounds wrong after it
#  17. tests/kit_file_test - (4.8) Drum Kit's Kit File (tests/make_kit_file.py): a text file naming
#                           audio files plays them exactly, with velocity ranges, round robin, choke,
#                           any rate and channels, a UTF-8 and an absolute name; the GFX JSFX matches
#                           (when no plugins are given, or drum_kit is; part suites)
# Usage: tests/run.sh [plugin.jsfx ...]   (default: every plugin and every chain)
#        tests/run.sh --build-only        only build ysfx and the test programs (native/scripts/build.sh)
#        tests/run.sh --part <part> [plugin.jsfx ...]
#                                         only one part of the checks above, so CI can run the parts as
#                                         parallel jobs (test.yml job test); together they are the whole run:
#                                           render  - 1, 2 and 4 (lint, renders, GFX library)
#                                           suites  - 3, 5, 7 to 12 (11b, 11c too) and 17 (chains, Assisted, the state and
#                                                     file tests of single plugins)
#                                           display - 6 and 13 to 16 (presets, GFX display memory, sample
#                                                     rate change, transport reset, MIDI flood)
#                                         a new check goes into one of the parts (want below)
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
root="$(dirname "$here")"
build="$here/.build"
ysfx_rev=8077347ccf4115567aed81400281dca57acbb0cc

# ysfx gets tests/ysfx_preprocessor.patch (it drops <? ?> blocks, as an older REAPER would);
# a changed patch rebuilds it
patch="$root/tests/ysfx_preprocessor.patch"
if [ ! -f "$build/ysfx/build/libysfx.a" ] || ! cmp -s "$patch" "$build/ysfx/.null_patch"; then
  mkdir -p "$build"
  if [ ! -d "$build/ysfx" ]; then
    git clone --quiet https://github.com/jpcima/ysfx.git "$build/ysfx"
    git -C "$build/ysfx" checkout --quiet "$ysfx_rev"
    git -C "$build/ysfx" submodule update --quiet --init --recursive
  fi
  git -C "$build/ysfx" checkout --quiet -- .
  git -C "$build/ysfx" apply "$patch"
  cmake -S "$build/ysfx" -B "$build/ysfx/build" -DYSFX_PLUGIN=OFF -DYSFX_GFX=OFF -DCMAKE_BUILD_TYPE=Release >/dev/null
  cmake --build "$build/ysfx/build" -j"$(nproc 2>/dev/null || echo 2)" >/dev/null
  cp "$patch" "$build/ysfx/.null_patch"
fi
if [ ! -x "$build/jsfx_test" ] || [ "$here/jsfx_test.cpp" -nt "$build/jsfx_test" ] || [ "$build/ysfx/build/libysfx.a" -nt "$build/jsfx_test" ]; then
  g++ -O2 -std=c++17 -I "$build/ysfx/include" "$here/jsfx_test.cpp" "$build/ysfx/build/libysfx.a" -lpthread -ldl -o "$build/jsfx_test"
fi

if [ ! -x "$build/chain_test" ] || [ "$here/chain_test.cpp" -nt "$build/chain_test" ] || [ "$build/ysfx/build/libysfx.a" -nt "$build/chain_test" ]; then
  g++ -O2 -std=c++17 -I "$build/ysfx/include" "$here/chain_test.cpp" "$build/ysfx/build/libysfx.a" -lpthread -ldl -o "$build/chain_test"
fi

if [ ! -x "$build/preset_test" ] || [ "$here/preset_test.cpp" -nt "$build/preset_test" ] || [ "$build/ysfx/build/libysfx.a" -nt "$build/preset_test" ]; then
  g++ -O2 -std=c++17 -I "$build/ysfx/include" "$here/preset_test.cpp" "$build/ysfx/build/libysfx.a" -lpthread -ldl -o "$build/preset_test"
fi

# the Assisted test also compiles the native DSP headers it compares against
assisted_src=("$here/assisted_test.cpp" "$build/ysfx/build/libysfx.a" "$root"/native/plugins/assisted_*/Assisted*DSP.hpp "$root/native/common/AssistedTargets.hpp" \
  "$root/native/common/AssistedLearn.hpp" "$root/native/common/AssistedRefFile.hpp" "$root/native/common/NullWavFiles.hpp")
assisted_new=0
[ -x "$build/assisted_test" ] || assisted_new=1
for f in "${assisted_src[@]}"; do [ "$f" -nt "$build/assisted_test" ] && assisted_new=1; done
if [ $assisted_new -eq 1 ]; then
  assisted_inc=()
  for d in "$root"/native/plugins/assisted_*/; do assisted_inc+=(-I "$d"); done
  g++ -O2 -std=c++17 -I "$build/ysfx/include" -I "$root/native/common" "${assisted_inc[@]}" \
    "$here/assisted_test.cpp" "$build/ysfx/build/libysfx.a" -lpthread -ldl -o "$build/assisted_test"
fi
if [ ! -x "$build/assisted_corpus_test" ] || [ "$here/assisted_corpus_test.cpp" -nt "$build/assisted_corpus_test" ] || [ "$build/ysfx/build/libysfx.a" -nt "$build/assisted_corpus_test" ]; then
  g++ -O2 -std=c++17 -I "$build/ysfx/include" "$here/assisted_corpus_test.cpp" "$build/ysfx/build/libysfx.a" -lpthread -ldl -o "$build/assisted_corpus_test"
fi

# the Noise File test compiles the native Noise Reduction headers it compares against
nf_src=("$here/noise_file_test.cpp" "$build/ysfx/build/libysfx.a" "$root"/native/plugins/noise_reduction/*.hpp)
nf_new=0
[ -x "$build/noise_file_test" ] || nf_new=1
for f in "${nf_src[@]}"; do [ "$f" -nt "$build/noise_file_test" ] && nf_new=1; done
if [ $nf_new -eq 1 ]; then
  g++ -O2 -std=c++17 -I "$build/ysfx/include" -I "$root/native/common" -I "$root/native/plugins/noise_reduction" \
    "$here/noise_file_test.cpp" "$build/ysfx/build/libysfx.a" -lpthread -ldl -o "$build/noise_file_test"
fi

# the Room Tone state test compiles the native Room Tone headers it compares against
rt_src=("$here/room_tone_state_test.cpp" "$build/ysfx/build/libysfx.a" "$root"/native/plugins/room_tone/*.hpp)
rt_new=0
[ -x "$build/room_tone_state_test" ] || rt_new=1
for f in "${rt_src[@]}"; do [ "$f" -nt "$build/room_tone_state_test" ] && rt_new=1; done
if [ $rt_new -eq 1 ]; then
  g++ -O2 -std=c++17 -I "$build/ysfx/include" -I "$root/native/common" -I "$root/native/plugins/room_tone" \
    "$here/room_tone_state_test.cpp" "$build/ysfx/build/libysfx.a" -lpthread -ldl -o "$build/room_tone_state_test"
fi

# the Monitor Correction test compiles the native DSP it compares against
mc_src=("$here/monitor_correction_test.cpp" "$build/ysfx/build/libysfx.a" "$root"/native/plugins/assisted_monitor_correction/*.hpp \
  "$root/native/common/AssistedTargets.hpp")
mc_new=0
[ -x "$build/monitor_correction_test" ] || mc_new=1
for f in "${mc_src[@]}"; do [ "$f" -nt "$build/monitor_correction_test" ] && mc_new=1; done
if [ $mc_new -eq 1 ]; then
  g++ -O2 -std=c++17 -I "$build/ysfx/include" -I "$root/native/common" -I "$root/native/plugins/assisted_monitor_correction" \
    "$here/monitor_correction_test.cpp" "$build/ysfx/build/libysfx.a" -lpthread -ldl -o "$build/monitor_correction_test"
fi

if [ ! -x "$build/sampler_path_test" ] || [ "$here/sampler_path_test.cpp" -nt "$build/sampler_path_test" ] || [ "$build/ysfx/build/libysfx.a" -nt "$build/sampler_path_test" ]; then
  g++ -O2 -std=c++17 -I "$build/ysfx/include" "$here/sampler_path_test.cpp" "$build/ysfx/build/libysfx.a" -lpthread -ldl -o "$build/sampler_path_test"
fi

ss_new=0
for f in "$here/sampler_slices_test.cpp" "$build/ysfx/build/libysfx.a" "$root/native/plugins/sampler/SamplerDSP.hpp" "$root/native/plugins/sampler/SamplerRead.hpp"; do
  [ ! -x "$build/sampler_slices_test" ] || [ "$f" -nt "$build/sampler_slices_test" ] && ss_new=1
done
if [ $ss_new -eq 1 ]; then
  g++ -O2 -std=c++17 -I "$build/ysfx/include" -I "$root/native/common" -I "$root/native/plugins/sampler" \
    "$here/sampler_slices_test.cpp" "$build/ysfx/build/libysfx.a" -lpthread -ldl -o "$build/sampler_slices_test"
fi

hl_new=0
for f in "$here/harmonizer_latency_test.cpp" "$build/ysfx/build/libysfx.a" "$root/native/plugins/harmonizer/HarmonizerDSP.hpp" "$root/native/plugins/harmonizer/HarmonizerSliders.hpp"; do
  [ ! -x "$build/harmonizer_latency_test" ] || [ "$f" -nt "$build/harmonizer_latency_test" ] && hl_new=1
done
if [ $hl_new -eq 1 ]; then
  g++ -O2 -std=c++17 -I "$build/ysfx/include" -I "$root/native/common" -I "$root/native/plugins/harmonizer" \
    "$here/harmonizer_latency_test.cpp" "$build/ysfx/build/libysfx.a" -lpthread -ldl -o "$build/harmonizer_latency_test"
fi

gn_new=0
for f in "$here/glitch_notes_test.cpp" "$build/ysfx/build/libysfx.a" "$root/native/plugins/glitch_fx/GlitchFxDSP.hpp" "$root/native/plugins/glitch_fx/GlitchFxSliders.hpp"; do
  [ ! -x "$build/glitch_notes_test" ] || [ "$f" -nt "$build/glitch_notes_test" ] && gn_new=1
done
if [ $gn_new -eq 1 ]; then
  g++ -O2 -std=c++17 -I "$build/ysfx/include" -I "$root/native/common" -I "$root/native/plugins/glitch_fx" \
    "$here/glitch_notes_test.cpp" "$build/ysfx/build/libysfx.a" -lpthread -ldl -o "$build/glitch_notes_test"
fi

fo_new=0
for f in "$here/follow_test.cpp" "$build/ysfx/build/libysfx.a" "$root/native/plugins/riff/RiffDSP.hpp" "$root/native/plugins/arpeggiator/ArpeggiatorDSP.hpp"; do
  [ ! -x "$build/follow_test" ] || [ "$f" -nt "$build/follow_test" ] && fo_new=1
done
if [ $fo_new -eq 1 ]; then
  g++ -O2 -std=c++17 -I "$build/ysfx/include" -I "$root/native/common" -I "$root/native/plugins/riff" \
    -I "$root/native/plugins/arpeggiator" "$here/follow_test.cpp" "$build/ysfx/build/libysfx.a" -lpthread -ldl \
    -o "$build/follow_test"
fi

# the Feedback Finder test compiles the native DSP it compares against
ff_src=("$here/feedback_finder_test.cpp" "$build/ysfx/build/libysfx.a" "$root"/native/plugins/feedback_finder/FeedbackFinderDSP.hpp)
ff_new=0
[ -x "$build/feedback_finder_test" ] || ff_new=1
for f in "${ff_src[@]}"; do [ "$f" -nt "$build/feedback_finder_test" ] && ff_new=1; done
if [ $ff_new -eq 1 ]; then
  g++ -O2 -std=c++17 -I "$build/ysfx/include" -I "$root/native/plugins/feedback_finder" \
    "$here/feedback_finder_test.cpp" "$build/ysfx/build/libysfx.a" -lpthread -ldl -o "$build/feedback_finder_test"
fi

# the Ambi HOA test compiles the native DSP it compares against (and Ambi Rotator's)
hoa_src=("$here/ambi_hoa_test.cpp" "$build/ysfx/build/libysfx.a" "$root"/native/plugins/ambi_hoa_*/AmbiHoa*DSP.hpp "$root"/native/plugins/ambi_hoa_*/AmbiHoa*Sliders.hpp
         "$root"/native/plugins/ambi_rotator/AmbiRotator*.hpp)
hoa_new=0
[ -x "$build/ambi_hoa_test" ] || hoa_new=1
for f in "${hoa_src[@]}"; do [ "$f" -nt "$build/ambi_hoa_test" ] && hoa_new=1; done
if [ $hoa_new -eq 1 ]; then
  g++ -O2 -std=c++17 -DNULL_HOA_NATIVE -I "$build/ysfx/include" -I "$root/native/common" \
    -I "$root/native/plugins/ambi_hoa_encoder" -I "$root/native/plugins/ambi_hoa_binaural" \
    -I "$root/native/plugins/ambi_hoa_rotator" -I "$root/native/plugins/ambi_hoa_decoder" \
    -I "$root/native/plugins/ambi_rotator" "$here/ambi_hoa_test.cpp" "$build/ysfx/build/libysfx.a" -lpthread -ldl -o "$build/ambi_hoa_test"
fi

# the Feedback Suppressor test compiles the native DSP it compares against
afs_src=("$here/assisted_feedback_suppressor_test.cpp" "$build/ysfx/build/libysfx.a" "$root"/native/plugins/assisted_feedback_suppressor/AssistedFeedbackSuppressorDSP.hpp)
afs_new=0
[ -x "$build/assisted_feedback_suppressor_test" ] || afs_new=1
for f in "${afs_src[@]}"; do [ "$f" -nt "$build/assisted_feedback_suppressor_test" ] && afs_new=1; done
if [ $afs_new -eq 1 ]; then
  g++ -O2 -std=c++17 -DNULL_AFS_NATIVE -I "$build/ysfx/include" -I "$root/native/plugins/assisted_feedback_suppressor" \
    "$here/assisted_feedback_suppressor_test.cpp" "$build/ysfx/build/libysfx.a" -lpthread -ldl -o "$build/assisted_feedback_suppressor_test"
fi

# the Riff edit test compiles the native Riff DSP it compares against
rf_src=("$here/riff_edit_test.cpp" "$build/ysfx/build/libysfx.a" "$root/native/plugins/riff/RiffDSP.hpp")
rf_new=0
[ -x "$build/riff_edit_test" ] || rf_new=1
for f in "${rf_src[@]}"; do [ "$f" -nt "$build/riff_edit_test" ] && rf_new=1; done
if [ $rf_new -eq 1 ]; then
  g++ -O2 -std=c++17 -I "$build/ysfx/include" -I "$root/native/plugins/riff" \
    "$here/riff_edit_test.cpp" "$build/ysfx/build/libysfx.a" -lpthread -ldl -o "$build/riff_edit_test"
fi

# the Looper test compiles the native Looper DSP it compares against
lp_src=("$here/looper_test.cpp" "$build/ysfx/build/libysfx.a" "$root/native/plugins/looper/LooperDSP.hpp")
lp_new=0
[ -x "$build/looper_test" ] || lp_new=1
for f in "${lp_src[@]}"; do [ "$f" -nt "$build/looper_test" ] && lp_new=1; done
if [ $lp_new -eq 1 ]; then
  g++ -O2 -std=c++17 -I "$build/ysfx/include" -I "$root/native/plugins/looper" \
    "$here/looper_test.cpp" "$build/ysfx/build/libysfx.a" -lpthread -ldl -o "$build/looper_test"
fi

if [ ! -x "$build/kit_file_test" ] || [ "$here/kit_file_test.cpp" -nt "$build/kit_file_test" ] || [ "$build/ysfx/build/libysfx.a" -nt "$build/kit_file_test" ]; then
  g++ -O2 -std=c++17 -I "$build/ysfx/include" "$here/kit_file_test.cpp" "$build/ysfx/build/libysfx.a" -lpthread -ldl -o "$build/kit_file_test"
fi

if [ ! -x "$build/gfx_memory_test" ] || [ "$here/gfx_memory_test.cpp" -nt "$build/gfx_memory_test" ] || [ "$build/ysfx/build/libysfx.a" -nt "$build/gfx_memory_test" ]; then
  g++ -O2 -std=c++17 -I "$build/ysfx/include" "$here/gfx_memory_test.cpp" "$build/ysfx/build/libysfx.a" -lpthread -ldl -o "$build/gfx_memory_test"
fi

if [ ! -x "$build/srate_change_test" ] || [ "$here/srate_change_test.cpp" -nt "$build/srate_change_test" ] || [ "$build/ysfx/build/libysfx.a" -nt "$build/srate_change_test" ]; then
  g++ -O2 -std=c++17 -I "$build/ysfx/include" "$here/srate_change_test.cpp" "$build/ysfx/build/libysfx.a" -lpthread -ldl -o "$build/srate_change_test"
fi

if [ ! -x "$build/transport_reset_test" ] || [ "$here/transport_reset_test.cpp" -nt "$build/transport_reset_test" ] || [ "$build/ysfx/build/libysfx.a" -nt "$build/transport_reset_test" ]; then
  g++ -O2 -std=c++17 -I "$build/ysfx/include" "$here/transport_reset_test.cpp" "$build/ysfx/build/libysfx.a" -lpthread -ldl -o "$build/transport_reset_test"
fi

if [ ! -x "$build/midi_flood_test" ] || [ "$here/midi_flood_test.cpp" -nt "$build/midi_flood_test" ] || [ "$build/ysfx/build/libysfx.a" -nt "$build/midi_flood_test" ]; then
  g++ -O2 -std=c++17 -I "$build/ysfx/include" "$here/midi_flood_test.cpp" "$build/ysfx/build/libysfx.a" -lpthread -ldl -o "$build/midi_flood_test"
fi

if [ "${1:-}" = --build-only ]; then exit 0; fi

part=all
if [ "${1:-}" = --part ]; then
  part="${2:-}"
  case "$part" in render|suites|display) ;; *) echo "run.sh: --part needs render, suites or display" >&2; exit 2 ;; esac
  shift 2
fi
# true when this run includes the given part (all of them without --part)
want() { [ "$part" = all ] || [ "$part" = "$1" ]; }

chains=0
if [ $# -eq 0 ]; then set -- "$root"/DATA/Effects/null_jsfx/*.jsfx "$root"/DATA/Effects/null_jsfx/gfx/*.jsfx; chains=1; fi
status=0
if want render; then
  python3 "$here/lint.py" "$@" || status=1
  "$build/jsfx_test" "$@" || status=1
  if [ $chains -eq 1 ]; then
    "$build/jsfx_test" "$here/gfx_hist_test.jsfx" || status=1
    "$build/jsfx_test" "$here/gfx_keys_test.jsfx" || status=1
  fi
fi
if want suites && [ $chains -eq 1 ]; then
  "$build/chain_test" "$root/DATA/Effects" "$root"/DATA/FXChains/*/*.RfxChain || status=1
  "$build/assisted_test" "$root/DATA/Effects/null_jsfx" || status=1
  "$build/assisted_corpus_test" "$root/DATA/Effects/null_jsfx" ${NULL_ASSISTED_CORPUS:+"$NULL_ASSISTED_CORPUS"} 2>/dev/null | grep -v '^     ' || status=1
fi
# the tests of single plugins (7 to 12, 17): with no plugins given, or with their plugin
if want suites; then
  nf=$chains
  for f in "$@"; do case "$f" in */noise_reduction.jsfx|*/noise_reduction_gfx.jsfx) nf=1 ;; esac; done
  if [ $nf -eq 1 ]; then
    python3 "$here/make_noise_wavs.py" "$build/noise" >/dev/null
    "$build/noise_file_test" "$root/DATA/Effects/null_jsfx" "$build/noise" || status=1
  fi
  rt=$chains
  for f in "$@"; do case "$f" in */room_tone.jsfx|*/room_tone_gfx.jsfx) rt=1 ;; esac; done
  if [ $rt -eq 1 ]; then
    "$build/room_tone_state_test" "$root/DATA/Effects/null_jsfx" | grep -v '^ok ' || status=1
  fi
  sp=$chains
  for f in "$@"; do case "$f" in */sampler.jsfx|*/sampler_gfx.jsfx) sp=1 ;; esac; done
  if [ $sp -eq 1 ]; then
    rm -rf "$build/sampler_path"
    "$build/sampler_path_test" "$root/DATA/Effects/null_jsfx" "$build/sampler_path" 2>/dev/null | grep -v '^ok ' || status=1
    rm -rf "$build/sampler_slices"
    "$build/sampler_slices_test" "$root/DATA/Effects/null_jsfx" "$build/sampler_slices" 2>/dev/null | grep -v '^ok ' || status=1
  fi
  hl=$chains
  for f in "$@"; do case "$f" in */harmonizer.jsfx|*/harmonizer_gfx.jsfx) hl=1 ;; esac; done
  if [ $hl -eq 1 ]; then
    "$build/harmonizer_latency_test" "$root/DATA/Effects/null_jsfx" 2>/dev/null | grep -v '^ok ' | grep -v '^     ' || status=1
  fi
  gn=$chains
  for f in "$@"; do case "$f" in */glitch_fx.jsfx|*/glitch_fx_gfx.jsfx) gn=1 ;; esac; done
  if [ $gn -eq 1 ]; then
    "$build/glitch_notes_test" "$root/DATA/Effects/null_jsfx" 2>/dev/null | grep -v '^ok ' || status=1
  fi
  fo=$chains
  for f in "$@"; do case "$f" in */riff.jsfx|*/riff_gfx.jsfx|*/arpeggiator.jsfx|*/arpeggiator_gfx.jsfx) fo=1 ;; esac; done
  if [ $fo -eq 1 ]; then
    "$build/follow_test" "$root/DATA/Effects/null_jsfx" 2>/dev/null | grep -v '^ok ' || status=1
  fi
  mc=$chains
  for f in "$@"; do case "$f" in */assisted_monitor_correction.jsfx|*/assisted_monitor_correction_gfx.jsfx) mc=1 ;; esac; done
  if [ $mc -eq 1 ]; then
    "$build/monitor_correction_test" "$root/DATA/Effects/null_jsfx" | grep -v '^     ' || status=1
  fi
  ff=$chains
  for f in "$@"; do case "$f" in */feedback_finder.jsfx|*/feedback_finder_gfx.jsfx) ff=1 ;; esac; done
  if [ $ff -eq 1 ]; then
    "$build/feedback_finder_test" "$root/DATA/Effects/null_jsfx" | grep -v '^     ' || status=1
  fi
  fs=$chains
  for f in "$@"; do case "$f" in */assisted_feedback_suppressor.jsfx|*/assisted_feedback_suppressor_gfx.jsfx) fs=1 ;; esac; done
  if [ $fs -eq 1 ]; then
    "$build/assisted_feedback_suppressor_test" "$root/DATA/Effects/null_jsfx" | grep -v '^ok ' || status=1
  fi
  ah=$chains
  for f in "$@"; do case "$f" in */ambi_hoa_*.jsfx|*/ambi_rotator*.jsfx) ah=1 ;; esac; done
  if [ $ah -eq 1 ]; then
    "$build/ambi_hoa_test" "$root/DATA/Effects/null_jsfx" | grep -v '^ok ' || status=1
  fi
  rf=$chains
  for f in "$@"; do case "$f" in */riff.jsfx|*/riff_gfx.jsfx) rf=1 ;; esac; done
  if [ $rf -eq 1 ]; then
    "$build/riff_edit_test" "$root/DATA/Effects/null_jsfx" | grep -v '^ok ' || status=1
  fi
  lp=$chains
  for f in "$@"; do case "$f" in */looper.jsfx|*/looper_gfx.jsfx) lp=1 ;; esac; done
  if [ $lp -eq 1 ]; then
    "$build/looper_test" "$root/DATA/Effects/null_jsfx" | grep -v '^ok ' || status=1
  fi
  kf=$chains
  for f in "$@"; do case "$f" in */drum_kit.jsfx|*/drum_kit_gfx.jsfx) kf=1 ;; esac; done
  if [ $kf -eq 1 ]; then
    rm -rf "$build/kit_file"
    python3 "$here/make_kit_file.py" "$build/kit_file" >/dev/null
    "$build/kit_file_test" "$root/DATA/Effects/null_jsfx" "$build/kit_file" | grep -v '^ok ' || status=1
  fi
fi
# the GFX JSFX given with their display code running (the window open), twelve per process; not
# again in a run at other sample rates (it runs at 48 kHz)
gfx=()
for f in "$@"; do case "$f" in */gfx/*_gfx.jsfx) gfx+=("$f") ;; esac; done
if [ ${#gfx[@]} -gt 0 ] && [ -z "${NULL_TEST_RATES:-}" ] && want display; then
  printf '%s\n' "${gfx[@]}" | xargs -P "$(nproc 2>/dev/null || echo 2)" -n 12 "$build/gfx_memory_test" --shared "$here/gfx_shared.txt" | grep -v '^ok ' || status=1
fi
# the presets of the plain JSFX given (the GFX versions carry the same ones), ten plugins per process;
# not again in a run at other sample rates (NULL_TEST_RATES), which tests the same presets at 48 kHz
plain=()
for f in "$@"; do case "$f" in */gfx/*|*/tests/*) ;; *.jsfx) plain+=("$f") ;; esac; done
if [ ${#plain[@]} -gt 0 ] && [ -z "${NULL_TEST_RATES:-}" ] && want display; then
  printf '%s\n' "${plain[@]}" | xargs -P "$(nproc 2>/dev/null || echo 2)" -n 10 "$build/preset_test" "$here/preset_levels.txt" || status=1
fi
# a sample rate change while loaded (REAPER under ext_noinit), plain and GFX, twelve per process; not
# again in a run at other sample rates (it moves 44.1 kHz to 48 kHz)
rated=()
for f in "$@"; do case "$f" in */tests/*) ;; *.jsfx) rated+=("$f") ;; esac; done
if [ ${#rated[@]} -gt 0 ] && [ -z "${NULL_TEST_RATES:-}" ] && want display; then
  printf '%s\n' "${rated[@]}" | xargs -P "$(nproc 2>/dev/null || echo 2)" -n 12 "$build/srate_change_test" | grep -v '^ok ' || status=1
  # Stop and Play start like a fresh instance (REAPER resets the VST3/CLAP there)
  printf '%s\n' "${rated[@]}" | xargs -P "$(nproc 2>/dev/null || echo 2)" -n 12 "$build/transport_reset_test" | grep -v '^ok ' || status=1
  # a block full of MIDI changes nothing that follows (the instruments' MIDI queue stays in its memory)
  printf '%s\n' "${rated[@]}" | xargs -P "$(nproc 2>/dev/null || echo 2)" -n 12 "$build/midi_flood_test" | grep -v '^ok ' || status=1
fi
exit $status
