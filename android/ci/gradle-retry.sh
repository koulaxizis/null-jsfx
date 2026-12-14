#!/usr/bin/env bash
# Runs ./gradlew with the given arguments (from android/) and runs it again, up to two more
# times, when it failed because Maven Central answered 429 (Too Many Requests): a busy shared
# runner IP, not our build (seen 2026-12-07 and 2026-12-08). A throttled runner can also get
# 404 for files that exist (2026-12-14: kotlin-stdlib 2.3.21, commons-io 2.16.1 "Could not find"
# on repo.maven.apache.org while the same URLs answered 200 elsewhere), so a "Could not find"
# while Gradle resolves its own classpath counts too: a dependency that is really missing still
# fails, after the third try. Each new try waits longer (90 s,
# then 180 s) and downloads only what is still missing from the Gradle cache. Any other failure
# fails at once, so a real build error is never hidden by a retry.
#   android/ci/gradle-retry.sh --no-daemon assembleDebug
# Maven Central itself is reached through Google's mirror of it (ci/maven-mirror.init.gradle.kts).
# NULL JSFX • https://nulljsfx.tech • MIT License
set -uo pipefail
cd "$(dirname "$0")/.."
log=$(mktemp)
trap 'rm -f "$log"' EXIT
for try in 1 2 3; do
  ./gradlew --init-script ci/maven-mirror.init.gradle.kts "$@" 2>&1 | tee "$log"
  code=${PIPESTATUS[0]}
  [ "$code" = 0 ] && exit 0
  if ! grep -q "Received status code 429" "$log" &&
     ! { grep -q "Could not resolve all artifacts for configuration 'classpath'" "$log" &&
         grep -q "Could not find " "$log"; }; then
    exit "$code"
  fi
  [ "$try" = 3 ] && break
  wait=$((90 * try))
  echo "::warning::Maven Central refused downloads (429, or 404 for files that exist); running Gradle again in ${wait} s (try $((try + 1)) of 3)"
  sleep "$wait"
done
echo "::error::Gradle still cannot download its dependencies after three tries"
exit "$code"
