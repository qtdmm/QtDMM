#!/usr/bin/env python3
# Copyright (c) 2026 The QtDMM developers
# SPDX-License-Identifier: GPL-3.0-or-later
"""U/I curve of a diode or LED: the supply steps the voltage (through a
series resistor, current limit set) and the current is read - from the
supply's own current reading, or from a meter in series. With a voltmeter
across the diode (--vmeter) the curve is over the diode's voltage, else over
the supply's. It grows in QtDMM's window Results; use its log Y axis for the
exponential part.

    python3 diode_curve.py --psu SPM6103 --vmeter UT61E --resistor 150 --stop 5 --points 51
"""
import argparse
import sys
import time

import qtdmm

p = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
p.add_argument("--host", help="default: QTDMM_HOST, else localhost")
p.add_argument("--port", type=int)
qtdmm.add_device(p, "--psu", kind="supply", label="Power supply", required=True, help="the supply")
qtdmm.add_option(p, "--psu-channel", label="Supply channel", type=int, default=1)
qtdmm.add_device(p, "--meter", kind="meter", label="Ammeter", help="a meter in series reading the current (default: the supply's own current)")
qtdmm.add_option(p, "--meter-channel", label="Ammeter channel", type=int, help="its channel (default: the first in A)")
qtdmm.add_device(p, "--vmeter", kind="meter", label="Voltmeter", help="a meter across the diode: the curve over its voltage (default: the supply's)")
qtdmm.add_option(p, "--vmeter-channel", label="Voltmeter channel", type=int, help="its channel (default: the first in V)")
qtdmm.add_option(p, "--resistor", label="Series resistor", type=float, default=0,
               help="the series resistor in ohm: with --vmeter the current is (U supply - U diode) / R, "
                    "finer than a supply's own current reading; 0: read the current")
p.add_argument("--start", type=float, default=0.0)
p.add_argument("--stop", type=float, default=0.8, help="last supply voltage in V")
p.add_argument("--points", type=int, default=41)
qtdmm.add_option(p, "--limit", label="Current limit", type=float, default=0.05, help="current limit in A")
qtdmm.add_option(p, "--tol", label="Tolerance", type=float, default=0, help="wait until the current is stable within this (A); 0: no wait")
p.add_argument("--settle", type=float, default=1.0,
               help="seconds after each step before reading (a meter or supply updates about once a second)")
p.add_argument("--name", default="Diode")
a = p.parse_args()

def reading(qd, name, channel, unit):
    """The device's channel given, else its first in unit."""
    d = qd.device(name)
    if channel:
        return d.channel(channel)
    found = d.channel_for(unit)
    if found is None:
        sys.exit(f"{name} shows no value in {unit}: give its channel, or a meter that reads it "
                 f"(QtDMM's simulated supply has no current; use --vmeter with --resistor)")
    return found


with qtdmm.connect(a.host, a.port) as qd:
    psu = qd.device(a.psu).channel(a.psu_channel)
    # with a resistor the current comes from the voltages: none needs to be shown
    current = reading(qd, a.meter or a.psu, a.meter_channel, "A") if a.resistor <= 0 else None
    voltage = reading(qd, a.vmeter, a.vmeter_channel, "V") if a.vmeter else None
    if a.resistor > 0 and not voltage:
        sys.exit("--resistor needs --vmeter: the diode's voltage")
    # the supply's measured voltage, for the current through the resistor
    supply = reading(qd, a.psu, None, "V") if a.resistor > 0 else None
    table = qd.results(["U_D[V]" if voltage else "U[V]", "I[A]"], name=a.name)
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
            x = voltage.read(avg=3) if voltage else u
            if supply:
                i = max(0.0, (supply.read(avg=3) - x) / a.resistor)
            else:
                i = current.wait_stable(a.tol, 1.0) if a.tol > 0 else current.read(avg=3)
            table.add(x, i)
            print(f"{u:8.4f} V  {x:8.4f} V  {i * 1000:9.4f} mA")
    finally:
        psu.output = False
    qd.mark(a.name, f"{a.points} points {a.start}..{a.stop} V")
