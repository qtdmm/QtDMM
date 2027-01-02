#!/bin/bash
# Copyright (c) 2026 The QtDMM developers
# SPDX-License-Identifier: GPL-3.0-or-later
#
# An installed QtDMM updates itself on a Mac, as a user does it: the question
# of the first start, the banner, Install, Restart now. For the CI's macOS
# runner (.github/workflows/mac-update.yml), it installs into /Applications.
#
#   mac_update.sh <old .dmg> <new .dmg> <folder for logs and screenshots>
#
#   1-old      the old version to the new one
#   2-new      the new one to a later one (the same file, said to be later):
#              its own way to update, which the next release depends on
#   3-damaged  a download that is not what the feed says: nothing changes
#   4-locked   a folder nobody may write into: nothing changes
#
# The feed comes from a web server of its own (QTDMM_UPDATE_URL).
set -euo pipefail

if [ "${CI:-}" != true ]; then
  echo "mac_update.sh replaces /Applications/QtDMM.app; it is meant for the CI" >&2
  exit 1
fi
old_dmg=$1
new_dmg=$2
out=$3
here=$(cd "$(dirname "$0")" && pwd)
editor="/Applications/QtDMM Automation Editor.app"
work=$(mktemp -d)
web=$work/web
port=8765
later=99.1
server=
locked="$HOME/QtDMM test"   # a space in it, too
mkdir -p "$out" "$web" "$work/mount"

# of the case that runs: where QtDMM is, its name for the files in $out
app=/Applications/QtDMM.app
name=start

shot() { screencapture -x "$out/$name-$1.png" || echo "no screenshot $1"; }
failed=
fail() {
  failed=1
  echo "::error::$name: $1"
  shot failed
  ps ax -o pid,command | grep -i '[q]tdmm' || true
  cat "$out/$name"*.log "$out/web.log" 2>/dev/null || true
  exit 1
}
# the QtDMM of this case that runs, one number a line
pids() { pgrep -f "^$app/Contents/MacOS/qtdmm" || true; }
running() { [ -n "$(pids)" ]; }
stopped() { ! running; }
stop() { for p in $(pids); do kill "$p" 2>/dev/null || true; done; }
quit() {
  local status=$?
  # a command that failed, not one of the checks
  [ $status -eq 0 ] || [ -n "$failed" ] || (fail "stopped with status $status after the output above") || true
  stop
  [ -z "$server" ] || kill "$server" 2>/dev/null || true
  [ ! -d "$locked" ] || chmod 755 "$locked"
}
trap quit EXIT
# until_ok <seconds> <command ...>
until_ok() {
  local end=$((SECONDS + $1)); shift
  while ! "$@"; do
    [ $SECONDS -lt $end ] || return 1
    sleep 1
  done
}
ui() { local what=$1; shift; osascript -l JavaScript "$here/mac_ui.js" "$what" "$(pids | head -1)" "$@"; }
press() {   # press <button> <seconds>
  local end=$((SECONDS + $2)) said=
  until said=$(ui press "$1" 2>&1); do
    if [ $SECONDS -ge $end ]; then
      echo "$said"
      ui list || true
      fail "no button \"$1\" to press"
    fi
    sleep 1
  done
  echo "pressed: $1"
}
shows() { ui list 2>/dev/null | grep -qF "$1"; }
version_of() { "$1/Contents/MacOS/qtdmm" --version | awk '{ print $NF }'; }
# changes when the program is replaced, also by the same version
inode() { stat -f %i "$app/Contents/MacOS/qtdmm"; }
# its checksum, or that there is none
editor_sum() { if [ -e "$editor" ]; then shasum -a 256 "$editor/Contents/MacOS/qtdmm-automation-editor"; else echo none; fi; }

# install <.dmg>: as somebody drags it out of the disk image, to $app
install() {
  hdiutil attach -quiet -nobrowse -readonly -mountpoint "$work/mount" "$1"
  rm -rf "$app" "$editor"
  ditto "$work/mount/QtDMM.app" "$app"
  # beside QtDMM since 27.2
  [ ! -d "$work/mount/QtDMM Automation Editor.app" ] || ditto "$work/mount/QtDMM Automation Editor.app" "$editor"
  hdiutil detach -quiet "$work/mount"
}

# feed <version> [<SHA256>]: what is offered; without a checksum the right one
feed() {
  python3 - "$web" "$port" "$@" <<'PY'
import hashlib, json, pathlib, sys
web, port, version = pathlib.Path(sys.argv[1]), sys.argv[2], sys.argv[3]
dmg = web / "QtDMM-new-macos.dmg"
base = f"http://127.0.0.1:{port}"
sha256 = sys.argv[4] if len(sys.argv) > 4 else hashlib.sha256(dmg.read_bytes()).hexdigest()
file = {"url": f"{base}/{dmg.name}", "sha256": sha256, "size": dmg.stat().st_size}
(web / "latest.json").write_text(json.dumps({
    "format": 1, "beta": None, "master": None,
    "stable": {"version": version, "date": "2027-01-01", "notes": f"{base}/notes.html", "files": {"macos": file}}}))
(web / "news.xml").write_text('<?xml version="1.0"?><rss version="2.0"><channel><title>none</title></channel></rss>')
PY
}

