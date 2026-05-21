#!/usr/bin/env python3
"""Stream serial logs from the XIAO Soil Sensor.

Opens the USB-CDC port without toggling DTR/RTS so the chip is not reset on
attach, strips ANSI colour codes, and prints lines as they arrive.

Usage:
    scripts/view_logs.py                       # stream everything until Ctrl-C
    scripts/view_logs.py --readings-only       # only "Soil Moisture reading" lines
    scripts/view_logs.py --port /dev/ttyACM1   # override the serial port
    scripts/view_logs.py --duration 90         # stop after N seconds
"""
from __future__ import annotations

import argparse
import re
import sys
import time

import serial  # pyserial

ANSI_RE = re.compile(r"\x1b\[[0-9;]*m")


def main() -> int:
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--port", default="/dev/ttyACM0", help="serial device (default: /dev/ttyACM0)")
    p.add_argument("--baud", type=int, default=115200, help="baud rate (default: 115200)")
    p.add_argument("--duration", type=float, default=None, help="stop after N seconds")
    p.add_argument("--readings-only", action="store_true", help="only show sensor reading lines")
    args = p.parse_args()

    ser = serial.Serial()
    ser.port = args.port
    ser.baudrate = args.baud
    ser.timeout = 1
    ser.dtr = False
    ser.rts = False
    ser.open()

    end = time.time() + args.duration if args.duration else None
    needle = "Soil Moisture reading"

    try:
        while end is None or time.time() < end:
            line = ser.readline()
            if not line:
                continue
            text = ANSI_RE.sub("", line.decode("utf-8", errors="replace")).rstrip()
            if not text:
                continue
            if args.readings_only and needle not in text:
                continue
            print(text, flush=True)
    except KeyboardInterrupt:
        pass
    finally:
        ser.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
