# Copyright (c) 2026 The QtDMM developers
# SPDX-License-Identifier: GPL-3.0-or-later
"""Charge or discharge phase of a battery from its current (input 1, A).

"phase" is 1 while charging (current above REST), -1 while discharging
(below -REST), 0 at rest. "charge" counts the Ah moved since the node
started: up while charging, down while discharging. "phase_s" is the time
in s since the phase began.
"""
import qtdmm.node as node

REST = 0.05   # A: smaller currents are rest
state = {"phase": 0, "since": 0.0, "ah": 0.0, "last": None}


@node.step
def step(v, t):
    if v.v1 is None:
        state["last"] = None
        return {}
    if state["last"] is not None:
        last_t, last_i = state["last"]
        state["ah"] += (last_i + v.v1) / 2 * (t - last_t) / 3600   # trapezoid
    state["last"] = (t, v.v1)
    phase = 1 if v.v1 > REST else -1 if v.v1 < -REST else 0
    if phase != state["phase"]:
        state["phase"] = phase
        state["since"] = t
    return {"phase": phase, "charge": state["ah"], "phase_s": t - state["since"]}


node.run(outputs={"phase": "", "charge": "Ah", "phase_s": "s"})
