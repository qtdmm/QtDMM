# Copyright (c) 2026 The QtDMM developers
# SPDX-License-Identifier: GPL-3.0-or-later
"""Dew point from temperature (input 1, °C) and relative humidity (input 2, %).

Magnus formula; below 0 °C over ice, with its own constants (frost point).
"frost" is 1 when the result is a frost point.
"""
import math
import qtdmm.node as node

OVER_WATER = (17.62, 243.12)   # -45 .. 60 °C
OVER_ICE = (22.46, 272.62)     # -65 .. 0 °C


@node.step
def step(v, t):
    if v.v1 is None or v.v2 is None or not 0 < v.v2 <= 100:
        return {}
    a, b = OVER_ICE if v.v1 < 0 else OVER_WATER
    g = math.log(v.v2 / 100) + a * v.v1 / (b + v.v1)
    return {"dewpoint": b * g / (a - g), "frost": 1.0 if v.v1 < 0 else 0.0}


node.run(outputs={"dewpoint": "°C", "frost": ""})
