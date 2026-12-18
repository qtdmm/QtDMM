# Copyright (c) 2026 The QtDMM developers
# SPDX-License-Identifier: GPL-3.0-or-later
"""Two-point control: on above ON_ABOVE, off below OFF_BELOW.

A logic node: QtDMM calls step() with every reading of the leading input.
v.v1 is the first input's main value, v.v1_2 its second value, v.v2 the
second input's ... (None when there is none); t is the time in s since the
node started. The outputs are the dict step() returns; a missing or None
value is a gap. print() goes to the script console.
"""
import qtdmm.node as node

ON_ABOVE = 25.5
OFF_BELOW = 24.5
state = {"on": False}


@node.step
def step(v, t):
    if v.v1 is None:
        return {}
    if v.v1 > ON_ABOVE:
        state["on"] = True
    elif v.v1 < OFF_BELOW:
        state["on"] = False
    return {"on": 1.0 if state["on"] else 0.0}


node.run(outputs={"on": ""})
