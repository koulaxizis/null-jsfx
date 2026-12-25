#!/usr/bin/env bash
# Checks that the release <version> (draft or published) has the 18 assets every release needs
# (the Android APKs come on top, when the signing secrets are set) and that its JSFX zip carries
# the footer of <version>. Used by release.yml (job check) and publish.yml before publishing.
# Needs GH_TOKEN with contents: write (a draft is invisible to a read-only token) and GH_REPO.
# Usage: tools/release_check.sh <version>
set -euo pipefail
VERSION="$1"
export GH_REPO="${GH_REPO:-$GITHUB_REPOSITORY}"
want="NULL-JSFX-JSFX.zip
NULL-JSFX-Sounds.zip
NULL-JSFX-VST3-CLAP-Windows.zip
NULL-JSFX-VST3-CLAP-macOS.zip
NULL-JSFX-VST3-CLAP-Linux.zip
NULL-JSFX-VST3-CLAP-Windows-ARM64.zip
NULL-JSFX-VST3-CLAP-Linux-ARM64.zip
NULL-JSFX-Installer-Windows.exe
NULL-JSFX-Installer-Linux.sh
NULL-JSFX-Installer-macOS.pkg
NULL-JSFX-Installer-macOS.sh
NULL-JSFX-Installer-Windows-ARM64.exe
NULL-JSFX-Installer-Linux-ARM64.sh
NULL-JSFX-Hub-Windows-Setup.exe
NULL-JSFX-Hub-Linux.AppImage
NULL-JSFX-Hub-Linux.deb
NULL-JSFX-Hub-macOS.dmg
NULL-JSFX-Catalog.json"
have="$(gh release view "$VERSION" --json assets --jq '.assets[].name')"
missing="$(comm -23 <(sort <<<"$want") <(sort <<<"$have"))"
if [ -n "$missing" ]; then
  echo "::error::missing from release $VERSION: $(tr '\n' ' ' <<<"$missing")"; exit 1
fi
dir="$(mktemp -d)"
trap 'rm -rf "$dir"' EXIT
gh release download "$VERSION" --pattern NULL-JSFX-JSFX.zip --dir "$dir"
unzip -p "$dir/NULL-JSFX-JSFX.zip" 'NULL-JSFX-JSFX/null_jsfx/tilt.jsfx' | sed -n 5p | grep -qF "//NULL JSFX v$VERSION " \
  || { echo "::error::the JSFX zip of $VERSION does not carry the v$VERSION footer"; exit 1; }
echo "release $VERSION: all 18 assets, JSFX footer v$VERSION"
