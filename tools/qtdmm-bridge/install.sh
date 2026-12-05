#!/usr/bin/env bash
# Copyright (c) 2026 The QtDMM developers
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Guided installation of qtdmm-bridge as a systemd service (Debian, Raspberry Pi OS, Ubuntu).
#
#   curl -fsSL https://raw.githubusercontent.com/qtdmm/QtDMM/master/tools/qtdmm-bridge/install.sh | bash
#
# Run it again to update the bridge or to set up the devices anew.
#   ... | bash -s -- --uninstall      remove service, program and udev rules (keeps the configuration)
#   QTDMM_BRIDGE_REF=<tag or branch>  install another version than master
#
# What it does, asking before each change of the system:
#   1. installs python3-serial (and python3-zeroconf for mDNS) with apt
#   2. installs the bridge as /usr/local/bin/qtdmm-bridge
#   3. creates the system user qtdmm-bridge (groups dialout, plugdev)
#   4. installs udev rules for USB-HID meter cables and USB-TMC instruments
#   5. asks which of the connected devices to serve -> /etc/qtdmm-bridge.toml
#   6. installs and starts the systemd unit qtdmm-bridge.service

# everything in a function: a download cut short runs nothing
main() {
    set -euo pipefail

    local ref="${QTDMM_BRIDGE_REF:-master}"
    local base="https://raw.githubusercontent.com/qtdmm/QtDMM/${ref}/tools/qtdmm-bridge"
    local bin=/usr/local/bin/qtdmm-bridge
    local conf=/etc/qtdmm-bridge.toml
    local unit=/etc/systemd/system/qtdmm-bridge.service
    local rules=/etc/udev/rules.d/60-qtdmm-bridge.rules
    local user=qtdmm-bridge

    if [[ -t 1 ]]; then
        bold=$'\e[1m'; red=$'\e[31m'; green=$'\e[32m'; off=$'\e[0m'
    else
        bold=""; red=""; green=""; off=""
    fi

    # piped into bash, stdin is the script: questions go to the terminal
    if [[ -r /dev/tty ]] && (: </dev/tty) 2>/dev/null; then
        tty=/dev/tty
    else
        tty=""
    fi

    if [[ "$(id -u)" -eq 0 ]]; then
        SUDO=""
    elif command -v sudo >/dev/null; then
        SUDO="sudo"
    else
        die "run as root or install sudo"
    fi

    [[ "$(uname -s)" = Linux ]] || die "this installer is for Linux (systemd); see the README for other systems"
    command -v systemctl >/dev/null || die "systemd not found"

    if [[ "${1:-}" = "--uninstall" ]]; then
        uninstall
        return
    fi

    step "qtdmm-bridge installer (${ref})"
    say "Serves meters and instruments on this machine to QtDMM over the network."
    say "Every change to the system is announced first; sudo may ask for your password."
    confirm "Continue?" || exit 0

    # 1. Python and modules
    step "1/6 Python"
    command -v python3 >/dev/null || apt_install python3
    if ! python3 -c 'import sys; sys.exit(sys.version_info < (3, 11))'; then
        die "Python 3.11 or newer needed, found $(python3 -V 2>&1). Debian 12 (Bookworm) / Raspberry Pi OS 12 or newer has it."
    fi
    local pkgs=()
    python3 -c 'import serial' 2>/dev/null || pkgs+=(python3-serial)
    if ! python3 -c 'import zeroconf' 2>/dev/null; then
        confirm "Install python3-zeroconf, so QtDMM finds the bridge by itself (mDNS)?" && pkgs+=(python3-zeroconf)
    fi
    if [[ "${#pkgs[@]}" -gt 0 ]]; then
        apt_install "${pkgs[@]}"
    else
        ok "$(python3 -V), pyserial present"
    fi

    # 2. the program
    step "2/6 Program"
    tmp="$(mktemp -d)"
    trap 'rm -rf "$tmp"' EXIT
    if [[ -n "$here" ]]; then
        say "Using the files next to this script ($here)."
        cp "$here/qtdmm_bridge.py" "$here/qtdmm-bridge.service" "$tmp/"
    else
        command -v curl >/dev/null || apt_install curl
        curl -fsSL --proto '=https' "$base/qtdmm_bridge.py" -o "$tmp/qtdmm_bridge.py" || die "download of qtdmm_bridge.py failed"
        curl -fsSL --proto '=https' "$base/qtdmm-bridge.service" -o "$tmp/qtdmm-bridge.service" || die "download of the unit failed"
    fi
    python3 "$tmp/qtdmm_bridge.py" --version >/dev/null || die "the downloaded bridge does not run"
    run install -m 755 "$tmp/qtdmm_bridge.py" "$bin"
    ok "$("$bin" --version)"

    # 3. the user the service runs as
    step "3/6 Service user"
    run groupadd -f plugdev
    if id "$user" >/dev/null 2>&1; then
        run usermod -aG dialout,plugdev "$user"
    else
        run useradd --system --no-create-home --shell /usr/sbin/nologin --groups dialout,plugdev "$user"
    fi
    ok "user $user (groups dialout, plugdev)"

    # 4. device permissions
    step "4/6 udev rules (USB-HID meter cables, USB-TMC instruments)"
    "$bin" --udev-rules >"$tmp/rules"
    run install -m 644 "$tmp/rules" "$rules"
    run udevadm control --reload
    run udevadm trigger --subsystem-match=hidraw --subsystem-match=usbmisc
    ok "$rules"

    # 5. devices
    step "5/6 Devices"
    local configure=1
    if [[ -f "$conf" ]]; then
        say "Current configuration $conf:"
        "$bin" --config "$conf" --hints || true
        confirm "Keep it?" && configure=0
    fi
    if [[ "$configure" = 1 ]]; then
        # a running bridge holds its ports: free them, so the setup can offer them again
        if systemctl is-active --quiet qtdmm-bridge; then
            run systemctl stop qtdmm-bridge
        fi
        [[ -n "$tty" ]] || die "the device setup needs a terminal; run the installer in one"
        "$bin" --setup <"$tty" >"$tmp/conf.toml" || die "device setup cancelled"
        if ! grep -q '^\[\[port\]\]' "$tmp/conf.toml"; then
            say "${red}No device chosen.${off} The service starts with nothing to serve; run the installer again later."
        fi
        say ""
        cat "$tmp/conf.toml"
        say ""
        confirm "Write this to $conf?" || die "nothing written"
        run install -m 644 "$tmp/conf.toml" "$conf"
    fi

    # 6. the service
    step "6/6 systemd service"
    run install -m 644 "$tmp/qtdmm-bridge.service" "$unit"
    run systemctl daemon-reload
    if grep -q '^\[\[port\]\]' "$conf"; then
        run systemctl enable qtdmm-bridge
        run systemctl restart qtdmm-bridge
        sleep 2
        if systemctl is-active --quiet qtdmm-bridge; then
            ok "qtdmm-bridge is running"
        else
            say "${red}The service did not start.${off} Last log lines:"
            $SUDO journalctl -u qtdmm-bridge -n 15 --no-pager -o cat
            local port busy=0
            for port in $(sed -n 's/^tcp *= *\([0-9]*\).*/\1/p' "$conf"); do
                if $SUDO ss -Hltnp "sport = :$port" | grep -q .; then
                    [[ "$busy" = 1 ]] || say "${red}Ports already in use by other programs:${off}"
                    busy=1
                    $SUDO ss -Hltnp "sport = :$port" | sed 's/^/  /'
                fi
            done
            [[ "$busy" = 0 ]] || say "Stop those programs (or run the installer again and choose other ports), then: sudo systemctl restart qtdmm-bridge"
            exit 1
        fi
    else
        run systemctl disable --now qtdmm-bridge 2>/dev/null || true
        say "No devices configured: service installed but not started."
        return
    fi

    step "Done"
    say "In QtDMM enter (or let it find them by mDNS):"
    "$bin" --config "$conf" --hints
    local ip
    ip="$(hostname -I 2>/dev/null | awk '{print $1}')"
    [[ -n "$ip" ]] && say "  (if the name $(hostname) is not resolved, use the address $ip)"
    say ""
    say "Log:       journalctl -u qtdmm-bridge -f"
    say "Devices:   qtdmm-bridge --list"
    say "Change:    sudoedit $conf && sudo systemctl restart qtdmm-bridge, or run this installer again"
    say "${bold}Security:${off} no authentication - anyone who reaches the ports can use the devices. Trusted networks only."
}

