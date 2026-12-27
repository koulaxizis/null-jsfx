#!/usr/bin/env bash
# NULL JSFX @@VERSION@@ installer for @@OS@@: pick the formats (JSFX, JSFX GFX, VST3, CLAP, LV2 or AU),
# the plugins (all, by group or one by one) and the extras, and it copies them where REAPER and
# your DAW look for them. The packages ride along at the end of this file.
#
#   bash NULL-JSFX-Installer-@@OS@@@@SUFFIX@@.sh               asks what to install (opened from the file
#                                                    manager it asks in windows: zenity or kdialog)
#   bash NULL-JSFX-Installer-@@OS@@@@SUFFIX@@.sh --help        all options (installing without questions too)
#   bash NULL-JSFX-Installer-@@OS@@@@SUFFIX@@.sh --uninstall   removes what it installed
#
# Free and open source (MIT), https://nulljsfx.tech
# Made by tools/build_installer.py from installer/unix/install.sh; works with bash 3.2 (macOS) too.
set -eu

VERSION='@@VERSION@@'
TARGET_OS='@@OS@@'
TARGET_ARCH='@@ARCH@@'   # x86_64 or aarch64 on Linux; empty for macOS (universal)
STUDIO='https://useoros.online/studio/'

# stem|name|group|has GFX|has VST3/CLAP
PLUGINS='@@PLUGINS@@'

# folder|file|plugins it uses
CHAINS='@@CHAINS@@'

# the lines that start the remote's bridge with REAPER, for Scripts/__startup.lua (remote/startup.lua)
STARTUP='@@STARTUP@@'
# the lines that put the plugins' REAPER actions in the action list, for Scripts/__startup.lua
# while REAPER's Scripts/null_jsfx holds one (installer/actions_startup.lua, Bible B41)
ACTIONS_STARTUP='@@ACTIONS_STARTUP@@'

# the sounds of Drum Kit and Sample Keys: the release's NULL-JSFX-Sounds.zip and its SHA-256
# (empty for a build that is not a release), and the plugins that read them
SOUNDS_URL='@@SOUNDS_URL@@'
SOUNDS_SHA256='@@SOUNDS_SHA256@@'
SOUND_PLUGINS='@@SOUND_PLUGINS@@'

GROUP_KEYS='one-slider essentials advanced assisted instruments midi'
FORMAT_KEYS='jsfx gfx vst3 clap'
EXTRA_KEYS='chains rack remote fonts sounds'

case "$TARGET_OS" in
  macOS)
    REAPER_DIR="$HOME/Library/Application Support/REAPER"
    VST3_DIR="$HOME/Library/Audio/Plug-Ins/VST3"
    CLAP_DIR="$HOME/Library/Audio/Plug-Ins/CLAP"
    # the Audio Units go straight into Components, where Logic and auval look, not into a subfolder
    AU_DIR="$HOME/Library/Audio/Plug-Ins/Components"
    FORMAT_KEYS="$FORMAT_KEYS au"    # Audio Units are built for macOS only
    FONT_DIR="$HOME/Library/Fonts"
    DATA_DIR="$HOME/Library/Application Support/NULL JSFX"
    ;;
  *)
    REAPER_DIR="${XDG_CONFIG_HOME:-$HOME/.config}/REAPER"
    VST3_DIR="$HOME/.vst3"
    CLAP_DIR="$HOME/.clap"
    LV2_DIR="$HOME/.lv2"
    FORMAT_KEYS="$FORMAT_KEYS lv2"   # LV2 is built for Linux only
    FONT_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/fonts"
    DATA_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/null-jsfx"
    ;;
esac

FORMATS='' GROUPS_SEL='' PICKS='' EXTRAS='' SOUNDS_ZIP=''
formats_set=0 plugins_set=0 extras_set=0 reaper_set=0
yes=0 uninstall=0 force=0

say() { printf '%s\n' "$*"; }
gui=''
die() {
  printf 'NULL JSFX installer: %s\n' "$*" >&2
  if [ -n "$gui" ]; then dialog error "$*"; fi
  exit 1
}
has() { case " $1 " in *" $2 "*) return 0 ;; esac; return 1; }
lower() { printf '%s' "$1" | tr 'A-Z_,' 'a-z- '; }

usage() {
  fmts="$(echo $FORMAT_KEYS | sed 's/ /, /g')" os_dir=''
  [ -n "${LV2_DIR:-}" ] && os_dir="
  --lv2-dir DIR     default: $LV2_DIR"
  [ -n "${AU_DIR:-}" ] && os_dir="
  --au-dir DIR      default: $AU_DIR"
  cat <<EOF
NULL JSFX $VERSION installer for $TARGET_OS

Without options it asks what to install. With any of these it asks only about the rest,
and with --yes it asks nothing (everything not given is installed in full, but the tablet
remote only when asked for: --extras remote or --all).

  --formats LIST    $fmts or all       e.g. --formats vst3,clap
  --groups LIST     one-slider, essentials, advanced, assisted, instruments, midi or all
  --plugins LIST    single plugins, e.g. --plugins tilt,delay,parametric-eq (see --list)
  --extras LIST     chains (REAPER FX chains and Style Kit track templates), rack
                    (Rack VST3/CLAP), remote (tablet remote for REAPER), fonts
                    (Noto Sans for the GFX look), sounds (the
                    kits and instruments of Drum Kit and Sample Keys, about 300 MB,
                    downloaded), all or none
  --sounds-zip FILE NULL-JSFX-Sounds.zip already downloaded (else the one next to this
                    installer, else the download)
  --all             everything
  --reaper DIR      REAPER resource folder (default: $REAPER_DIR)
  --vst3-dir DIR    default: $VST3_DIR
  --clap-dir DIR    default: $CLAP_DIR$os_dir
  -y, --yes         no questions
  --list            list the plugins and their groups
  --uninstall       remove everything this installer put on this computer
  -h, --help        this text

The same effects run in your browser, nothing to install: orOS Studio web plugins,
$STUDIO
EOF
}

