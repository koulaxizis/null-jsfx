#!/usr/bin/env bash
# NULL JSFX VST3/CLAP - one-shot build for local use and GitHub Actions (Linux / macOS / Windows Git Bash).
#
#   scripts/build.sh                    Release build of every plugin, VST3 + CLAP (+ GUI)
#   scripts/build.sh --test             also build and run the JSFX comparison tests (Linux/macOS)
#   scripts/build.sh --plugins "a;b"    only these plugins (folder names in plugins/)
#   scripts/build.sh --build-dir <dir>  build directory (default: native/build)
#   scripts/build.sh --dpf <dir>        use a local DPF checkout instead of fetching the pinned SHA
#   scripts/build.sh --arch <x64|arm64> Windows only: the CPU to build for (default: this computer's)
#
# Output: <build>/bin/null_jsfx_<name>.vst3 and .clap (and .lv2 on Linux), copied to
# native/dist/{VST3,CLAP,LV2}/NULL JSFX/.
set -euo pipefail

here="$(cd "$(dirname "$0")/.." && pwd)"
repo="$(cd "$here/.." && pwd)"
build="$here/build"
tests=OFF
extra=()
arch=""

while [ $# -gt 0 ]; do
  case "$1" in
    --test)      tests=ON ;;
    --plugins)   shift; extra+=("-DNULL_PLUGINS=$1") ;;
    --build-dir) shift; build="$1" ;;
    --dpf)       shift; extra+=("-DFETCHCONTENT_SOURCE_DIR_DPF=$1") ;;
    --arch)      shift; arch="$1" ;;
    *) echo "unknown option: $1" >&2; exit 2 ;;
  esac
  shift
done

case "$(uname -s)" in
  Linux*)               os=linux ;;
  Darwin*)              os=macos ;;
  MINGW*|MSYS*|CYGWIN*) os=windows ;;
  *)                    os=unknown ;;
esac

gen=()
if [ "$os" = windows ]; then
  # Windows on Arm builds ARM64 plugins (DPF puts them in Contents/arm64-win); x64 everywhere else.
  # No -G: CMake takes the newest Visual Studio it finds (2022 on windows-2022, 2026 on
  # windows-11-arm), so a runner image that moves to a new Visual Studio still builds.
  # Git Bash is an x64 program, so on Windows on Arm it runs emulated and sees
  # PROCESSOR_ARCHITECTURE=AMD64: until 2026-12-08 that built x64 plugins into the ARM64
  # package. CI passes --arch; without it the CPU is read the way the Hub reads it
  # (hub/core/src/paths.rs is_arm64: PROCESSOR_IDENTIFIER is "ARMv8 ..." for every process).
  if [ -z "$arch" ]; then
    ids="${PROCESSOR_ARCHITECTURE:-} ${PROCESSOR_ARCHITEW6432:-} ${PROCESSOR_IDENTIFIER:-}"
    case "$(echo "$ids" | tr '[:lower:]' '[:upper:]')" in
      *ARM64*|*\ ARM*) arch=arm64 ;;
      *)               arch=x64 ;;
    esac
  fi
  case "$arch" in
    arm64) gen=(-A ARM64) ;;
    x64)   gen=(-A x64) ;;
    *) echo "unknown --arch: $arch (x64 or arm64)" >&2; exit 2 ;;
  esac
  echo "== Windows plugins for $arch (PROCESSOR_ARCHITECTURE=${PROCESSOR_ARCHITECTURE:-}, PROCESSOR_IDENTIFIER=${PROCESSOR_IDENTIFIER:-})"
  tests=OFF   # the comparison test uses dlopen; the DSP is identical on every OS
elif command -v ninja >/dev/null 2>&1; then
  gen=(-G Ninja)
fi
if [ -n "$arch" ] && [ "$os" != windows ]; then
  echo "--arch is for Windows only; Linux builds for its own CPU and macOS is universal" >&2; exit 2
fi

if [ "$tests" = ON ] && ! cmp -s "$repo/tests/ysfx_preprocessor.patch" "$repo/tests/.build/ysfx/.null_patch"; then
  echo "== building ysfx via tests/run.sh"
  bash "$repo/tests/run.sh" --build-only
fi

# Compiler cache when ccache is installed (Linux/macOS; CI caches it between runs). Set
# NULL_NO_CCACHE=1 for a build without it.
if [ "$os" != windows ] && [ -z "${NULL_NO_CCACHE:-}" ] && command -v ccache >/dev/null 2>&1; then
  extra+=(-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache)
fi

cmake -S "$here" -B "$build" ${gen[@]+"${gen[@]}"} -DCMAKE_BUILD_TYPE=Release -DNULL_TESTS="$tests" ${extra[@]+"${extra[@]}"}
cmake --build "$build" --config Release --parallel

if [ "$tests" = ON ]; then
  # the comparisons are independent processes that only read files: run them on every core
  (cd "$build" && ctest --output-on-failure -C Release --parallel "$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)")
fi

dist="$here/dist"
rm -rf "$dist"
mkdir -p "$dist/VST3/NULL JSFX" "$dist/CLAP/NULL JSFX"
cp -R "$build"/bin/*.vst3 "$dist/VST3/NULL JSFX/"
cp -R "$build"/bin/*.clap "$dist/CLAP/NULL JSFX/"
if compgen -G "$build/bin/*.lv2" >/dev/null; then
  mkdir -p "$dist/LV2/NULL JSFX"
  cp -R "$build"/bin/*.lv2 "$dist/LV2/NULL JSFX/"
fi
if compgen -G "$build/bin/*.component" >/dev/null; then
  mkdir -p "$dist/AU/NULL JSFX"
  # the Audio Units that fail Apple's auval stay out of the package until fixed (au_skip.txt)
  for c in "$build"/bin/*.component; do
    n="$(basename "$c" .component)"
    n="${n#null_jsfx_}"
    # a two-input AU (au_stereo.txt, CMakeLists.txt) takes the plugin's own bundle name
    if [ "${n%_austereo}" != "$n" ]; then
      n="${n%_austereo}"
      cp -R "$c" "$dist/AU/NULL JSFX/null_jsfx_$n.component"
      continue
    fi
    grep -qx "$n" <(sed 's/[[:space:]]*#.*//' "$here/scripts/au_skip.txt") || cp -R "$c" "$dist/AU/NULL JSFX/"
  done
fi
echo "== done: $dist"
