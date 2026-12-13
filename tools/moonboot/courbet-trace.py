#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0+
"""Decode /proc/device-tree/chosen/lunar,dc-trace-v1. USB is sampled awake."""
import csv
from pathlib import Path
import struct
import sys


def decode(data):
    if not data or len(data) % 48 or len(data) > 32 * 48:
        raise ValueError("Invalid trace length")
    for ms, resume, kind, va, ia, v, i, state, en, icl, bus_i, bus_v in struct.iter_unpack(">12I", data):
        # Same polarity and QGauge calibration as Lunar courbet-power.c.
        def current(raw):
            if raw <= 65535 and kind in (3, 4):
                signed = raw if raw < 32768 else raw - 65536
                return round(-signed * (0.152588 if kind == 3 else 0.305176), 3)

        def voltage(raw):
            if raw < 32768:
                return round(raw * 0.194637, 2)

        # ADC5 absolute calibration, SMB5 buck mode, 0.2 V/A.
        scale = 1875 / 0x70e4
        ma = round(bus_i * scale * 5, 2) if bus_i < 32768 else None
        mv = round(bus_v * scale * 16, 2) if bus_v < 32768 else None
        mw = round(ma * mv / 1000, 2) if ma is not None and mv is not None else None
        yield [ms, resume, voltage(va), current(ia), voltage(v), current(i),
               state & 7 if state <= 255 else None, en & 1 if en <= 255 else None,
               icl * 50 if icl <= 255 else None, ma, mv, mw]


if __name__ == "__main__":
    writer = csv.writer(sys.stdout)
    writer.writerow("ms resumes avg_mV avg_mA now_mV now_mA state enable limit_mA wake_mA wake_mV wake_mW".split())
    writer.writerows(decode(Path(sys.argv[1]).read_bytes()))