plugin_rows() { printf '%s\n' "$PLUGINS"; }

list_plugins() {
  for g in $GROUP_KEYS; do
    say "$(group_title "$g"):"
    plugin_rows | while IFS='|' read -r stem name group gfx native; do
      if [ "$group" = "$g" ]; then printf '  %-22s %s\n' "$(lower "$stem")" "$name"; fi
    done
  done
  return 0
}

group_title() {
  case "$1" in one-slider) say "One Slider" ;; essentials) say "Essentials" ;; advanced) say "Advanced" ;; assisted) say "Assisted" ;; instruments) say "Instruments" ;; midi) say "MIDI" ;; esac
}
group_count() { plugin_rows | awk -F'|' -v g="$1" '$3 == g' | wc -l | tr -d ' '; }

# --- options -------------------------------------------------------------------------------
need_arg() { [ $# -ge 2 ] || die "$1 needs a value (see --help)"; }
while [ $# -gt 0 ]; do
  case "$1" in
    --formats) need_arg "$@"; FORMATS="$(lower "$2")"; formats_set=1; shift ;;
    --groups)  need_arg "$@"; GROUPS_SEL="$GROUPS_SEL $(lower "$2")"; plugins_set=1; shift ;;
    --plugins) need_arg "$@"; PICKS="$PICKS $(lower "$2")"; plugins_set=1; shift ;;
    --extras)  need_arg "$@"; EXTRAS="$(lower "$2")"; extras_set=1; shift ;;
    --all) FORMATS=all GROUPS_SEL=all EXTRAS=all; formats_set=1 plugins_set=1 extras_set=1 ;;
    --reaper)   need_arg "$@"; REAPER_DIR="$2"; reaper_set=1; shift ;;
    --vst3-dir) need_arg "$@"; VST3_DIR="$2"; shift ;;
    --clap-dir) need_arg "$@"; CLAP_DIR="$2"; shift ;;
    --lv2-dir)  need_arg "$@"; LV2_DIR="$2"; shift ;;
    --au-dir)   need_arg "$@"; AU_DIR="$2"; shift ;;
    --sounds-zip) need_arg "$@"; SOUNDS_ZIP="$2"; shift ;;
    -y|--yes) yes=1 ;;
    --uninstall) uninstall=1 ;;
    --force) force=1 ;;
    --list) list_plugins; exit 0 ;;
    -h|--help) usage; exit 0 ;;
    *) die "unknown option: $1 (see --help)" ;;
  esac
  shift
done

MANIFEST="$DATA_DIR/installed.txt"
STARTUP_NOTE="$DATA_DIR/startup.txt"  # the __startup.lua our lines went into

# startup_strip FILE [NAME]: prints FILE without our block NAME (BEGIN to END NULL JSFX NAME: Remote
# or Actions), or without both when NAME is not given
startup_strip() {
  awk -v b="^-- BEGIN NULL JSFX ${2:-(Remote|Actions)}" -v e="^-- END NULL JSFX ${2:-(Remote|Actions)}" \
    '$0 ~ b { s = 1 } !s { print } $0 ~ e { s = 0 }' "$1"
}

# startup_put FILE NAME TEXT: our block NAME (TEXT) at the end of FILE, after the user's own lines,
# which stay as they are (a block from before is replaced)
startup_put() {
  mkdir -p "$(dirname "$1")"
  if [ -f "$1" ]; then startup_strip "$1" "$2" > "$tmp/startup"; else : > "$tmp/startup"; fi
  if [ -s "$tmp/startup" ] && [ -n "$(tail -c 1 "$tmp/startup")" ]; then echo >> "$tmp/startup"; fi
  printf '%s\n' "$3" >> "$tmp/startup"
  cp "$tmp/startup" "$1"
  printf '%s\n' "$1" > "$STARTUP_NOTE"
}

# startup_out FILE: takes our blocks out of FILE, and FILE too when nothing else is left in it
startup_out() {
  [ -f "$1" ] || return 0
  startup_strip "$1" > "$1.null-jsfx"
  if grep -q '[^[:space:]]' "$1.null-jsfx"; then mv "$1.null-jsfx" "$1"; else rm -f "$1.null-jsfx" "$1"; fi
}

# --- uninstall -----------------------------------------------------------------------------
if [ "$uninstall" = 1 ]; then
  [ -f "$MANIFEST" ] || die "nothing to remove: no $MANIFEST"
  n=0
  while IFS= read -r path; do
    [ -n "$path" ] || continue
    if [ -e "$path" ] || [ -L "$path" ]; then rm -rf "$path"; n=$((n + 1)); fi
  done < "$MANIFEST"
  if [ -f "$STARTUP_NOTE" ]; then startup_out "$(cat "$STARTUP_NOTE")"; rm -f "$STARTUP_NOTE"; fi
  for d in "$REAPER_DIR/Effects/null_jsfx/gfx" "$REAPER_DIR/Effects/null_jsfx" "$REAPER_DIR/Scripts/null_jsfx" \
           "$REAPER_DIR/FXChains/NULL JSFX" "$REAPER_DIR/FXChains/NULL JSFX GFX" \
           "$REAPER_DIR/TrackTemplates/NULL JSFX" "$REAPER_DIR/TrackTemplates/NULL JSFX GFX" \
           "$VST3_DIR/NULL JSFX" "$CLAP_DIR/NULL JSFX" ${LV2_DIR:+"$LV2_DIR/NULL JSFX"} \
           "$REAPER_DIR/Data/null_jsfx_kits" "$REAPER_DIR/Data/null_jsfx_keys"; do
    rmdir "$d" 2>/dev/null || true
  done
  rm -f "$MANIFEST" "$DATA_DIR/INSTALL.txt" "$DATA_DIR/Remote-INSTALL.txt" "$DATA_DIR/LICENSE.md" "$DATA_DIR/THIRD_PARTY_NOTICES.md"
  rmdir "$DATA_DIR" 2>/dev/null || true
  say "Removed $n NULL JSFX items."
  exit 0
