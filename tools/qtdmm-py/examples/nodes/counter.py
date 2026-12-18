# Copyright (c) 2026 The QtDMM developers
# SPDX-License-Identifier: GPL-3.0-or-later
"""Counts how often the input rises above LEVEL.

It counts again only after the input fell below LEVEL - HYSTERESIS, so
noise near the level does not count twice. Restarting the node starts the
count at 0.
"""
import qtdmm.node as node

LEVEL = 5.0
HYSTERESIS = 0.2
state = {"above": False, "count": 0}


@node.step
def step(v, t):
    if v.v1 is None:
        return {"count": state["count"]}
    if not state["above"] and v.v1 > LEVEL:
        state["above"] = True
        state["count"] += 1
    elif state["above"] and v.v1 < LEVEL - HYSTERESIS:
        state["above"] = False
    return {"count": state["count"]}


node.run(outputs={"count": ""})
