#!/usr/bin/env bash
# Checks the web version of NULL JSFX:
#   1. web/fx is up to date with DATA/ (node web/tools/build.js --check)
#   2. runtime checks (node --test web/test/*.test.js)
#   3. null test: every translated effect against the JSFX in ysfx, sample by sample
# Builds ysfx (through tests/run.sh's settings), web/test/render_ref.cpp and
# web/test/decode_audio.cpp once.
# Usage: web/test/run.sh [plugin.jsfx ...]
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../.." && pwd)"
build="$root/tests/.build"
ysfx_rev=8077347ccf4115567aed81400281dca57acbb0cc

# the same patched ysfx as tests/run.sh (tests/ysfx_preprocessor.patch)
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
if [ ! -x "$build/render_ref" ] || [ "$here/render_ref.cpp" -nt "$build/render_ref" ] || [ "$build/ysfx/build/libysfx.a" -nt "$build/render_ref" ]; then
  g++ -O2 -std=c++17 -I "$build/ysfx/include" "$here/render_ref.cpp" "$build/ysfx/build/libysfx.a" -lpthread -ldl -o "$build/render_ref"
fi

if [ ! -x "$build/decode_audio" ] || [ "$here/decode_audio.cpp" -nt "$build/decode_audio" ] || [ "$root/native/plugins/sampler/SamplerRead.hpp" -nt "$build/decode_audio" ]; then
  g++ -O2 -std=c++17 "$here/decode_audio.cpp" -o "$build/decode_audio"
fi

node "$root/web/tools/build.js" --check
node --test "$here"/*.test.js
# Sample Keys' Set File plays the converted SFZ test set (tests/.build/sfz-data)
node "$root/tests/sfz_set.js" >/dev/null
# Drum Kit's Kit File plays the test kit of tests/make_kit_file.py (tests/.build/kit-file-data)
rm -rf "$build/kit-file-data"
python3 "$root/tests/make_kit_file.py" "$build/kit-file-data" >/dev/null
node "$here/nulltest.js" "$@"