fi

case "$(uname -s)" in Darwin) host=macOS ;; Linux) host=Linux ;; *) host="$(uname -s)" ;; esac
if [ "$host" != "$TARGET_OS" ] && [ "$force" = 0 ]; then
  die "this is the $TARGET_OS installer and this computer runs $host. Download the one for $host from https://nulljsfx.tech (or add --force)."
fi
# the VST3, CLAP, LV2 and AU plugins load only on the CPU they were built for
cpu="$(uname -m)"
case "$cpu" in arm64) cpu=aarch64 ;; amd64) cpu=x86_64 ;; esac
if [ -n "$TARGET_ARCH" ] && [ "$cpu" != "$TARGET_ARCH" ] && [ "$force" = 0 ]; then
  case "$cpu" in aarch64) other='the Linux ARM64 installer' ;; *) other='the Linux installer (x86_64)' ;; esac
  die "this installer holds $TARGET_ARCH plugins and this computer is $cpu. Download $other from https://nulljsfx.tech (or add --force)."
fi

# --- questions -----------------------------------------------------------------------------
interactive=0
if [ "$yes" = 0 ] && [ -t 0 ]; then interactive=1; fi

# opened from the file manager (no terminal): ask in windows, or else open a terminal
if [ "$yes" = 0 ] && [ "$interactive" = 0 ] && [ "$formats_set$plugins_set$extras_set" != 111 ] &&
   { [ -n "${DISPLAY:-}" ] || [ -n "${WAYLAND_DISPLAY:-}" ]; }; then
  if command -v zenity >/dev/null 2>&1; then gui=zenity
  elif command -v kdialog >/dev/null 2>&1; then gui=kdialog
  elif [ -z "${NULL_JSFX_TERMINAL:-}" ]; then
    export NULL_JSFX_TERMINAL=1
    for t in x-terminal-emulator gnome-terminal konsole xfce4-terminal xterm; do
      command -v "$t" >/dev/null 2>&1 || continue
      case "$t" in gnome-terminal) exec "$t" -- bash "$0" "$@" ;; *) exec "$t" -e bash "$0" "$@" ;; esac
    done
  fi
fi
if [ -n "$gui" ]; then interactive=1; fi
[ "$yes" = 1 ] || [ "$interactive" = 1 ] || [ "$formats_set$plugins_set$extras_set" = 111 ] ||
  die "no terminal to ask in: give --yes or the choices (see --help)"

# dialog KIND TEXT [DEFAULT]: info, error, question (yes = exit 0) or entry (prints the answer)
dialog() {
  kind="$1" text="$2" title="NULL JSFX $VERSION"
  if [ "$gui" = kdialog ]; then
    case "$kind" in
      info) kdialog --title "$title" --msgbox "$text" ;;
      error) kdialog --title "$title" --error "$text" ;;
      question) kdialog --title "$title" --yesno "$text" ;;
      entry) kdialog --title "$title" --inputbox "$text" "$3" ;;
    esac
  else
    case "$kind" in
      info) zenity --info --title="$title" --no-markup --width=560 --text="$text" ;;
      error) zenity --error --title="$title" --no-markup --width=480 --text="$text" ;;
      question) zenity --question --title="$title" --no-markup --width=480 --ok-label=Install --cancel-label=Cancel --text="$text" ;;
      entry) zenity --entry --title="$title" --width=560 --text="$text" --entry-text="$3" ;;
    esac
  fi
}

use_whiptail=0
if [ "$interactive" = 1 ] && command -v whiptail >/dev/null 2>&1 && [ -n "${TERM:-}" ] && [ "${TERM:-}" != dumb ]; then
  use_whiptail=1
fi

