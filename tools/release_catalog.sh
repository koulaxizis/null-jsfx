#!/usr/bin/env bash
# Builds NULL-JSFX-Catalog.json for the release <tag> from its notes, its date and the checksum
# of every asset, and attaches it (replacing the one there). A draft has no publish date yet, so
# its catalog carries today's date until it is built again on publish. Used by hub.yml (job
# catalog) and publish.yml (a release published by a workflow sends no `release` event).
# Needs GH_TOKEN with contents: write and GH_REPO; NOTES may hold the notes already.
# Usage: tools/release_catalog.sh <tag>
set -euo pipefail
TAG="$1"
export GH_REPO="${GH_REPO:-$GITHUB_REPOSITORY}"
cd "$(dirname "$0")/.."
NOTES="${NOTES:-}"
if [ -z "$NOTES" ]; then NOTES="$(gh release view "$TAG" --json body --jq .body)"; fi
printf '%s\n' "$NOTES" > notes.md
date="$(gh release view "$TAG" --json isDraft,publishedAt --jq 'if .isDraft then "" else .publishedAt[:10] end')"
date="${date:-$(date -u +%F)}"
# the list of releases, because releases/tags/<tag> does not find a draft
gh api "repos/$GH_REPO/releases?per_page=30" --jq ".[] | select(.tag_name == \"$TAG\") | .assets[] | {name, digest}" > digests.jsonl
python3 tools/build_catalog.py --version "$TAG" --notes notes.md --date "$date" --digests digests.jsonl --out NULL-JSFX-Catalog.json
for i in 1 2 3 4 5; do gh release upload "$TAG" NULL-JSFX-Catalog.json --clobber && exit 0; sleep $((i * 30)); done
exit 1
