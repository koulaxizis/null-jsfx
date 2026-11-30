#!/usr/bin/env bash
# Opens plugin pages in the Linux AppImage of the Hub under a virtual X server, the way issue #215
# crashed it (Arch Linux without gst-plugins-good: a click on a plugin card set up the page's
# video and demo, and WebKit's web process died for want of GStreamer's autoaudiosink). The Hub
# and its web process must stay alive, each page must open, and WebKit must not miss its audio
# output. The catalog comes from this checkout and is served locally.
# Usage: hub/tests/appimage_page.sh <NULL-JSFX-Hub-Linux.AppImage> [screenshot dir]
# Needs Xvfb, xdotool, ImageMagick (import, compare) and python3.
set -euo pipefail
app="$(realpath "$1")"
root="$(cd "$(dirname "$0")/../.." && pwd)"
shots="${2:-}"
work="$(mktemp -d)"
[ -n "$shots" ] && mkdir -p "$shots"
pids=()
cleanup() { for p in "${pids[@]}"; do kill "$p" 2>/dev/null || true; done; pkill -f WebKitWebProcess 2>/dev/null || true; rm -rf "$work"; }
trap cleanup EXIT

# the catalog: Air (presentation video) and Amp Simulator (video and demo) are the first two cards
# at the Hub's own version, so no "new Hub" notice moves the cards
version="$(sed -n 's/^version = "\(.*\)"/\1/p' "$root/hub/Cargo.toml" | head -n 1)"
python3 "$root/tools/build_catalog.py" --version "$version" --out "$work/catalog.json" >/dev/null
port=8766
python3 - "$work/catalog.json" "$port" <<'PY' &
import http.server, sys
cat = open(sys.argv[1], 'rb').read()
class H(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        ok = self.path.endswith('/NULL-JSFX-Catalog.json')
        self.send_response(200 if ok else 404)
        self.send_header('Content-Length', str(len(cat) if ok else 0)); self.end_headers()
        if ok: self.wfile.write(cat)
    def log_message(self, *a): pass
http.server.HTTPServer(('127.0.0.1', int(sys.argv[2])), H).serve_forever()
PY
pids+=($!)

export DISPLAY=:91
Xvfb "$DISPLAY" -screen 0 1400x900x24 >/dev/null 2>&1 &
pids+=($!)
sleep 2

export APPIMAGE_EXTRACT_AND_RUN=1 NULL_JSFX_HUB_DATA="$work/data" NULL_JSFX_HUB_RELEASES="http://127.0.0.1:$port"
log="$work/hub.log"
"$app" >"$log" 2>&1 &
hub=$!
pids+=($hub)

# the number of pixels `compare -metric AE` reports: ImageMagick 6 prints "873023", 7 prints
# "79586.3 (0.0632)" or "79591 (0.0632)"
pixels() { local d="$(compare -metric AE "$1" "$2" null: 2>&1 || true)"; d="${d%% *}"; echo "${d%%.*}"; }

fail() {
  echo "FAIL $*" >&2
  echo "--- the Hub's output:" >&2
  grep -v 'WebLoaderStrategy\|WebKit encountered an internal error' "$log" >&2 || true
  [ -n "$shots" ] && import -window root "$shots/failed.png" 2>/dev/null || true
  exit 1
}
alive() {
  kill -0 "$hub" 2>/dev/null || fail "the Hub quit $1"
  pgrep -f WebKitWebProcess >/dev/null || fail "WebKit's web process died $1"
}

win="$(timeout 90 xdotool search --sync --onlyvisible --name '^NULL JSFX Hub$' | head -n 1)" || fail "no Hub window"
sleep 12   # the catalog and the cards
alive "at start"
import -window root "$work/list.png"
[ -n "$shots" ] && cp "$work/list.png" "$shots/hub-list.png"

n=0
for card in "Air:380" "Amp Simulator:695"; do
  name="${card%%:*}" x="${card##*:}"
  n=$((n + 1))
  xdotool mousemove --window "$win" "$x" 240 click 1
  sleep 8
  alive "after opening $name"
  import -window root "$work/page$n.png"
  [ -n "$shots" ] && cp "$work/page$n.png" "$shots/hub-page-$n.png"
  diff="$(pixels "$work/list.png" "$work/page$n.png")"
  [ "$diff" -gt 20000 ] 2>/dev/null || fail "the page of $name did not open ($diff pixels changed)"
  if [ "$n" -gt 1 ]; then
    other="$(pixels "$work/page$((n - 1)).png" "$work/page$n.png")"
    [ "$other" -gt 2000 ] 2>/dev/null || fail "the page of $name looks like the one before ($other pixels changed)"
  fi
  echo "ok   the page of $name opened ($diff pixels changed) and the Hub runs"
  if [ "$name" = "Amp Simulator" ]; then
    # its demo's Play button: GStreamer starts for real (online it plays, offline it fails quietly)
    xdotool mousemove --window "$win" 680 684 click 1
    sleep 6
    alive "after playing the demo of $name"
    [ -n "$shots" ] && import -window root "$shots/hub-demo.png"
    echo "ok   the demo of $name was started and the Hub runs"
  fi
  xdotool key Escape
  sleep 2
done

if grep -q "autoaudiosink not found" "$log"; then fail "WebKit did not find GStreamer's autoaudiosink"; fi
# the AppImage brings its own GStreamer plugins, so the Hub must not have turned media off
if grep -q "plugin pages open without video and demo" "$log"; then fail "the AppImage found no GStreamer audio output of its own"; fi
echo "ok   WebKit found its audio output"
alive "at the end"
echo "all checks passed"