# checklist TITLE TEXT DEFAULT_ON key label [key label...]: prints the chosen keys
checklist() {
  title="$1" text="$2" on="$3"; shift 3
  if [ -n "$gui" ]; then
    args=() n=0
    while [ $# -gt 0 ]; do
      state=off; if has "$on" "$1" || [ "$on" = all ]; then state=on; fi
      if [ "$gui" = kdialog ]; then args+=("$1" "$2" "$state")
      elif [ "$state" = on ]; then args+=(TRUE "$1" "$2")
      else args+=(FALSE "$1" "$2"); fi
      n=$((n + 1)); shift 2
    done
    rows=$n; [ $rows -gt 14 ] && rows=14
    if [ "$gui" = kdialog ]; then
      out="$(kdialog --title "NULL JSFX $VERSION: $title" --separate-output --checklist "$text" "${args[@]}")" || die "cancelled"
    else
      out="$(zenity --list --checklist --title="NULL JSFX $VERSION: $title" --text="$text" --width=600 \
        --height=$((rows * 32 + 180)) --column="" --column=key --column="$title" --hide-column=2 --print-column=2 \
        --separator=' ' "${args[@]}")" || die "cancelled"
    fi
    printf '%s ' $(printf '%s' "$out" | tr -d '"')
    return 0
  fi
  if [ "$use_whiptail" = 1 ]; then
    n=0
    args=()
    while [ $# -gt 0 ]; do
      state=OFF; if has "$on" "$1" || [ "$on" = all ]; then state=ON; fi
      args+=("$1" "$2" "$state"); n=$((n + 1)); shift 2
    done
    rows=$n; [ $rows -gt 16 ] && rows=16
    out="$(whiptail --title "NULL JSFX $VERSION: $title" --separate-output \
      --checklist "$text (space toggles, Enter confirms)" $((rows + 9)) 74 $rows "${args[@]}" 3>&1 1>&2 2>&3)" ||
      die "cancelled"
    printf '%s\n' "$out" | tr '\n' ' '
    return 0
  fi
  {
    say ""
    say "$title"
    say "$text"
    keys=() i=0
    while [ $# -gt 0 ]; do
      i=$((i + 1)); keys+=("$1")
      mark=' '; if has "$on" "$1" || [ "$on" = all ]; then mark='x'; fi
      printf '  %2d [%s] %s\n' "$i" "$mark" "$2"; shift 2
    done
    printf 'Numbers to install, e.g. "1 3" or "2-5" (Enter keeps the [x] ones, 0 = none): '
  } >&2
  read -r answer || answer=''
  if [ -z "$answer" ]; then
    for k in "${keys[@]}"; do if has "$on" "$k" || [ "$on" = all ]; then printf '%s ' "$k"; fi; done
    return 0
  fi
  for tok in $(printf '%s' "$answer" | tr ',' ' '); do
    case "$tok" in
      0) ;;
      *-*) a="${tok%-*}" b="${tok#*-}"
           case "$a$b" in *[!0-9]*|'') die "not a number range: $tok" ;; esac
           j=$a; while [ "$j" -le "$b" ]; do
             [ "$j" -ge 1 ] && [ "$j" -le "$i" ] && printf '%s ' "${keys[$((j - 1))]}"; j=$((j + 1)); done ;;
      *[!0-9]*) die "not a number: $tok" ;;
      *) [ "$tok" -ge 1 ] && [ "$tok" -le "$i" ] || die "no choice $tok"
         printf '%s ' "${keys[$((tok - 1))]}" ;;
    esac
  done
}

if [ "$interactive" = 1 ] && [ -z "$gui" ]; then
  say "NULL JSFX $VERSION for $TARGET_OS: free audio plugins, AUDIO WITHOUT NOISE."
  say "Want to try them first? They also run in your browser as web plugins in orOS Studio: $STUDIO"
fi

if [ "$formats_set" = 0 ]; then
  if [ "$interactive" = 1 ]; then
    fmts=(jsfx "JSFX: REAPER, with REAPER's own sliders"
      gfx "JSFX GFX: REAPER, with the NULL JSFX interface"
      vst3 "VST3: any DAW"
      clap "CLAP: any DAW")
    has "$FORMAT_KEYS" lv2 && fmts+=(lv2 "LV2: Ardour, Carla, Qtractor and other Linux hosts")
    has "$FORMAT_KEYS" au && fmts+=(au "AU: Logic Pro, GarageBand and MainStage")
    FORMATS="$(checklist "Formats" "NULL JSFX $VERSION: free audio plugins. Which versions of the plugins?" all "${fmts[@]}")"
  else FORMATS=all; fi
fi
[ "$FORMATS" = all ] && FORMATS="$FORMAT_KEYS"
for f in $FORMATS; do has "$FORMAT_KEYS" "$f" || die "unknown format: $f ($(echo $FORMAT_KEYS | sed 's/ /, /g'))"; done

if [ "$plugins_set" = 0 ]; then
  if [ "$interactive" = 1 ]; then
    GROUPS_SEL="$(checklist "Plugins" "Which groups? Tick the last line to pick single plugins." "$GROUP_KEYS" \
      one-slider "One Slider ($(group_count one-slider)): one control, instant result" \
      essentials "Essentials ($(group_count essentials)): the everyday mixing toolbox" \
      advanced "Advanced ($(group_count advanced)): sound design and special processing" \
      assisted "Assisted ($(group_count assisted)): effects that set themselves from the track" \
      instruments "Instruments ($(group_count instruments)): play them from MIDI or their sequencer" \
      midi "MIDI ($(group_count midi)): MIDI effects, chords and scales before an instrument" \
      pick "Pick single plugins")"
    if has "$GROUPS_SEL" pick; then
      on=''
      while IFS='|' read -r stem name group gfx native; do
        if has "$GROUPS_SEL" "$group"; then on="$on $stem"; fi
      done <<EOF
$PLUGINS
EOF
      args=()
      while IFS='|' read -r stem name group gfx native; do
        args+=("$stem" "$name ($(group_title "$group"))")
      done <<EOF
$PLUGINS
EOF
      PICKS="$(checklist "Plugins" "Which plugins?" "$on" "${args[@]}")"
      GROUPS_SEL=''
    fi
  else GROUPS_SEL=all; fi
fi

# the selected plugins, by stem
SELECTED=''
has "$GROUPS_SEL" all && GROUPS_SEL="$GROUP_KEYS"
for g in $GROUPS_SEL; do has "$GROUP_KEYS" "$g" || die "unknown group: $g (one-slider, essentials, advanced, assisted, instruments, midi)"; done
has "$PICKS" all && GROUPS_SEL="$GROUP_KEYS" PICKS=''
known=''
while IFS='|' read -r stem name group gfx native; do
  key="$(lower "$stem")"
  known="$known $key"
  if has "$GROUPS_SEL" "$group" || has "$PICKS" "$key" || has "$PICKS" "$stem" || has "$PICKS" "$(lower "$name" | tr ' ' '-')"; then
    SELECTED="$SELECTED $stem"
  fi
