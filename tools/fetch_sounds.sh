#!/usr/bin/env bash
# Fetches the NULL JSFX Sounds (github.com/koulaxizis/null-jsfx-sounds) at the commit in
# sounds.lock into DATA/Data/null_jsfx_kits and DATA/Data/null_jsfx_keys, where the tests (ysfx
# finds DATA/Data as REAPER's Data folder) and the packages read them. DATA/Data is not committed.
#   tools/fetch_sounds.sh [--force]
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
commit="$(grep -v '^#' "$root/sounds.lock" | head -1)"
cache="$root/.sounds"
data="$root/DATA/Data"
if [ "${1:-}" = "--force" ] || [ ! -f "$cache/.commit" ] || [ "$(cat "$cache/.commit")" != "$commit" ]; then
  rm -rf "$cache"
  git init -q "$cache"
  git -C "$cache" remote add origin https://github.com/koulaxizis/null-jsfx-sounds
  git -C "$cache" fetch -q --depth 1 origin "$commit"
  git -C "$cache" checkout -q FETCH_HEAD
  echo "$commit" > "$cache/.commit"
fi
mkdir -p "$data"
for kind in kits keys; do
  rm -rf "$data/null_jsfx_$kind"
  if [ -d "$cache/sets/$kind" ]; then
    mkdir -p "$data/null_jsfx_$kind"
    cp "$cache/sets/$kind"/*.flac "$cache/sets/$kind"/*.txt "$data/null_jsfx_$kind/"
  fi
done
for kind in kits keys; do
  if [ -d "$data/null_jsfx_$kind" ]; then cp "$cache/CREDITS.md" "$data/null_jsfx_$kind/CREDITS.md"; fi
done
echo "NULL JSFX Sounds ${commit:0:12} in DATA/Data"
