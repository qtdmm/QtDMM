# Copyright (c) 2026 The QtDMM developers
# SPDX-License-Identifier: GPL-3.0-or-later
"""qtdmm.node: the protocol of a logic node in Python, without QtDMM."""

import io
import json
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

import qtdmm.node as node  # noqa: E402


def serve(step, messages, outputs):
    node.step(step)
    out = io.StringIO()
    node.run(outputs, stdin=io.StringIO("".join(json.dumps(m) + "\n" for m in messages)), stdout=out)
    return [json.loads(line) for line in out.getvalue().splitlines()]


class NodeTest(unittest.TestCase):
    def test_outputs_first_then_answers(self):
        lines = serve(lambda v, t: {"y1": v.v1 * 2, "y2": None},
                      [{"seq": 1, "t": 0.5, "v": {"v1": 3}}], {"y1": "W", "y2": "V"})
        self.assertEqual(lines[0], {"outputs": [["y1", "W"], ["y2", "V"]]})
        self.assertEqual(lines[1], {"seq": 1, "y": {"y1": 6.0, "y2": None}})

    def test_inputs_by_name(self):
        seen = []
        serve(lambda v, t: seen.append((v.v1, v.v1_2, v["v1.2"], v.v3, "v1" in v, t)) or {},
              [{"seq": 1, "t": 2, "v": {"v1": 1.5, "v1.2": 0.25}}], {"y1": ""})
        self.assertEqual(seen, [(1.5, 0.25, 0.25, None, True, 2.0)])

    def test_value_by_number(self):
        seen = []
        serve(lambda v, t: seen.append((v.value(1), v.value(1, 2), v.value(2), v.value("1"))) or {},
              [{"seq": 1, "t": 0, "v": {"v1": 1.5, "v1.2": 0.25}}], {"y1": ""})
        self.assertEqual(seen, [(1.5, 0.25, None, 1.5)])

    def test_state_and_gaps(self):
        state = {"n": 0}

        def count(v, t):
            state["n"] += 1
            return {"y1": state["n"], "y2": float("nan"), "y3": "x"}

        lines = serve(count, [{"seq": i, "v": {}} for i in (1, 2)], {"y1": "", "y2": "", "y3": ""})
        self.assertEqual([m["y"]["y1"] for m in lines[1:]], [1.0, 2.0])
        self.assertIsNone(lines[2]["y"]["y2"])
        self.assertIsNone(lines[2]["y"]["y3"])

    def test_error_goes_on(self):
        def fail(v, t):
            if v.v1 == 2:
                raise ValueError("two")
            return {"y1": v.v1}

        err, sys.stderr = sys.stderr, io.StringIO()
        try:
            lines = serve(fail, [{"seq": i, "v": {"v1": i}} for i in (1, 2, 3)], {"y1": ""})
        finally:
            sys.stderr = err
        self.assertEqual(lines[2], {"seq": 2, "error": "ValueError: two"})
        self.assertEqual(lines[3], {"seq": 3, "y": {"y1": 3.0}})

    def test_not_a_dict(self):
        lines = serve(lambda v, t: 5, [{"seq": 1, "v": {}}], {"y1": ""})
        self.assertIn("not a dict", lines[1]["error"])


class SetupPrint(unittest.TestCase):
    def test_print_before_run(self):
        """As QtDMM's node, a print() before run() goes to stderr, not into
        the protocol (R29-04)."""
        import os
        import subprocess
        script = ("import qtdmm.node as node\nprint('setup')\n"
                  "@node.step\ndef s(v, t):\n    return {}\nnode.run(outputs={'y': ''})\n")
        env = dict(os.environ, QTDMM_NODE="1",
                   PYTHONPATH=str(Path(__file__).resolve().parent.parent))
        p = subprocess.run([sys.executable, "-c", script], input="", capture_output=True,
                           text=True, env=env, timeout=30)
        self.assertEqual(p.stdout.splitlines(), ['{"outputs": [["y", ""]]}'])
        self.assertIn("setup", p.stderr)


if __name__ == "__main__":
    unittest.main()
