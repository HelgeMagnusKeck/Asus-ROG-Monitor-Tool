#!/usr/bin/env bash
#
# Build ROG Monitor Tool in Release into build/ and run the tests.
#
# Usage:  publish/MacOS/Build.command [--clean]
#           --clean   full rebuild
#
source "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/rog-macos-common.sh"

rog_build "$@"
