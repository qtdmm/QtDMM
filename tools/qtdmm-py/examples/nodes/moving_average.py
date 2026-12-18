# Copyright (c) 2026 The QtDMM developers
# SPDX-License-Identifier: GPL-3.0-or-later
"""Moving average over the last WINDOW seconds, plus its minimum and maximum."""
from collections import deque
import qtdmm.node as node

WINDOW = 10.0   # s
values = deque()   # (t, value)


@node.step
def step(v, t):
    if v.v1 is not None:
        values.append((t, v.v1))
    while values and values[0][0] < t - WINDOW:
        values.popleft()
    if not values:
        return {}
    xs = [x for _, x in values]
    return {"mean": sum(xs) / len(xs), "min": min(xs), "max": max(xs)}


node.run(outputs={"mean": "", "min": "", "max": ""})
