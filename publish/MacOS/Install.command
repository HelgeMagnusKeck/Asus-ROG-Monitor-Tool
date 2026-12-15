#!/usr/bin/env bash
#
# Build ROG Monitor Tool in Release, run the tests, and install it into
# /Applications: the bundle signed (ad-hoc unless ROG_SIGN_IDENTITY is set)
# and registered with Launch Services. A copy already there is replaced; one
# that is running is quit first.
#
# Usage:  publish/MacOS/Install.command [--clean]
#           --clean   full rebuild before installing
#
# Environment: ROG_INSTALL_DIR (default /Applications), ROG_BUILD_DIR,
# ROG_SIGN_IDENTITY.
#
source "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/rog-macos-common.sh"

rog_install "$@"
