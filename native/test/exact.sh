#!/usr/bin/env bash
# NULL JSFX - bit-exact check of the native plugins against their JSFX, both in double
# (native/test/exact.cpp, exact_shim.cpp). Report only: it prints one line per plugin.
#
# usage: native/test/exact.sh [--modules] [--exact-params] [--random N] [plugin ...]
#   --modules       the Rack's modules (plugins/rack/modules/<id>.hpp) instead of the plugins
#   --exact-params  hand each plugin the JSFX's double instead of the host's float
#   (other options go to exact.cpp as they are: --random N, --changes 1, --seed S)
#
# Needs ysfx from tests/run.sh --build-only (tests/.build) and DPF at the pinned commit with
# native/third_party/dpf/*.patch (it clones one into native/test/.exact/dpf when none is there).
# Each plugin is built in double: its Plugin.cpp and DPF's plugin core (no wrapper), with
# exact_pre.hpp included first so that `float` means double (system headers come before that).
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
native="$(cd "$here/.." && pwd)"
root="$(cd "$native/.." && pwd)"
work="$here/.exact"
ysfx="$root/tests/.build/ysfx"
mkdir -p "$work/so"

args=()
plugins=()
modules=0
while [ $# -gt 0 ]; do
  case "$1" in
    --modules) modules=1; shift ;;
    --exact-params) args+=(--exact-params 1); shift ;;
    --random|--changes|--seed|--tol) args+=("$1" "$2"); shift 2 ;;
    *) plugins+=("$1"); shift ;;
  esac
