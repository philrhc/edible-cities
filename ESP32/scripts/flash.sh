#!/usr/bin/env bash
#
# flash.sh — upload firmware to the deep-sleeping XIAO ESP32-S3.
#
# The firmware deep-sleeps between readings, and the XIAO's native USB-CDC
# port disappears while it's asleep (~µA). You can only flash during the brief
# awake window after a wake. This script waits for that window: it polls for the
# serial port and, the moment it appears, runs `pio run -t upload`.
#
# Usage:
#   ./scripts/flash.sh            # waits for the port, then uploads
#
# When it says "Waiting for button press...", press the button on the
# Expansion Board (or unplug/replug USB) to wake the board. The port enumerates
# and the upload starts automatically.

set -euo pipefail

# Run from the project root (this script lives in scripts/).
cd "$(dirname "$0")/.."

PORT_GLOB="/dev/ttyACM*"
POLL_SECONDS=0.25

find_port() {
  # Echo the first matching port, or nothing if none present.
  for p in $PORT_GLOB; do
    [ -e "$p" ] && { echo "$p"; return 0; }
  done
  return 1
}

# If it's already awake, skip the wait.
if port="$(find_port)"; then
  echo "Board already present at $port — uploading now."
else
  echo "Board is asleep (no $PORT_GLOB)."
  echo ">>> Waiting for button press... (press the Expansion Board button, or replug USB)"
  while ! port="$(find_port)"; do
    sleep "$POLL_SECONDS"
  done
  echo "Detected $port — uploading now (you have ~8 s, be quick)."
fi

# Hand off to PlatformIO. It re-detects the port itself; the upload resets the
# board into the bootloader, so the deep-sleep timing no longer matters once
# this starts.
exec pio run -t upload
