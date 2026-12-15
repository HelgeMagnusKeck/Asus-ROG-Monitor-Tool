#!/usr/bin/env bash
# Sends one ddcutil command to the ASUS ROG monitor over DDC/CI:
#   ./ddc.sh getvcp 60      ./ddc.sh setvcp 10 40      ./ddc.sh capabilities
#
# ddcutil runs in a container that is handed the monitor's I2C bus and nothing
# else: /dev/i2c-* is root-only on a stock Ubuntu, and docker asks no password.
set -euo pipefail

model=${MONITOR_MODEL:-XG27AQDMG}
image=asus-rog-monitor-tool
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)

# Prints the I2C bus number of the connector whose EDID names the monitor. On
# DisplayPort DDC/CI travels over the AUX channel, which is the connector's own
# i2c-N; its "ddc" link points at a bus the monitor does not answer on. HDMI has
# only the link.
find_bus() {
  local connector node
  for connector in /sys/class/drm/card*-*; do
    [ "$(cat "$connector/status" 2>/dev/null)" = connected ] || continue
    grep -aq "$model" "$connector/edid" 2>/dev/null || continue
    for node in "$connector"/i2c-*; do
      if [ -d "$node" ]; then
        echo "${node##*/i2c-}"
        return 0
      fi
    done
    if [ -e "$connector/ddc" ]; then
      node=$(readlink -f "$connector/ddc")
      echo "${node##*/i2c-}"
      return 0
    fi
  done
  return 1
}

bus=$(find_bus) || {
  echo "no connected monitor whose EDID names $model" >&2
  exit 1
}

docker image inspect "$image" >/dev/null 2>&1 ||
  docker build -q -t "$image" "$here" >/dev/null

# ddcutil walks every I2C bus listed in /sys and complains about each one the
# container was not given; those lines are dropped.
docker run --rm --device "/dev/i2c-$bus" "$image" bash -c '
  ddcutil --bus "$0" "$@" 2>&1 |
    grep -vE "does not exist|without /dev/i2c-N|i2c_dev must be loaded|ddcutil.com/kernel_module"
  exit "${PIPESTATUS[0]}"' "$bus" "$@"