done <<EOF
$PLUGINS
EOF
for p in $PICKS; do
  pk="$(lower "$p")"
  has "$known" "$pk" || plugin_rows | awk -F'|' '{print tolower($2)}' | tr ' ' '-' | grep -qx -- "$pk" ||
    die "unknown plugin: $p (see --list)"
done

# the sounds come by default when a plugin that reads them comes
default_extras='chains rack fonts'
for s in $SOUND_PLUGINS; do
  if has "$SELECTED" "$s"; then default_extras='chains rack fonts sounds'; fi
done
if [ "$extras_set" = 0 ]; then
  if [ "$interactive" = 1 ]; then
    EXTRAS="$(checklist "Extras" "Anything else?" "$default_extras" \
      chains "FX chains and Style Kit track templates for REAPER (installed when their plugins are)" \
      rack "Rack: up to 8 NULL JSFX effects in one VST3/CLAP" \
      remote "Tablet remote for REAPER (starts with REAPER; a few steps in REAPER)" \
      fonts "Noto Sans font, for the exact look of the GFX versions" \
      sounds "Sounds for Drum Kit and Sample Keys (about 300 MB, downloaded)")"
  # the tablet remote opens REAPER to the network, so only when asked for
  else EXTRAS="$default_extras"; fi
fi
[ "$EXTRAS" = all ] && EXTRAS="$EXTRA_KEYS"
[ "$EXTRAS" = none ] && EXTRAS=''
for e in $EXTRAS; do has "$EXTRA_KEYS" "$e" || die "unknown extra: $e (chains, rack, remote, fonts, sounds)"; done

needs_reaper=0
if has "$FORMATS" jsfx || has "$FORMATS" gfx || has "$EXTRAS" remote; then needs_reaper=1; fi
if [ "$needs_reaper" = 1 ] && [ "$interactive" = 1 ] && [ "$reaper_set" = 0 ]; then
  if [ -d "$REAPER_DIR" ]; then note="found"; else note="not found yet; it is made when REAPER first runs"; fi
  if [ -n "$gui" ]; then
    answer="$(dialog entry "REAPER resource folder ($note). Keep it, or type another path (portable REAPER):" "$REAPER_DIR")" || die "cancelled"
  else
    printf '\nREAPER resource folder (%s)\n[%s]\nEnter keeps it, or type another path (portable REAPER): ' "$note" "$REAPER_DIR" >&2
    read -r answer || answer=''
  fi
  [ -n "$answer" ] && REAPER_DIR="$answer"
fi

count=0; for s in $SELECTED; do count=$((count + 1)); done
fmt_names=''
for f in $FORMATS; do
  case "$f" in jsfx) n=JSFX ;; gfx) n='JSFX GFX' ;; vst3) n=VST3 ;; clap) n=CLAP ;; lv2) n=LV2 ;; au) n=AU ;; esac
  fmt_names="${fmt_names:+$fmt_names, }$n"
done
plan="Installing $count plugins as ${fmt_names:-nothing}${EXTRAS:+, with:$(printf ' %s' $EXTRAS)}"
[ "$needs_reaper" = 1 ] && plan="$plan
  REAPER: $REAPER_DIR"
has "$FORMATS" vst3 && plan="$plan
  VST3:   $VST3_DIR/NULL JSFX"
has "$FORMATS" clap && plan="$plan
  CLAP:   $CLAP_DIR/NULL JSFX"
has "$FORMATS" lv2 && plan="$plan
  LV2:    $LV2_DIR/NULL JSFX"
has "$FORMATS" au && plan="$plan
  AU:     $AU_DIR"
has "$EXTRAS" sounds && plan="$plan
  Sounds: $REAPER_DIR/Data (about 300 MB)"
if [ -n "$gui" ]; then
  dialog question "$plan" || { say "Nothing installed."; exit 0; }
  # what the installer says from here goes in the last window
  report="$(mktemp "${TMPDIR:-/tmp}/null-jsfx-report.XXXXXX")"
  exec 4>&1 > "$report"
fi
say ""
say "$plan"
if [ "$interactive" = 1 ] && [ -z "$gui" ]; then
  printf 'Go ahead? [Y/n] ' >&2
  read -r answer || answer=''
  case "$answer" in [nN]*) say "Nothing installed."; exit 0 ;; esac
fi

# --- install -------------------------------------------------------------------------------
tmp="$(mktemp -d "${TMPDIR:-/tmp}/null-jsfx.XXXXXX")"
trap 'rm -rf "$tmp"' EXIT
line="$(grep -an '^__PAYLOAD_BELOW__$' "$0" | head -n 1 | cut -d: -f1)"
[ -n "$line" ] || die "this file is damaged (no packages inside); download it again"
# the payload is one solid tar.xz (Bible B33): xz where it is installed (every common Linux), else
# bsdtar, which reads xz itself (macOS), else Python's lzma
if command -v xz >/dev/null 2>&1; then unxz=xz
elif tar --version 2>/dev/null | grep -q bsdtar; then unxz=bsdtar
elif command -v python3 >/dev/null 2>&1; then unxz=python3
else die "unpacking needs xz: install it (the package xz or xz-utils) and run the installer again"
fi
unxz_payload() {
  case "$unxz" in
    xz) xz -dc ;;
    bsdtar) cat ;;
    python3) python3 -c 'import lzma, shutil, sys; shutil.copyfileobj(lzma.open(sys.stdin.buffer), sys.stdout.buffer, 1 << 20)' ;;
  esac
}
tail -n "+$((line + 1))" "$0" | unxz_payload | (cd "$tmp" && tar xf -) || die "could not unpack; download the installer again"

