#!/usr/bin/env bash
#
# Shared by the macOS scripts: build, stage a signed bundle, install it.
#
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SRC_DIR="$(cd "$SCRIPT_DIR/../.." && pwd)"
BUILD_DIR="${ROG_BUILD_DIR:-$SRC_DIR/build}"
APP_NAME="${ROG_APP_NAME:-ROG Monitor Tool}"
INSTALL_DIR="${ROG_INSTALL_DIR:-/Applications}"
IDENTITY="${ROG_SIGN_IDENTITY:--}"

die() { printf '\n\033[31mError:\033[0m %s\n\n' "$1" >&2; exit 1; }
ok()  { printf '\n\033[32m%s\033[0m %s\n' "$1" "${2:-}"; }

CLEAN=0
parse_args() {
    for arg in "$@"; do
        case "$arg" in
            --clean) CLEAN=1 ;;
            -h|--help) awk 'NR>1 && /^#/ {sub(/^# ?/, ""); print; next} NR>1 {exit}' "$0"; exit 0 ;;
            *) die "Unknown option: $arg" ;;
        esac
    done
}

check_prerequisites() {
    command -v cmake >/dev/null || die "cmake not found (brew install cmake)."
    command -v ninja >/dev/null || die "ninja not found (brew install ninja)."
    [[ "$(uname -m)" == "arm64" ]] \
        || echo "Note: this Mac has an Intel processor -- the tool builds, and finds no monitor: DDC/CI is written for Apple silicon."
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
    BUILT_APP="$BUILD_DIR/$APP_NAME.app"
    [[ -d "$BUILT_APP" ]] || die "The build produced no $BUILT_APP."
    ok "Built" "$BUILT_APP"
}

# The bundle links nothing from outside the system: everything it is built
# from is in this repository and linked statically. Checked, so that a
# library added later does not ship missing.
check_self_contained() {
    local app="$1"
    local external
    external="$(find "$app/Contents" -type f -print0 \
        | xargs -0 otool -L 2>/dev/null \
        | awk '/^\t/ {print $1}' \
        | grep -Ev '^(/usr/lib/|/System/|@executable_path/|@rpath/|@loader_path/)' \
        | sort -u || true)"
    [[ -z "$external" ]] || die "The bundle links outside itself:"$'\n'"$external"
}

# Ad-hoc unless ROG_SIGN_IDENTITY names a certificate.
sign_bundle() {
    local app="$1"
    xattr -cr "$app" 2>/dev/null || true
    local args=(--force --sign "$IDENTITY")
    if [[ "$IDENTITY" != "-" ]]; then
        args+=(--options runtime --timestamp)
        echo "Signing with identity: $IDENTITY"
    else
        echo "Signing ad-hoc."
    fi
    local log="$STAGE/codesign.log"
    codesign "${args[@]}" "$app" >"$log" 2>&1 || { cat "$log"; die "Signing failed."; }
    codesign --verify --deep --strict "$app" >"$log" 2>&1 || { cat "$log"; die "Signature verification failed."; }
    echo "Signature verified."
}

rog_stage() {
    rog_build "$@"
    STAGE="$(mktemp -d "${TMPDIR:-/tmp}/rog-stage.XXXXXX")"
    trap 'rm -rf "$STAGE"' EXIT
    STAGED_APP="$STAGE/$APP_NAME.app"
    echo
    echo "Staging the bundle ..."
    ditto "$BUILT_APP" "$STAGED_APP"
    check_self_contained "$STAGED_APP"
    sign_bundle "$STAGED_APP"
}

rog_install() {
    rog_stage "$@"
    local target="$INSTALL_DIR/$APP_NAME.app"
    if pgrep -f "$target/Contents/MacOS/" >/dev/null 2>&1; then
        # Asked to quit, as its own door sign does.
        echo "Asking the installed copy that is running to quit ..."
        osascript -e "tell application \"$target\" to quit" >/dev/null 2>&1 || true
        local waited=0
        while pgrep -f "$target/Contents/MacOS/" >/dev/null 2>&1 && (( waited < 10 )); do
            sleep 1
            waited=$((waited + 1))
        done
        if pgrep -f "$target/Contents/MacOS/" >/dev/null 2>&1; then
            echo "ROG Monitor Tool is still running: quit it (the door sign in its popup) and install again." >&2
            return 1
        fi
    fi
    echo
    if [[ -d "$target" ]]; then
        echo "Replacing $target ..."
        rm -rf "$target"
    else
        echo "Installing to $target ..."
    fi
    ditto "$STAGED_APP" "$target"

    local lsregister="/System/Library/Frameworks/CoreServices.framework/Versions/A"
    lsregister+="/Frameworks/LaunchServices.framework/Versions/A/Support/lsregister"
    [[ -x "$lsregister" ]] && "$lsregister" -f "$target" >/dev/null 2>&1 || true

    ok "Installed" "$target"
    echo "Run it with:  open \"$target\""
}
