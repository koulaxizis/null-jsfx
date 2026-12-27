#!/usr/bin/env bash
# Renders the interface of every GFX JSFX to assets/img/gfx/<name>.png for the website guides
# at twice the @gfx size. One Slider plugins get the slider a little past its default so the
# display shows something; plugins with several sliders render at their defaults. Run it after
# adding or changing a GFX plugin, then tools/build_site.py.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
render="$root/tests/.build/gfx_render"
[ -x "$render" ] || "$root/tools/gfx_render/build.sh"
mkdir -p "$root/assets/img/gfx"
for f in "$root"/DATA/Effects/null_jsfx/gfx/*_gfx.jsfx; do
  name="$(basename "$f" _gfx.jsfx)"
  read -r gw gh < <(grep -m1 '^@gfx' "$f" | awk '{print $2, $3}')
  if [ "$name" = null_test ]; then
    # the main is the sidechain 37 samples later at -6 dB, plus noise at about -70 dB
    NULL_GFX_SIDECHAIN="37 0.5 0.0003" "$render" "$f" "$root/assets/img/gfx/$name.png" $(( gw * 2 )) $(( gh * 2 )) >/dev/null
    echo "$name (defaults, with a sidechain)"
    continue
  fi
  if [ "$name" = spectral_edit ]; then
    # three edits in its @serialize state (a cut, a deep cut, a boost), the transport playing
    # 5 s from 0 so the spectrogram fills
    NULL_GFX_STATE="1313 1 3  1 0 1 0.5 150 900 -18  2 0.25 3 0 3000 9000 -30  3 0.5 4 0.25 400 2500 6" \
      NULL_GFX_PLAY="0 940" "$render" "$f" "$root/assets/img/gfx/$name.png" $(( gw * 2 )) $(( gh * 2 )) >/dev/null
    echo "$name (three edits, playing)"
    continue
  fi
  if [ "$name" = feedback_finder ]; then
    # the synthetic ring-out of tests/feedback_finder_test (talk, a steady ring at 315 Hz and a
    # growing one at 1250 Hz), 10 s at 48 kHz
    wav="$(mktemp --suffix=.wav)"
    [ -x "$root/tests/.build/feedback_finder_test" ] || "$root/tests/run.sh" --build-only
    "$root/tests/.build/feedback_finder_test" "$root/DATA/Effects/null_jsfx" --wav "$wav" >/dev/null
    NULL_GFX_WAV="$wav" "$render" "$f" "$root/assets/img/gfx/$name.png" $(( gw * 2 )) $(( gh * 2 )) >/dev/null
    rm -f "$wav"
    echo "$name (a ring-out)"
    continue
  fi
  if [ "$name" = assisted_feedback_suppressor ]; then
    # a voice with three rings that grow (tests/assisted_feedback_suppressor_test --wav), 10 s at
    # 48 kHz, Live On: the live notches catch them
    wav="$(mktemp --suffix=.wav)"
    [ -x "$root/tests/.build/assisted_feedback_suppressor_test" ] || "$root/tests/run.sh" --build-only
    "$root/tests/.build/assisted_feedback_suppressor_test" "$root/DATA/Effects/null_jsfx" --wav "$wav" >/dev/null
    NULL_GFX_WAV="$wav" "$render" "$f" "$root/assets/img/gfx/$name.png" $(( gw * 2 )) $(( gh * 2 )) >/dev/null
    rm -f "$wav"
    echo "$name (rings caught)"
    continue
  fi
  if [ "$name" = looper ]; then
    # Mode Record, so the waveform of the 1.2 s the renderer plays shows as it is recorded
    "$render" "$f" "$root/assets/img/gfx/$name.png" $(( gw * 2 )) $(( gh * 2 )) 1 >/dev/null
    echo "$name (recording)"
    continue
  fi
  if [ "$(grep -c '^slider[0-9]*:' "$f")" -gt 1 ]; then
    "$render" "$f" "$root/assets/img/gfx/$name.png" $(( gw * 2 )) $(( gh * 2 )) >/dev/null
    echo "$name (defaults)"
    continue
  fi
  value="$(grep -m1 '^slider1:' "$f" | sed -E 's/^slider1:([-0-9.]+)<([-0-9.]+),([-0-9.]+).*/\1 \2 \3/' |
           awk '{ v = $1 + ($3 - $2) * 0.35; if (v > $3) v = $3; print v }')"
  "$render" "$f" "$root/assets/img/gfx/$name.png" 720 480 "$value" >/dev/null
  echo "$name ($value)"
done