uninstall() {
    step "Uninstall qtdmm-bridge"
    confirm "Stop the service and remove program, unit and udev rules? (configuration and user stay)" || exit 0
    run systemctl disable --now qtdmm-bridge 2>/dev/null || true
    run rm -f /etc/systemd/system/qtdmm-bridge.service /usr/local/bin/qtdmm-bridge /etc/udev/rules.d/60-qtdmm-bridge.rules
    run systemctl daemon-reload
    run udevadm control --reload
    ok "removed. Left: /etc/qtdmm-bridge.toml, user qtdmm-bridge (sudo userdel qtdmm-bridge)"
}

say() { printf '%s\n' "$*"; }
step() { printf '\n%s== %s ==%s\n' "$bold" "$*" "$off"; }
ok() { printf '%s✓%s %s\n' "$green" "$off" "$*"; }
die() { printf '%serror:%s %s\n' "$red" "$off" "$*" >&2; exit 1; }

# yes/no from the terminal; without one the default (yes) is taken
confirm() {
    local answer=""
    if [[ -n "$tty" ]]; then
        printf '%s [Y/n] ' "$1" >"$tty"
        read -r answer <"$tty" || answer="n"
    fi
    case "$answer" in
        ""|[YyJj]*) return 0 ;;
        *) return 1 ;;
    esac
}

# shows a command that changes the system, then runs it (with sudo when needed)
run() {
    printf '  $ %s\n' "$*"
    $SUDO "$@"
}

apt_install() {
    command -v apt-get >/dev/null || die "no apt: install $* yourself, then run the installer again"
    confirm "Install $* with apt?" || die "$* needed"
    run apt-get update -qq
    run apt-get install -y "$@"
}

# run from a checkout (bash install.sh): use the files next to it; piped (curl | bash): download
here=""
if [[ -f "$0" ]] && [[ "$(basename "$0")" = install.sh ]] && [[ -f "$(dirname "$0")/qtdmm_bridge.py" ]]; then
    here="$(cd "$(dirname "$0")" && pwd)"
fi
tmp=""

main "$@"