mkdir -p "$DATA_DIR"
touch "$MANIFEST"
installed=0
put() {  # put SRC DEST: copy a file or bundle and remember it for --uninstall
  [ -e "$1" ] || return 0
  mkdir -p "$(dirname "$2")"
  rm -rf "$2"
  cp -R "$1" "$2"
  printf '%s\n' "$2" >> "$MANIFEST"
  installed=$((installed + 1))
}

# presets SRC DEST: REAPER user preset file (presets/js-*.ini, vst3-*.ini, clap-*.ini). A new one
# is copied; an existing one holds presets the user saved, so ours are added after them, skipping
# names already there.
presets() {
  [ -f "$1" ] || return 0
  if [ ! -s "$2" ]; then
    put "$1" "$2"
    return 0
  fi
  awk -v countfile="$tmp/count" '
    function flush() {
      if (sec && name != "" && !(name in have)) {
        printf "[Preset%d]\nData=%s\nLen=%s\nName=%s\n\n", n, data, len, name
        have[name] = 1; n++
      }
      sec = 0
    }
    { sub(/\r$/, "") }
    FNR == NR { if ($0 ~ /^Name=/) have[substr($0, 6)] = 1
                if ($0 ~ /^NbPresets=/) n = substr($0, 11) + 0
                next }
    /^\[Preset[0-9]+\]$/ { flush(); sec = 1; data = ""; len = ""; name = ""; next }
    sec && /^Data=/ { data = substr($0, 6) }
    sec && /^Len=/ { len = substr($0, 5) }
    sec && /^Name=/ { name = substr($0, 6) }
    END { flush(); print n > countfile }
  ' "$2" "$1" > "$tmp/added"
  if [ -s "$tmp/added" ]; then
    { sed "s/^NbPresets=.*/NbPresets=$(cat "$tmp/count")/" "$2"; echo; cat "$tmp/added"; } > "$tmp/merged"
    cp "$tmp/merged" "$2"
    merged=$((merged + 1))
  fi
}
merged=0

J="$tmp/jsfx/null_jsfx" E="$REAPER_DIR/Effects/null_jsfx" P="$REAPER_DIR/presets"
V="$tmp/native/VST3/NULL JSFX" C="$tmp/native/CLAP/NULL JSFX" L="$tmp/native/LV2/NULL JSFX" A="$tmp/native/AU/NULL JSFX"
for stem in $SELECTED; do
  if has "$FORMATS" jsfx; then
    put "$J/$stem.jsfx" "$E/$stem.jsfx"
    presets "$tmp/jsfx/presets/js-null_jsfx_${stem}_jsfx.ini" "$P/js-null_jsfx_${stem}_jsfx.ini"
  fi
  if has "$FORMATS" gfx; then
    put "$J/gfx/${stem}_gfx.jsfx" "$E/gfx/${stem}_gfx.jsfx"
    presets "$tmp/jsfx/presets/js-null_jsfx_gfx_${stem}_gfx_jsfx.ini" "$P/js-null_jsfx_gfx_${stem}_gfx_jsfx.ini"
  fi
  # the VST3's and CLAP's presets for REAPER's own preset list (4.7): the CLAP file is named after
  # the CLAP id, tech.nulljsfx.<stem>, where five released ids have a hyphen for the underscore (R3)
  if has "$FORMATS" vst3 && [ -e "$V/null_jsfx_$stem.vst3" ]; then
    put "$V/null_jsfx_$stem.vst3" "$VST3_DIR/NULL JSFX/null_jsfx_$stem.vst3"
    presets "$tmp/jsfx/presets/vst3-null_jsfx_${stem}.ini" "$P/vst3-null_jsfx_${stem}.ini"
  fi
  if has "$FORMATS" clap && [ -e "$C/null_jsfx_$stem.clap" ]; then
    put "$C/null_jsfx_$stem.clap" "$CLAP_DIR/NULL JSFX/null_jsfx_$stem.clap"
    for ci in "clap-tech_nulljsfx_${stem}.ini" "clap-tech_nulljsfx_$(printf '%s' "$stem" | tr _ -).ini"; do
      if [ -f "$tmp/jsfx/presets/$ci" ]; then presets "$tmp/jsfx/presets/$ci" "$P/$ci"; break; fi
    done
  fi
  if has "$FORMATS" lv2; then put "$L/null_jsfx_$stem.lv2" "$LV2_DIR/NULL JSFX/null_jsfx_$stem.lv2"; fi
  # a plugin that auval rejects has no Audio Unit in the package (native/scripts/au_skip.txt): put skips it
  if has "$FORMATS" au; then put "$A/null_jsfx_$stem.component" "$AU_DIR/null_jsfx_$stem.component"; fi
  # the REAPER actions that go with the plugin (Spectral Edit's "Follow items"; Pitch Correction's
  # "Tune with MIDI targets" and "Tune audition"; Pitch to MIDI's "Transcribe vocal to target
  # notes"), with any form REAPER can load: the JSFX, the GFX, the VST3 or the CLAP
  case "$stem" in
    spectral_edit) scripts="null_jsfx_spectral_edit_follow_items.lua" ;;
    pitch_correction) scripts="null_jsfx_tune_with_midi_targets.lua null_jsfx_tune_audition.lua" ;;
    pitch_to_midi) scripts="null_jsfx_transcribe_vocal_to_midi.lua" ;;
    *) scripts="" ;;
  esac
  if [ -n "$scripts" ] && { has "$FORMATS" jsfx || has "$FORMATS" gfx || has "$FORMATS" vst3 || has "$FORMATS" clap; }; then
    for sc in $scripts; do
      put "$tmp/jsfx/Scripts/null_jsfx/$sc" "$REAPER_DIR/Scripts/null_jsfx/$sc"
    done
  fi