# offered <version>: starts $app with settings of its own, answers the
# question of the first start and presses Install
offered() {
  config=$work/config-$name
  mkdir -p "$config"
  open -n -a "$app" --env "QTDMM_UPDATE_URL=http://127.0.0.1:$port/latest.json" \
    --env "QTDMM_NEWS_URL=http://127.0.0.1:$port/news.xml" \
    --stdout "$out/$name.log" --stderr "$out/$name-err.log" --args --config-dir "$config"
  until_ok 30 running || fail "QtDMM does not start"
  sleep 5
  shot 1-first-start
  ui list > "$out/$name-first-start.txt" 2>&1 || { cat "$out/$name-first-start.txt"; fail "the buttons cannot be reached"; }
  press Yes 30
  until_ok 30 shows "QtDMM $1 is out (this is $(version_of "$app"))" || { ui list || true; fail "the update is not offered"; }
  shot 2-offered
  press Install 10
}

# updates <version offered> <version of the file>: Install and Restart now
updates() {
  local first second before editor_before apps
  before=$(inode)
  editor_before=$(editor_sum)
  apps=$(dirname "$app")
  offered "$1"
  first=$(pids)
  until_ok 120 shows "QtDMM $1 is installed" || { ui list || true; fail "the update is not installed"; }
  shot 3-installed
  [ "$(inode)" != "$before" ] || fail "the program is the one before"
  [ "$(version_of "$app")" = "$2" ] || fail "$app is $(version_of "$app")"
  codesign --verify --deep --strict "$app" || fail "the signature is broken"
  [ -d "$apps/.QtDMM.app.old" ] || fail "the version before is not kept until the restart"

  press "Restart now" 10
  restarted() { local p; p=$(pids); [ -n "$p" ] && [ "$p" != "$first" ] && [ "$(echo "$p" | wc -l)" -eq 1 ]; }
  until_ok 40 restarted || fail "not restarted, or more than one: $(pids | tr '\n' ' ')"
  second=$(pids)
  ps -o command= -p "$second" | grep -qF -- "--config-dir $config" || fail "restarted without its arguments"
  sleep 10
  shot 4-restarted
  ui list > "$out/$name-restarted.txt" || fail "the new one shows nothing"
  ! grep -q "running already" "$out/$name-restarted.txt" || fail "the new one met the old one still running"
  # asked once, not again: the settings are still there
  ! grep -q "Should QtDMM look for new versions" "$out/$name-restarted.txt" || fail "the settings are lost"
  until_ok 20 test ! -e "$apps/.QtDMM.app.old" || fail "the version before is still there"
  [ ! -e "$apps/.QtDMM.app.update" ] || fail "a part of the update is left"
  [ "$(pids)" = "$second" ] || fail "it does not go on running"
  [ "$editor_before" = "$(editor_sum)" ] || fail "the Automation Editor was changed"
}

# refuses <version offered> <what it says> <button>: $app stays as it is
refuses() {
  local before apps
  before=$(inode)
  apps=$(dirname "$app")
  offered "$1"
  until_ok 120 shows "$2" || { ui list || true; fail "it does not say \"$2\""; }
  shot 3-refused
  ui list | grep -F "$2"
  ui list | grep -qF "AXButton: $3" || fail "no button \"$3\""
  [ "$(inode)" = "$before" ] || fail "the program was replaced"
  codesign --verify --deep --strict "$app" || fail "the signature is broken"
  [ ! -e "$apps/.QtDMM.app.old" ] && [ ! -e "$apps/.QtDMM.app.update" ] || fail "something is left beside the program"
}

done_with() {
  stop
  until_ok 20 stopped || fail "it does not quit"
  echo "$name: $1"
}

cp "$new_dmg" "$web/QtDMM-new-macos.dmg"
install "$new_dmg"
new=$(version_of "$app")
install "$old_dmg"
old=$(version_of "$app")
[ "$old" != "$new" ] || fail "both are $old"
feed "$new"
python3 -m http.server "$port" --bind 127.0.0.1 --directory "$web" > "$out/web.log" 2>&1 &
server=$!
until_ok 10 curl -fs -o /dev/null "http://127.0.0.1:$port/latest.json" || fail "the web server does not answer"

name=1-old
updates "$new" "$new"
done_with "QtDMM $old updated itself to $new"

name=2-new
install "$new_dmg"
feed "$later"
updates "$later" "$new"
done_with "QtDMM $new updated itself"

name=3-damaged
feed "$later" "$(printf '0%.0s' {1..64})"
refuses "$later" "does not match the release" "Try again"
done_with "a damaged download is refused"

name=4-locked
app="$locked/QtDMM.app"
mkdir -p "$locked"
install "$new_dmg"
chmod 555 "$locked"
feed "$later"
refuses "$later" "QtDMM $later could not replace" "Open disk image"
done_with "a folder nobody may write into: it says so"
