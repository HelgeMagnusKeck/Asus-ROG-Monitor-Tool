#!/usr/bin/env bash
#
# Build ROG Monitor Tool (as build.sh does) and install it for this account:
# the application in ~/.local/opt/rog-monitor-tool, `rog-monitor-tool` and
# `rog-monitor-cli` in ~/.local/bin, a launcher in
# ~/.local/share/applications -- and, for the whole machine, the udev rule
# that lets the session's user talk to the monitor
# (/etc/udev/rules.d/60-rog-monitor-tool.rules; packaging/linux has it and
# says what it does). That one step needs root: sudo asks for the password,
# or the desktop's own dialog where there is no terminal.
#
# Usage:  publish/Linux/install.sh [--clean] [--no-udev]
#           --clean     full rebuild
#           --no-udev   leave the udev rule out, and sudo with it
#
# ROG_INSTALL_PREFIX installs elsewhere. For every account on the machine,
# build as yourself and install as root:
#   publish/Linux/build.sh && sudo cmake --install build-linux --prefix /usr/local
#
source "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/rog-linux-common.sh"

rog_build "$@"
rog_install
