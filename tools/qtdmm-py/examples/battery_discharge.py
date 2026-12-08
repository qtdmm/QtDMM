#!/usr/bin/env python3
# Copyright (c) 2026 The QtDMM developers
# SPDX-License-Identifier: GPL-3.0-or-later
"""Battery discharge: a load is switched on through a device's output (an
electronic load, or a relay on a supply channel), a meter watches the
battery voltage, QtDMM records. Below --cutoff the load goes off, a mark
says when, and the recording is saved.

    python3 battery_discharge.py --load SPE3102 --meter UT61E --cutoff 3.0 --save discharge.csv
"""
import argparse
import time

import qtdmm

p = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
p.add_argument("--host", help="default: QTDMM_HOST, else localhost")
p.add_argument("--port", type=int)
qtdmm.add_device(p, "--load", label="Load switch", required=True, help="the device whose output switches the load")
p.add_argument("--load-channel", type=int, default=1)
qtdmm.add_device(p, "--meter", kind="meter", label="Meter", required=True, help="the meter on the battery")
p.add_argument("--meter-channel", type=int, default=1)
p.add_argument("--cutoff", type=float, default=3.0, help="V")
p.add_argument("--interval", type=float, default=10.0, help="seconds between rows of the table")
p.add_argument("--max-hours", type=float, default=24.0)
p.add_argument("--save", help="file name for the recording (QtDMM's folder for recordings)")
p.add_argument("--name", default="Discharge")
a = p.parse_args()

with qtdmm.connect(a.host, a.port) as qd:
    load = qd.device(a.load).channel(a.load_channel)
    meter = qd.device(a.meter).channel(a.meter_channel)
    table = qd.results(["t[s]", "U[V]"], name=a.name)
    start = time.monotonic()
    with qd.recording(save=a.save):
        load.output = True
        qd.mark("Load on")
        try:
            while time.monotonic() - start < a.max_hours * 3600:
                u = meter.read(avg=3)
                t = time.monotonic() - start
                table.add(t, u)
                print(f"{t:8.0f} s  {u:.4f} V")
                if u < a.cutoff:
                    qd.mark("Cutoff", f"{u:.3f} V after {t / 60:.1f} min")
                    break
                time.sleep(a.interval)
        finally:
            load.output = False