done
if [ ${#plugins[@]} -eq 0 ] && [ $modules -eq 1 ]; then
  for f in "$native"/plugins/rack/modules/*.hpp; do plugins+=("$(basename "$f" .hpp)"); done
elif [ ${#plugins[@]} -eq 0 ]; then
  for d in "$native"/plugins/*/; do
    p="$(basename "$d")"
    [ "$p" = rack ] && continue
    [ -f "$d/Plugin.cpp" ] && plugins+=("$p")
  done
fi

[ -f "$ysfx/build/libysfx.a" ] || "$root/tests/run.sh" --build-only >/dev/null

# DPF at the pinned commit, with our patches, and a copy whose float-only overloads keep `float`
sha="$(sed -n 's/^set(DPF_GIT_SHA \([0-9a-f]*\).*/\1/p' "$native/CMakeLists.txt")"
if [ ! -d "$work/dpf" ] || [ "$(cat "$work/dpf.sha" 2>/dev/null)" != "$sha" ]; then
  rm -rf "$work/dpf"
  git clone --quiet https://github.com/DISTRHO/DPF.git "$work/dpf"
  git -C "$work/dpf" checkout --quiet "$sha"
  for p in "$native"/third_party/dpf/*.patch; do git -C "$work/dpf" apply "$p"; done
  rm -rf "$work/dpfx"
  echo "$sha" > "$work/dpf.sha"
fi
if [ ! -d "$work/dpfx" ]; then
  cp -r "$work/dpf/distrho" "$work/dpfx"
  F='__typeof__(1.0f)'
  sed -i "s/explicit String(const float value)/explicit String(const $F value)/" "$work/dpfx/extra/String.hpp"
  sed -i -E "s/^( *)float (getFixedAndNormalizedValue|getUnnormalizedValue)\(const float value\)/\1$F \2(const $F value)/" "$work/dpfx/DistrhoDetails.hpp"
  sed -i "s/^void snprintf_f32(char\* const dst, const float value/void snprintf_f32(char* const dst, const $F value/" "$work/dpfx/src/DistrhoPluginInternal.hpp"
fi

if [ ! -x "$work/exact" ] || [ "$here/exact.cpp" -nt "$work/exact" ] || [ "$here/compare.cpp" -nt "$work/exact" ]; then
  g++ -O2 -std=c++17 -I "$ysfx/include" "$here/exact.cpp" "$ysfx/build/libysfx.a" -lpthread -ldl -o "$work/exact"
fi

if [ $modules -eq 1 ]; then
  # every module, as native/CMakeLists.txt lists them (generated/NullModules.hpp), in double
  mkdir -p "$work/gen"
  {
    echo "#pragma once"
    for f in "$native"/plugins/rack/modules/*.hpp; do echo "#include \"$f\""; done
    echo "namespace nullrack {"
    echo "static const nulljsfx::ModuleDesc* const kModules[] = {"
    for f in "$native"/plugins/rack/modules/*.hpp; do echo "    &nullrack::$(basename "$f" .hpp)::kDesc,"; done
    echo "};"
    echo "static constexpr uint32_t kNumModules = sizeof(kModules) / sizeof(kModules[0]);"
    echo "}"
  } > "$work/gen/NullModules.hpp"
  so="$work/so/modules.so"
  newest="$(ls -t "$native"/plugins/*/*.hpp "$native"/plugins/rack/modules/*.hpp "$native"/common/*.hpp "$here/exact_module_shim.cpp" "$here/exact_pre.hpp" | head -1 || true)"
  if [ ! -f "$so" ] || [ "$newest" -nt "$so" ]; then
    g++ -DNX_DRFLAC=1 -O2 -std=c++17 -fPIC -shared -fvisibility=hidden -include "$here/exact_pre.hpp" -DNULL_NO_UI=1 \
      -I "$work/gen" -I "$native/common" -I "$work/dpfx" -I "$work/dpfx/src" -DNULL_JSFX_VERSION_MAJOR=0 -DNULL_JSFX_VERSION_MINOR=0 -DNULL_JSFX_VERSION_PATCH=0 -I "$native/plugins/rack" -I "$native/plugins/sampler" "$here/exact_module_shim.cpp" -o "$so"
  fi
  run_mod() {
    local m="$1"; shift
    local out
    out="$("$work/exact" "$root/DATA/Effects/null_jsfx/$m.jsfx" "module:$m=$work/so/modules.so" --quiet 1 "$@" 2>&1 | tail -1 || true)"
    printf '%-24s %s\n' "$m" "$out"
  }
  export -f run_mod
  export work root
  printf '%s\n' "${plugins[@]}" | xargs -P "$(nproc 2>/dev/null || echo 2)" -I{} bash -c 'run_mod {} "$@"' _ ${args[@]+"${args[@]}"} | sort
  exit 0
fi

ver="$(sed -n 's/^project(.* VERSION \([0-9.]*\).*/\1/p' "$native/CMakeLists.txt")"
IFS=. read -r vmaj vmin vpat _ <<< "$ver.0.0"
build_one() {
  local p="$1" so="$work/so/$1.so"
  local newest
  newest="$(ls -t "$native/plugins/$p"/* "$native"/common/*.hpp "$here/exact_shim.cpp" "$here/exact_pre.hpp" | head -1 || true)"
  local extra=""
  grep -qs SamplerRead "$native/plugins/$p"/*.hpp "$native/plugins/$p/Plugin.cpp" && extra="-DNX_DRFLAC=1"
  if [ ! -f "$so" ] || [ "$newest" -nt "$so" ]; then
    g++ $extra -O2 -std=c++17 -fPIC -shared -fvisibility=hidden -include "$here/exact_pre.hpp" -DNULL_NO_UI=1 \
      -DNULL_JSFX_VERSION_MAJOR="$vmaj" -DNULL_JSFX_VERSION_MINOR="$vmin" -DNULL_JSFX_VERSION_PATCH="${vpat:-0}" \
      -DDISTRHO_PLUGIN_TARGET_STATIC=1 -I "$native/plugins/$p" -I "$native/common" -I "$work/dpfx" -I "$work/dpfx/src" \
      "$here/exact_shim.cpp" "$native/plugins/$p/Plugin.cpp" -o "$so" 2> "$work/so/$p.log" || { echo "$p BUILD FAILED (see $work/so/$p.log)"; return 0; }
  fi
}
export -f build_one
export work native here vmaj vmin vpat
printf '%s\n' "${plugins[@]}" | xargs -P "$(nproc 2>/dev/null || echo 2)" -I{} bash -c 'build_one {}'

run_one() {
  local p="$1"; shift
  [ -f "$work/so/$p.so" ] || return 0
  local out
  out="$("$work/exact" "$root/DATA/Effects/null_jsfx/$p.jsfx" "$work/so/$p.so" --quiet 1 "$@" 2>&1 | tail -1 || true)"
  printf '%-24s %s\n' "$p" "$out"
}
export -f run_one
export root
printf '%s\n' "${plugins[@]}" | xargs -P "$(nproc 2>/dev/null || echo 2)" -I{} bash -c 'run_one {} "$@"' _ ${args[@]+"${args[@]}"} | sort
