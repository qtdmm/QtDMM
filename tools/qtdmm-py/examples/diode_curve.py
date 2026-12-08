#!/usr/bin/env python3
# Copyright (c) 2026 The QtDMM developers
# SPDX-License-Identifier: GPL-3.0-or-later
"""U/I curve of a diode or LED: the supply steps the voltage (through a
series resistor, current limit set), a meter reads the current. The curve
grows in QtDMM's window Results; use its log Y axis for the exponential part.

    python3 diode_curve.py --psu SPM6103 --meter UT61E --stop 0.8 --points 41
"""
import argparse
import time

import qtdmm

p = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
p.add_argument("--host", help="default: QTDMM_HOST, else localhost")
p.add_argument("--port", type=int)
p.add_argument("--psu", required=True, help="the supply's name in QtDMM")
p.add_argument("--psu-channel", type=int, default=1)
p.add_argument("--meter", help="the meter reading the current (default: the supply's own reading)")
p.add_argument("--meter-channel", type=int, default=1)
p.add_argument("--start", type=float, default=0.0)
p.add_argument("--stop", type=float, default=0.8)
p.add_argument("--points", type=int, default=41)
p.add_argument("--limit", type=float, default=0.05, help="current limit in A")
p.add_argument("--tol", type=float, default=0, help="wait until the current is stable within this (A); 0: no wait")
p.add_argument("--settle", type=float, default=0.3, help="seconds after each step before reading")
p.add_argument("--name", default="Diode")
a = p.parse_args()

with qtdmm.connect(a.host, a.port) as qd:
    psu = qd.device(a.psu).channel(a.psu_channel)
    meter = qd.device(a.meter).channel(a.meter_channel) if a.meter else psu
    table = qd.results(["U[V]", "I[A]"], name=a.name)
    psu.voltage = a.start
    try:
        psu.current = a.limit
    except qtdmm.ScpiError as e:
        if e.code != -241:   # a channel without a settable limit: go on, say so
            raise
        print(f"{a.psu}: no current limit to set, check it on the device")
    psu.output = True
    try:
        for u in qtdmm.sweep(a.start, a.stop, a.points):
            psu.voltage = u
            time.sleep(a.settle)
            i = meter.wait_stable(a.tol, 1.0) if a.tol > 0 else meter.read(avg=3)
            table.add(u, i)
            print(f"{u:8.4f} V  {i:.6g} A")
    finally:
        psu.output = False
    qd.mark(a.name, f"{a.points} points {a.start}..{a.stop} V")
