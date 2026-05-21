#!/usr/bin/env bash
# Compile an ESPHome config and flash the resulting factory image to the XIAO
# ESP32-C6 over USB. Sidesteps the `esphome run` upload step, which currently
# looks for firmware.bin in the wrong directory.
#
# Usage:
#   scripts/flash.sh                                       # compost_sensor_a.yml on /dev/ttyACM0
#   scripts/flash.sh compost_sensor_b.yml                  # device B on /dev/ttyACM0
#   scripts/flash.sh debug.yml /dev/ttyACM1                # debug variant on a different port
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"

YAML_ARG="${1:-compost_sensor_a.yml}"
PORT="${2:-/dev/ttyACM0}"
BAUD=460800

if [[ "$YAML_ARG" = /* ]]; then
  YAML="$YAML_ARG"
else
  YAML="$PROJECT_DIR/$YAML_ARG"
fi

if [[ ! -f "$YAML" ]]; then
  echo "Config not found: $YAML" >&2
  exit 1
fi

# Build path is .esphome/build/<esphome.name>/... — for the per-device
# wrappers the filename matches the device name; debug.yml still builds as
# "compost_sensor".
BASENAME="$(basename "$YAML" .yml)"
if [[ "$BASENAME" == "debug" ]]; then
  DEVICE_NAME="compost_sensor"
else
  DEVICE_NAME="$BASENAME"
fi
FACTORY_BIN="$PROJECT_DIR/.esphome/build/$DEVICE_NAME/.pioenvs/$DEVICE_NAME/firmware.factory.bin"

cd "$PROJECT_DIR"

echo ">>> Compiling $YAML"
esphome compile "$YAML"

if [[ ! -f "$FACTORY_BIN" ]]; then
  echo "Expected factory image not found at: $FACTORY_BIN" >&2
  exit 1
fi

# The production firmware deep-sleeps within ~3 s of boot, so $PORT may not
# exist by the time the compile finishes. Wait for it to appear (press the
# user button on the carrier — GPIO2 — to wake it; RESET on the module also
# works) and pounce — esptool's DTR/RTS sequence will hold the chip in
# download mode before deep_sleep.enter fires.
WAIT_TIMEOUT_S=1800
if [[ ! -e "$PORT" ]]; then
  echo ">>> Waiting for $PORT (press the carrier button to wake the device)..."
  for ((i=0; i < WAIT_TIMEOUT_S * 10; i++)); do
    [[ -e "$PORT" ]] && break
    sleep 0.1
  done
  if [[ ! -e "$PORT" ]]; then
    echo "Gave up after ${WAIT_TIMEOUT_S}s — $PORT never appeared." >&2
    echo "Check the cable, or pass the correct port as the second argument." >&2
    exit 1
  fi
fi

echo ">>> Flashing $FACTORY_BIN to $PORT"
esptool --chip esp32c6 --port "$PORT" --baud "$BAUD" write-flash 0x0 "$FACTORY_BIN"

echo ">>> Done. To watch the device boot: scripts/view_logs.py"
