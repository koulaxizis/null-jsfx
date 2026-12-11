#!/usr/bin/env bash
# Runs ./gradlew with the given arguments (from android/) and runs it again, up to two more
# times, when it failed because Maven Central answered 429 (Too Many Requests): a busy shared
# runner IP, not our build (seen 2026-12-07 and 2026-12-08). Each new try waits longer (90 s,
# then 180 s) and downloads only what is still missing from the Gradle cache. Any other failure
# fails at once, so a real build error is never hidden by a retry.
#   android/ci/gradle-retry.sh --no-daemon assembleDebug
# NULL JSFX • https://nulljsfx.tech • MIT License
set -uo pipefail
cd "$(dirname "$0")/.."
log=$(mktemp)
trap 'rm -f "$log"' EXIT
for try in 1 2 3; do
  ./gradlew "$@" 2>&1 | tee "$log"
  code=${PIPESTATUS[0]}
  [ "$code" = 0 ] && exit 0
  if ! grep -q "Received status code 429" "$log"; then exit "$code"; fi
  [ "$try" = 3 ] && break
  wait=$((90 * try))
  echo "::warning::Maven Central answered 429 (Too Many Requests); running Gradle again in ${wait} s (try $((try + 1)) of 3)"
  sleep "$wait"
done
echo "::error::Maven Central still answers 429 after three tries"
exit "$code"
