#!/bin/bash
# Copyright (c) 2026 The QtDMM developers
# SPDX-License-Identifier: GPL-3.0-or-later
#
# An installed QtDMM updates itself on a Mac, as a user does it: the question
# of the first start, the banner, Install, Restart now. For the CI's macOS
# runner (.github/workflows/mac-update.yml), it installs into /Applications.
#
#   mac_update.sh <old .dmg> <new .dmg> <folder for log and screenshots>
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
app=/Applications/QtDMM.app
editor="/Applications/QtDMM Automation Editor.app"
binary=$app/Contents/MacOS/qtdmm
work=$(mktemp -d)
web=$work/web
config=$work/config
port=8765
server=
mkdir -p "$out" "$web" "$config"

shot() { screencapture -x "$out/$1.png" || echo "no screenshot $1"; }
failed=
fail() {
  failed=1
  echo "::error::$1"
  shot failed
  ps ax -o pid,command | grep -i '[q]tdmm' || true
  cat "$out"/qtdmm*.log "$out/web.log" 2>/dev/null || true
  exit 1
}
# the QtDMM of /Applications that runs, one number a line
pids() { pgrep -f "^$binary" || true; }
running() { [ -n "$(pids)" ]; }
quit() {
  local status=$?
  # a command that failed, not one of the checks
  [ $status -eq 0 ] || [ -n "$failed" ] || (fail "stopped with status $status after the output above") || true
  for p in $(pids); do kill "$p" 2>/dev/null || true; done
  [ -z "$server" ] || kill "$server" 2>/dev/null || true
}
trap quit EXIT
# until <seconds> <command ...>
until_ok() {
  local end=$((SECONDS + $1)); shift
  while ! "$@"; do
    [ $SECONDS -lt $end ] || return 1
    sleep 1
  done
}
ui() { osascript -l JavaScript "$here/mac_ui.js" "$@"; }
press() {   # press <button> <seconds>
  local end=$((SECONDS + $2)) said=
  until said=$(ui press "$(pids | head -1)" "$1" 2>&1); do
    if [ $SECONDS -ge $end ]; then
      echo "$said"
      ui list "$(pids | head -1)" || true
      fail "no button \"$1\" to press"
    fi
    sleep 1
  done
  echo "pressed: $1"
}
shows() { ui list "$(pids | head -1)" 2>/dev/null | grep -qF "$1"; }
version_of() { "$1/Contents/MacOS/qtdmm" --version | awk '{ print $NF }'; }

# ---------------------------------------------------------------- the versions
mount=$work/mount
mkdir "$mount"
hdiutil attach -quiet -nobrowse -readonly -mountpoint "$mount" "$old_dmg"
rm -rf "$app" "$editor"
ditto "$mount/QtDMM.app" "$app"
# beside QtDMM since 27.2
[ ! -d "$mount/QtDMM Automation Editor.app" ] || ditto "$mount/QtDMM Automation Editor.app" "$editor"
hdiutil detach -quiet "$mount"
hdiutil attach -quiet -nobrowse -readonly -mountpoint "$mount" "$new_dmg"
new=$(version_of "$mount/QtDMM.app")
hdiutil detach -quiet "$mount"
old=$(version_of "$app")
echo "from $old to $new"
[ "$old" != "$new" ] || fail "both are $old"
# its checksum, or that there is none
editor_sum() { if [ -e "$editor" ]; then shasum -a 256 "$editor/Contents/MacOS/qtdmm-automation-editor"; else echo none; fi; }
editor_before=$(editor_sum)

# ------------------------------------------------------------------- the feed
cp "$new_dmg" "$web/QtDMM-new-macos.dmg"
python3 - "$web" "$new" "$port" <<'PY'
import hashlib, json, pathlib, sys
web, version, port = pathlib.Path(sys.argv[1]), sys.argv[2], sys.argv[3]
dmg = web / "QtDMM-new-macos.dmg"
base = f"http://127.0.0.1:{port}"
file = {"url": f"{base}/{dmg.name}", "sha256": hashlib.sha256(dmg.read_bytes()).hexdigest(), "size": dmg.stat().st_size}
(web / "latest.json").write_text(json.dumps({
    "format": 1, "beta": None, "master": None,
    "stable": {"version": version, "date": "2027-01-01", "notes": f"{base}/notes.html", "files": {"macos": file}}}))
(web / "news.xml").write_text('<?xml version="1.0"?><rss version="2.0"><channel><title>none</title></channel></rss>')
PY
python3 -m http.server "$port" --bind 127.0.0.1 --directory "$web" > "$out/web.log" 2>&1 &
server=$!
until_ok 10 curl -fsS -o /dev/null "http://127.0.0.1:$port/latest.json" || fail "the web server does not answer"

# ----------------------------------------------------------------- the update
open -n -a "$app" --env "QTDMM_UPDATE_URL=http://127.0.0.1:$port/latest.json" \
  --env "QTDMM_NEWS_URL=http://127.0.0.1:$port/news.xml" \
  --stdout "$out/qtdmm.log" --stderr "$out/qtdmm-err.log" --args --config-dir "$config"
until_ok 30 running || fail "QtDMM $old does not start"
first=$(pids)
sleep 5
shot 1-first-start
ui list "$first" > "$out/ui-first-start.txt" 2>&1 || { cat "$out/ui-first-start.txt"; fail "the buttons cannot be reached"; }
cat "$out/ui-first-start.txt"
press Yes 30
until_ok 30 shows "QtDMM $new is out (this is $old)" || fail "the update is not offered"
shot 2-offered
press Install 10
until_ok 120 shows "QtDMM $new is installed" || { ui list "$first" || true; fail "the update is not installed"; }
shot 3-installed
[ "$(version_of "$app")" = "$new" ] || fail "$app is $(version_of "$app")"
codesign --verify --deep --strict "$app" || fail "the signature is broken"
[ -d /Applications/.QtDMM.app.old ] || fail "the version before is not kept until the restart"

# ---------------------------------------------------------------- the restart
press "Restart now" 10
restarted() { local p; p=$(pids); [ -n "$p" ] && [ "$p" != "$first" ] && [ "$(echo "$p" | wc -l)" -eq 1 ]; }
until_ok 40 restarted || fail "not restarted, or more than one: $(pids | tr '\n' ' ')"
second=$(pids)
ps -o command= -p "$second" | grep -qF -- "--config-dir $config" || fail "restarted without its arguments"
sleep 10
shot 4-restarted
ui list "$second" | tee "$out/ui-restarted.txt"
! grep -q "running already" "$out/ui-restarted.txt" || fail "the new one met the old one still running"
# asked once, not again: the settings are still there
! grep -q "Should QtDMM look for new versions" "$out/ui-restarted.txt" || fail "the settings are lost"
until_ok 20 test ! -e /Applications/.QtDMM.app.old || fail "the version before is still there"
[ ! -e /Applications/.QtDMM.app.update ] || fail "a part of the update is left"
[ "$(pids)" = "$second" ] || fail "it does not go on running"
[ "$editor_before" = "$(editor_sum)" ] || fail "the Automation Editor was changed"
echo "QtDMM $old updated itself to $new"