done
if has "$FORMATS" gfx && [ -n "$SELECTED" ]; then
  put "$J/gfx/null_gfx.jsfx-inc" "$E/gfx/null_gfx.jsfx-inc"
fi
if has "$EXTRAS" rack; then
  if has "$FORMATS" vst3; then put "$V/null_jsfx_rack.vst3" "$VST3_DIR/NULL JSFX/null_jsfx_rack.vst3"; fi
  if has "$FORMATS" clap; then put "$C/null_jsfx_rack.clap" "$CLAP_DIR/NULL JSFX/null_jsfx_rack.clap"; fi
  if has "$FORMATS" lv2; then put "$L/null_jsfx_rack.lv2" "$LV2_DIR/NULL JSFX/null_jsfx_rack.lv2"; fi
  if has "$FORMATS" au; then put "$A/null_jsfx_rack.component" "$AU_DIR/null_jsfx_rack.component"; fi
fi
chains=0
if has "$EXTRAS" chains; then
  while IFS='|' read -r folder file uses; do
    [ -n "$folder" ] || continue
    case "$folder" in *GFX) has "$FORMATS" gfx || continue ;; *) has "$FORMATS" jsfx || continue ;; esac
    ok=1; for u in $uses; do has "$SELECTED" "$u" || ok=0; done
    [ "$ok" = 1 ] || continue
    # folder: FXChains/NULL JSFX[ GFX] or (the Style Kits) TrackTemplates/NULL JSFX[ GFX]
    put "$tmp/jsfx/$folder/$file" "$REAPER_DIR/$folder/$file"
    chains=$((chains + 1))
  done <<EOF
$CHAINS
EOF
fi
if has "$EXTRAS" remote; then
  put "$tmp/jsfx/Remote/reaper_www_root/null_jsfx.html" "$REAPER_DIR/reaper_www_root/null_jsfx.html"
  put "$tmp/jsfx/Remote/Scripts/null_jsfx_remote_bridge.lua" "$REAPER_DIR/Scripts/null_jsfx_remote_bridge.lua"
  cp "$tmp/jsfx/Remote/INSTALL.txt" "$DATA_DIR/Remote-INSTALL.txt"
  # the bridge starts with REAPER: our block at the end of Scripts/__startup.lua
  startup_put "$REAPER_DIR/Scripts/__startup.lua" Remote "$STARTUP"
fi
# the plugins' REAPER actions go in the action list when REAPER starts: our block in
# Scripts/__startup.lua while Scripts/null_jsfx holds one of them
for sc in "$REAPER_DIR/Scripts/null_jsfx/"null_jsfx_*.lua; do
  [ -f "$sc" ] || continue
  startup_put "$REAPER_DIR/Scripts/__startup.lua" Actions "$ACTIONS_STARTUP"
  break
done
if has "$EXTRAS" fonts && has "$FORMATS" gfx; then
  for f in "$tmp/jsfx/fonts/"*.ttf; do put "$f" "$FONT_DIR/$(basename "$f")"; done
  [ "$TARGET_OS" = Linux ] && command -v fc-cache >/dev/null 2>&1 && fc-cache -f "$FONT_DIR" >/dev/null 2>&1 || true
fi
# the sounds of Drum Kit and Sample Keys (NULL-JSFX-Sounds.zip, about 300 MB, not inside this
# file): from --sounds-zip, a zip next to this installer, or downloaded from the release, into
# REAPER's Data folder, where the JSFX and the VST3/CLAP read them. If that fails, the plugins
# stay installed and it says how to add the sounds later. The user's own kits and instruments
# (user-01 to user-16) are never touched.
sounds=0 sounds_warn=''
# optional, and only for Drum Kit and Sample Keys: with neither picked now nor installed before,
# the sounds are left out (nothing downloaded)
sound_plugins=0
for s in $SOUND_PLUGINS; do
  if has "$SELECTED" "$s" || [ -e "$REAPER_DIR/Effects/null_jsfx/$s.jsfx" ] ||
     [ -e "$VST3_DIR/NULL JSFX/null_jsfx_$s.vst3" ] || [ -e "$CLAP_DIR/NULL JSFX/null_jsfx_$s.clap" ]; then
    sound_plugins=1
  fi
done
if has "$EXTRAS" sounds && [ "$sound_plugins" = 0 ]; then
  say "Sounds left out: they are only for Drum Kit and Sample Keys, and neither is installed."
