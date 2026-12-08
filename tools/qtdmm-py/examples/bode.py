#!/usr/bin/env python3
# Copyright (c) 2026 The QtDMM developers
# SPDX-License-Identifier: GPL-3.0-or-later
"""Bode plot (magnitude) of a filter: the generator sweeps the frequency in
decades, a scope or meter channel reads the output amplitude (RMS). QtDMM's
window Results shows gain in dB over frequency; switch its X axis to log.

    python3 bode.py --gen DG812 --meter SDS215S --meter-channel 2 --start 10 --stop 100000
"""
import argparse
import math
import time

import qtdmm

p = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
p.add_argument("--host", help="default: QTDMM_HOST, else localhost")
p.add_argument("--port", type=int)
qtdmm.add_device(p, "--gen", kind="generator", label="Generator", required=True, help="the generator")
qtdmm.add_option(p, "--gen-channel", label="Generator channel", type=int, default=1)
qtdmm.add_device(p, "--meter", kind="meter", label="Meter", required=True, help="scope or meter reading the output (AC RMS)")
p.add_argument("--meter-channel", type=int, default=1)
p.add_argument("--start", type=float, default=10.0)
p.add_argument("--stop", type=float, default=100e3)
p.add_argument("--points", type=int, default=31)
p.add_argument("--amplitude", type=float, default=1.0, help="Vpp")
p.add_argument("--settle", type=float, default=0.5, help="seconds after each step")
p.add_argument("--name", default="Bode")
a = p.parse_args()

vin_rms = a.amplitude / (2 * math.sqrt(2))   # a sine's RMS from Vpp
with qtdmm.connect(a.host, a.port) as qd:
    gen = qd.device(a.gen).channel(a.gen_channel)
    meter = qd.device(a.meter).channel(a.meter_channel)
    table = qd.results(["f[Hz]", "Vout[V]", "Gain[dB]"], name=a.name, log_x=True)
    gen.function = "SIN"
    gen.amplitude = a.amplitude
    gen.offset = 0
    gen.output = True
    try:
        for f in qtdmm.sweep(a.start, a.stop, a.points, log=True):
            gen.frequency = f
            time.sleep(a.settle)
            v = meter.read(avg=3)
            gain = 20 * math.log10(v / vin_rms) if v > 0 else float("nan")
            table.add(f, v, gain)
            print(f"{f:10.1f} Hz  {v:9.5f} V  {gain:7.2f} dB")
    finally:
        gen.output = False
