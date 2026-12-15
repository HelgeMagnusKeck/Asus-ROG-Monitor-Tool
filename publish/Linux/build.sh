#!/usr/bin/env bash
#
# Build ROG Monitor Tool in Release into build-linux/ and run the tests.
#
# Usage:  publish/Linux/build.sh [--clean]
#           --clean   full rebuild
#
# CC and CXX choose the compiler. ROG_BUILD_DIR names another build folder.
#
source "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/rog-linux-common.sh"

rog_build "$@"