elif has "$EXTRAS" sounds; then
  zip_file="$SOUNDS_ZIP"
  here="$(cd "$(dirname "$0")" 2>/dev/null && pwd || true)/NULL-JSFX-Sounds.zip"
  if [ -z "$zip_file" ] && [ -f "$here" ]; then zip_file="$here"; fi
  if [ -z "$zip_file" ] && [ -n "$SOUNDS_URL" ]; then
    zip_file="$tmp/NULL-JSFX-Sounds.zip"
    say "Downloading the sounds of Drum Kit and Sample Keys (about 300 MB)..."
    fetch() {
      if command -v curl >/dev/null 2>&1; then curl -fsSL --retry 3 -o "$zip_file" "$SOUNDS_URL"
      elif command -v wget >/dev/null 2>&1; then wget -q -O "$zip_file" "$SOUNDS_URL"
      else echo "no curl or wget" >&2; return 1; fi
    }
    if [ "$gui" = zenity ]; then
      { if fetch 2> "$tmp/fetch.err"; then : > "$tmp/fetch.ok"; fi; echo 100; } |
        zenity --progress --pulsate --auto-close --no-cancel --title="NULL JSFX $VERSION" --width=480 \
          --text="Downloading the sounds of Drum Kit and Sample Keys (about 300 MB)..." 2>/dev/null || true
      [ -f "$tmp/fetch.ok" ] || zip_file=''
    elif ! fetch 2> "$tmp/fetch.err"; then zip_file=''; fi
    [ -n "$zip_file" ] || sounds_warn="the download failed ($(head -n 1 "$tmp/fetch.err" 2>/dev/null))"
  fi
  if [ -z "$zip_file" ] && [ -z "$sounds_warn" ]; then
    sounds_warn="no NULL-JSFX-Sounds.zip next to the installer, and this build has no release to download it from"
  fi
  if [ -n "$zip_file" ] && [ ! -f "$zip_file" ]; then sounds_warn="$zip_file not found"; zip_file=''; fi
  if [ -n "$zip_file" ] && [ -n "$SOUNDS_SHA256" ]; then
    if command -v sha256sum >/dev/null 2>&1; then sum="$(sha256sum "$zip_file" | cut -d' ' -f1)"
    else sum="$(shasum -a 256 "$zip_file" | cut -d' ' -f1)"; fi
    if [ "$sum" != "$SOUNDS_SHA256" ] && [ "$zip_file" = "$tmp/NULL-JSFX-Sounds.zip" ]; then
      sounds_warn="the download does not match the release's checksum"; zip_file=''
    fi
  fi
  if [ -n "$zip_file" ]; then
    mkdir -p "$tmp/sounds"
    if command -v unzip >/dev/null 2>&1; then unzip -qo "$zip_file" -d "$tmp/sounds" 2>/dev/null || true
    elif command -v bsdtar >/dev/null 2>&1; then bsdtar -xf "$zip_file" -C "$tmp/sounds" 2>/dev/null || true
    elif command -v python3 >/dev/null 2>&1; then python3 -I -m zipfile -e "$zip_file" "$tmp/sounds" 2>/dev/null || true
    fi
    for kind in null_jsfx_kits null_jsfx_keys; do
      for f in "$tmp/sounds/NULL-JSFX-Sounds/Data/$kind/"*; do
        [ -f "$f" ] || continue
        case "$(basename "$f")" in [Uu][Ss][Ee][Rr]-*) continue ;; esac
        put "$f" "$REAPER_DIR/Data/$kind/$(basename "$f")"
        sounds=$((sounds + 1))
      done
    done
    [ "$sounds" -gt 0 ] || sounds_warn="NULL-JSFX-Sounds.zip could not be unpacked (unzip missing?)"
  fi
fi
cp "$tmp/jsfx/INSTALL.txt" "$DATA_DIR/INSTALL.txt"
for notice in LICENSE.md THIRD_PARTY_NOTICES.md; do
  [ -f "$tmp/jsfx/$notice" ] && cp "$tmp/jsfx/$notice" "$DATA_DIR/$notice"
done
sort -u "$MANIFEST" > "$MANIFEST.new" && mv "$MANIFEST.new" "$MANIFEST"

if [ "$TARGET_OS" = macOS ] && command -v xattr >/dev/null 2>&1; then
  for d in "$VST3_DIR/NULL JSFX" "$CLAP_DIR/NULL JSFX" "$AU_DIR"/null_jsfx_*.component; do
    [ -d "$d" ] && xattr -dr com.apple.quarantine "$d" 2>/dev/null || true
  done
fi

say ""
if [ "$chains" -gt 0 ]; then say "Done: $installed files installed, $chains of them FX chains."
else say "Done: $installed files installed."; fi
if [ "$merged" -gt 0 ]; then say "Factory presets added next to your own in $merged preset files."; fi
if [ "$sounds" -gt 0 ]; then say "Sounds of Drum Kit and Sample Keys: $sounds files in $REAPER_DIR/Data."; fi
if [ -n "$sounds_warn" ]; then
  say "The sounds of Drum Kit and Sample Keys were not installed: $sounds_warn."
  say "  Add them later: run this again with --extras sounds (or --sounds-zip FILE), turn them on"
  say "  in the NULL JSFX Hub, or download NULL-JSFX-Sounds.zip from https://nulljsfx.tech."
fi
if [ "$needs_reaper" = 1 ]; then
  say "REAPER: open the FX browser and press F5 (or restart REAPER) to see them."
fi
if has "$FORMATS" vst3 || has "$FORMATS" clap || has "$FORMATS" lv2 || has "$FORMATS" au; then
  say "Other DAWs: rescan plugins. Manufacturer: NULL JSFX."
fi
if has "$FORMATS" au; then
  say "Logic checks new Audio Units when it starts (Settings > Plug-in Manager, under NULL JSFX)."
fi
has "$EXTRAS" remote && say "Tablet remote: its bridge starts with REAPER (restart REAPER once); finish step 4 in $DATA_DIR/Remote-INSTALL.txt."
say "Remove it all later with: bash $(basename "$0") --uninstall"
say "Try the effects in a browser too, as web plugins in orOS Studio: $STUDIO"
say ""
say "NULL JSFX is free and made by one person, and it stays that way. If it helps your music,"
say "you can support it with a t-shirt, mug or sticker, or a one-time donation:"
say "  https://nulljsfx.tech/support/"
if [ -n "$gui" ]; then
  exec 1>&4
  dialog info "$(sed '1,/^$/d' "$report" | sed '/^$/d')" || true
  rm -f "$report"
elif [ -n "${NULL_JSFX_TERMINAL:-}" ]; then
  printf '\nPress Enter to close. ' >&2
  read -r _ || true
fi
exit 0
__PAYLOAD_BELOW__
