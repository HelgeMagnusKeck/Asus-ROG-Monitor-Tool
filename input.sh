#!/usr/bin/env bash
# Shows the monitor's input, or switches it:
#   ./input.sh              ./input.sh dp|hdmi1|hdmi2
set -euo pipefail

here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)

case "${1:-}" in
  "")    exec "$here/ddc.sh" getvcp 60 ;;
  dp)    code=0x0f ;;
  hdmi1) code=0x11 ;;
  hdmi2) code=0x12 ;;
  *)
    echo "usage: $0 [dp|hdmi1|hdmi2]" >&2
    exit 2
    ;;
esac

# Unverified: the read-back ddcutil does after a set can fail while the monitor
# is still changing over.
exec "$here/ddc.sh" --noverify setvcp 60 "$code"
