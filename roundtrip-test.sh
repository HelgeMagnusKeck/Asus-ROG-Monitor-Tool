#!/usr/bin/env bash
# Sends the monitor to another input, waits, and brings it back to the one it
# was on -- the check that this machine can recall the screen by itself.
#   ./roundtrip-test.sh [dp|hdmi1|hdmi2] [seconds]
#
# The screen is dark for that long. If the last line reads NOT_CONFIRMED_BACK,
# use the joystick on the monitor.
set -uo pipefail

here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
away=${1:-hdmi1}
seconds=${2:-10}

current() {
  "$here/ddc.sh" getvcp 60 | sed -n 's/.*(sl=\(0x[0-9a-f]*\)).*/\1/p'
}

home=$(current)
if [ -z "$home" ]; then
  echo "the monitor did not report its input" >&2
  exit 1
fi

echo "on $home, going to $away for ${seconds}s"
"$here/input.sh" "$away" || exit 1
sleep "$seconds"
echo "while away the monitor reports $(current)"

for attempt in 1 2 3 4 5 6; do
  "$here/ddc.sh" --noverify setvcp 60 "$home"
  sleep 3
  if [ "$(current)" = "$home" ]; then
    echo "BACK_ON $home (attempt $attempt)"
    exit 0
  fi
done

echo "NOT_CONFIRMED_BACK"
exit 1
