# Copyright (c) 2026 The QtDMM developers
# SPDX-License-Identifier: GPL-3.0-or-later
"""A logic node in Python: QtDMM calls it with every reading of its
leading input and takes what it returns as the node's values.

    import qtdmm.node as node

    state = {"on": False}

    @node.step
    def step(v, t):              # v.v1, v.v1_2 ... in base units, t in s
        if v.v1 > 25.5:
            state["on"] = True
        if v.v1 < 24.5:
            state["on"] = False
        return {"y1": 1.0 if state["on"] else 0.0}

    node.run(outputs={"y1": "W"})

The inputs are named as in a formula node: v1 is the first device's main
value, v1_2 its second value (v1.2 in a formula); a value that is missing
or too old is None. step() returns a dict of the outputs; one missing or
None is a gap. State kept between calls (globals, a dict, a class) stays
as long as the node runs. print() goes to QtDMM's script output.

Protocol (one JSON line each way, on stdin and stdout): QtDMM sends
{"seq": n, "t": seconds, "v": {"v1": 1.5, "v1.2": 0.1}}; the node answers
{"seq": n, "y": {"y1": 2.0}} or {"seq": n, "error": "text"}. Before the
first it says {"outputs": [["y1", "W"]]}. The end of stdin ends it.
"""

import json
import math
import os
import sys
import traceback

__all__ = ["step", "run", "Inputs"]

_step = None

# As QtDMM's node: stdout is the protocol from the start, so a print()
# before run() (the script's setup) goes to its output too (R29-04)
_protocol = None
if os.environ.get("QTDMM_NODE"):
    _protocol = sys.stdout
    sys.stdout = sys.stderr


def step(function):
    """Marks @p function(v, t) as the node's computation, called per reading."""
    global _step
    _step = function
    return function


class Inputs:
    """The inputs of one call: v.v1, v.v1_2 ..., None when one has no value."""

    def __init__(self, values):
        self._values = {str(k).replace(".", "_"): v for k, v in values.items()}

    def __getattr__(self, name):
        if name.startswith("_"):
            raise AttributeError(name)
        return self._values.get(name)

    def __getitem__(self, name):
        return self._values.get(str(name).replace(".", "_"))

    def value(self, n, k=1):
        """Value k of input n (1, 1 is v1, 1, 2 is v1_2); None when it has none."""
        n, k = int(n), int(k)
        return self._values.get(f"v{n}" if k == 1 else f"v{n}_{k}")

    def __contains__(self, name):
        return self[name] is not None

    def __repr__(self):
        return f"Inputs({self._values!r})"


def _number(value):
    """A finite float, or None (a gap)."""
    if value is None:
        return None
    try:
        f = float(value)
    except (TypeError, ValueError):
        return None
    return f if math.isfinite(f) else None


def _answer(function, message):
    """The reply to one message from QtDMM."""
    seq = message.get("seq")
    try:
        result = function(Inputs(message.get("v") or {}), float(message.get("t", 0.0)))
    except Exception as e:   # noqa: BLE001 - any error of the user's step: told, the node goes on
        traceback.print_exc(file=sys.stderr)
        return {"seq": seq, "error": f"{type(e).__name__}: {e}"}
    if result is None:
        result = {}
    if not isinstance(result, dict):
        return {"seq": seq, "error": f"step() returned {type(result).__name__}, not a dict of the outputs"}
    return {"seq": seq, "y": {str(k): _number(v) for k, v in result.items()}}


def run(outputs, stdin=None, stdout=None):
    """Serves QtDMM until it closes stdin. @p outputs: {"y1": "W", ...} -
    the outputs' names and units, in this order."""
    if _step is None:
        raise RuntimeError("no @node.step function")
    channel = stdout or _protocol or sys.stdout
    source = stdin or sys.stdin
    if stdout is None and _protocol is None:
        sys.stdout = sys.stderr   # print() of the script: its output, not the protocol

    def send(obj):
        channel.write(json.dumps(obj) + "\n")
        channel.flush()

    send({"outputs": [[str(name), str(unit)] for name, unit in dict(outputs).items()]})
    for line in source:
        line = line.strip()
        if not line:
            continue
        try:
            message = json.loads(line)
        except ValueError:
            continue
        send(_answer(_step, message))
