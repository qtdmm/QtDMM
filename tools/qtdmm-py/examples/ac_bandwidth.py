#!/usr/bin/env python3
# Copyright (c) 2026 The QtDMM developers
# SPDX-License-Identifier: GPL-3.0-or-later
"""AC bandwidth of a multimeter: the generator gives a sine of fixed
amplitude at rising frequencies, the meter's AC reading is compared with
the one at the first frequency. Where it drops by more than --drop percent
is the meter's usable range.

    python3 ac_bandwidth.py --gen DG812 --meter UT61E --stop 100000
"""
import argparse
import time

import qtdmm

p = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
p.add_argument("--host", help="default: QTDMM_HOST, else localhost")
p.add_argument("--port", type=int)
qtdmm.add_device(p, "--gen", kind="generator", label="Generator", required=True, help="the generator")
qtdmm.add_option(p, "--gen-channel", label="Generator channel", type=int, default=1)
qtdmm.add_device(p, "--meter", kind="meter", label="Meter", required=True, help="the meter, set to AC volts")
p.add_argument("--meter-channel", type=int, default=1)
p.add_argument("--start", type=float, default=50.0)
p.add_argument("--stop", type=float, default=100e3)
p.add_argument("--points", type=int, default=25)
p.add_argument("--amplitude", type=float, default=2.0, help="Vpp")
p.add_argument("--settle", type=float, default=2.0, help="seconds after each step (a DMM is slow)")
p.add_argument("--drop", type=float, default=3.0, help="percent")
p.add_argument("--name", default="AC bandwidth")
a = p.parse_args()

with qtdmm.connect(a.host, a.port) as qd:
    gen = qd.device(a.gen).channel(a.gen_channel)
    meter = qd.device(a.meter).channel(a.meter_channel)
    table = qd.results(["f[Hz]", "V[V]", "Error[%]"], name=a.name, log_x=True)
    gen.function = "SIN"
    gen.amplitude = a.amplitude
    gen.output = True
    reference = None
    limit = None
    try:
        for f in qtdmm.sweep(a.start, a.stop, a.points, log=True):
            gen.frequency = f
            time.sleep(a.settle)
            v = meter.read(avg=3, interval=0.5)
            reference = reference or v
            error = (v / reference - 1) * 100 if reference else float("nan")
            table.add(f, v, error)
            print(f"{f:10.1f} Hz  {v:9.5f} V  {error:+6.2f} %")
            if limit is None and abs(error) > a.drop:
                limit = f
    finally:
        gen.output = False
    text = f"off by more than {a.drop} % from {limit:.0f} Hz" if limit else f"within {a.drop} % up to {a.stop:.0f} Hz"
    print(text)
    qd.mark(a.name, text)
