#!/usr/bin/env bash
#
# Shared by the Linux scripts: build, install.
#
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SRC_DIR="$(cd "$SCRIPT_DIR/../.." && pwd)"
# build/ is the macOS build's.
BUILD_DIR="${ROG_BUILD_DIR:-$SRC_DIR/build-linux}"
INSTALL_PREFIX="${ROG_INSTALL_PREFIX:-$HOME/.local}"
UDEV_RULE="$SRC_DIR/packaging/linux/60-rog-monitor-tool.rules"
UDEV_TARGET="/etc/udev/rules.d/60-rog-monitor-tool.rules"

die()  { printf '\n\033[31mError:\033[0m %s\n\n' "$1" >&2; exit 1; }
ok()   { printf '\n\033[32m%s\033[0m %s\n' "$1" "${2:-}"; }
note() { printf '\033[33m%s\033[0m %s\n' "$1" "${2:-}"; }

CLEAN=0
UDEV=1
parse_args() {
    for arg in "$@"; do
        case "$arg" in
            --clean) CLEAN=1 ;;
            --no-udev) UDEV=0 ;;
            -h|--help) awk 'NR>1 && /^#/ {sub(/^# ?/, ""); print; next} NR>1 {exit}' "$0"; exit 0 ;;
            *) die "Unknown option: $arg" ;;
        esac
    done
}

APT="sudo apt install cmake ninja-build pkg-config g++ libgl-dev libx11-dev libxext-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libdbus-1-dev"

check_prerequisites() {
    command -v cmake >/dev/null || die "cmake not found ($APT)."
    command -v ninja >/dev/null || die "ninja not found ($APT)."
    command -v pkg-config >/dev/null || die "pkg-config not found ($APT)."
    local module
    for module in x11 xext xrandr xinerama xcursor xi gl; do
        pkg-config --exists "$module" || die "$module not found: $APT"
    done
    # Not needed for GNOME's tray (XEmbed): the StatusNotifierItem that
    # KDE's shows is left out without it.
    pkg-config --exists dbus-1 \
        || note "Note:" "libdbus-1-dev not found -- built without the StatusNotifierItem tray icon (KDE's); GNOME's needs none."
}

rog_build() {
    parse_args "$@"
    check_prerequisites
    if (( CLEAN )); then
        echo "Removing $BUILD_DIR ..."
        rm -rf "$BUILD_DIR"
    fi
    echo "Configuring ..."
    cmake -S "$SRC_DIR" -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release >/dev/null
    echo "Building ..."
    cmake --build "$BUILD_DIR"
    echo "Testing ..."
    ctest --test-dir "$BUILD_DIR" --output-on-failure >/dev/null \
        || { ctest --test-dir "$BUILD_DIR" --output-on-failure; die "Tests failed."; }
    BUILT_APP="$BUILD_DIR/rog-monitor-tool"
    [[ -x "$BUILT_APP" ]] || die "The build produced no $BUILT_APP."
    ok "Built" "$BUILT_APP"
}

# Whether this account can open the display adapters' I2C buses now: the
# command-line tool reaches the monitor, or says access is what is wanting.
i2c_denied() {
    local out
    out="$("$BUILD_DIR/rog-monitor-cli" input 2>&1)" && return 1
    [[ "$out" == *"no access to"* ]]
}

# Runs a command as root: sudo at a terminal, the desktop's own password
# dialog (pkexec) where there is none to type into -- run from a launcher,
# or by a tool.
as_root() {
    if [[ -t 0 ]] || ! command -v pkexec >/dev/null; then
        sudo "$@"
    else
        pkexec "$@"
    fi
}

# /dev/i2c-N is root's on a stock system: the rule hands the display
# adapters' buses to whoever sits at the machine. The one step that needs
# root -- all of it in one go, so the password is asked for once.
install_udev_rule() {
    if (( ! UDEV )); then
        note "Skipped:" "the udev rule (--no-udev). Without it the tool cannot reach the monitor unless /dev/i2c-* is yours to open."
        return 0
    fi
    # No /dev/i2c-N at all: the i2c-dev module, which Ubuntu builds into its
    # kernel and other systems load on request.
    local load_module=0
    compgen -G "/dev/i2c-*" >/dev/null || load_module=1
    if cmp -s "$UDEV_RULE" "$UDEV_TARGET" 2>/dev/null && (( ! load_module )) && ! i2c_denied; then
        echo "The udev rule is in place ($UDEV_TARGET)."
        return 0
    fi
    echo "Installing the udev rule that opens the monitor's I2C bus to your session (asks for your password) ..."
    # The rule, then in force for the devices that are there already.
    if ! as_root /bin/sh -c '
            set -e
            install -m 644 "$1" "$2"
            if [ "$3" = 1 ]; then
                echo i2c-dev > /etc/modules-load.d/rog-monitor-tool.conf
                modprobe i2c-dev || true
            fi
            udevadm control --reload-rules
            udevadm trigger --subsystem-match=i2c-dev --action=change
            udevadm settle --timeout=5 || true
        ' sh "$UDEV_RULE" "$UDEV_TARGET" "$load_module"; then
        note "Not installed:" "the udev rule. By hand:"
        echo "    sudo install -m 644 '$UDEV_RULE' '$UDEV_TARGET'"
        echo "    sudo udevadm control --reload-rules && sudo udevadm trigger --subsystem-match=i2c-dev"
        return 0
    fi
    if i2c_denied; then
        note "Note:" "the monitor's I2C bus is still not yours to open; logging out and in again applies the rule."
    else
        echo "The monitor's I2C bus is yours to open now."
    fi
}

rog_install() {
    mkdir -p "$INSTALL_PREFIX" 2>/dev/null || true
    [[ -w "$INSTALL_PREFIX" ]] || die "$INSTALL_PREFIX is not writable (ROG_INSTALL_PREFIX names another)."
    echo "Installing into $INSTALL_PREFIX ..."
    # The installed one may be running: its file is taken away rather than
    # written over (which a running executable refuses), and it runs on
    # until it is started again.
    rm -f "$INSTALL_PREFIX/opt/rog-monitor-tool/rog-monitor-tool" "$INSTALL_PREFIX/opt/rog-monitor-tool/rog-monitor-cli"
    cmake --install "$BUILD_DIR" --prefix "$INSTALL_PREFIX" >/dev/null
    # The launcher shows in the desktop's application list at once.
    if command -v update-desktop-database >/dev/null; then
        update-desktop-database "$INSTALL_PREFIX/share/applications" 2>/dev/null || true
    fi
    install_udev_rule
    ok "Installed" "$INSTALL_PREFIX/opt/rog-monitor-tool (rog-monitor-tool and rog-monitor-cli in $INSTALL_PREFIX/bin, a launcher in $INSTALL_PREFIX/share/applications)"
    echo "Start it from the applications list, or:  $INSTALL_PREFIX/bin/rog-monitor-tool"
    # (A process is known by the first fifteen letters of its name.)
    if pgrep -x rog-monitor-too >/dev/null 2>&1; then
        echo "A copy is running: quit it (the door sign in its popup) and start it again for this one."
    fi
}
