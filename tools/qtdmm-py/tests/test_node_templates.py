# Copyright (c) 2026 The QtDMM developers
# SPDX-License-Identifier: GPL-3.0-or-later
"""The node templates in examples/nodes: each run as QtDMM runs it."""

import json
import os
import subprocess
import sys
import unittest
from pathlib import Path

PACKAGE = Path(__file__).resolve().parent.parent
NODES = PACKAGE / "examples" / "nodes"


def run(name, readings):
    """readings: (t, {"v1": .., ...}); the outputs and the answers' y."""
    env = dict(os.environ, PYTHONPATH=str(PACKAGE), QTDMM_RUNNER="1", QTDMM_NODE="1")
    stdin = "".join(json.dumps({"seq": i, "t": t, "v": v}) + "\n" for i, (t, v) in enumerate(readings))
    done = subprocess.run([sys.executable, str(NODES / name)], input=stdin, capture_output=True,
                          text=True, env=env, timeout=30, check=False)
    lines = [json.loads(line) for line in done.stdout.splitlines()]
    assert lines and "outputs" in lines[0], done.stderr
    answers = lines[1:]
    assert all("error" not in a for a in answers), done.stderr
    return [o[0] for o in lines[0]["outputs"]], [a["y"] for a in answers]


class TemplateTest(unittest.TestCase):
    def test_all_answer(self):
        for path in sorted(NODES.glob("*.py")):
            with self.subTest(path.name):
                _, ys = run(path.name, [(0, {"v1": 1.0, "v2": 50.0}), (1, {})])
                self.assertEqual(len(ys), 2)

    def test_thermostat(self):
        _, ys = run("thermostat.py", [(i, {"v1": x}) for i, x in enumerate([24, 26, 25, 24])])
        self.assertEqual([y["on"] for y in ys], [0, 1, 1, 0])

    def test_counter(self):
        xs = [0, 6, 4.9, 6, 4, 6, 6]   # 4.9 is within the hysteresis: no second count
        _, ys = run("counter.py", [(i, {"v1": x}) for i, x in enumerate(xs)])
        self.assertEqual([y["count"] for y in ys], [0, 1, 1, 1, 1, 2, 2])

    def test_dewpoint(self):
        _, ys = run("dewpoint.py", [(0, {"v1": 20.0, "v2": 50.0}), (1, {"v1": -5.0, "v2": 80.0}),
                                    (2, {"v1": 20.0, "v2": 0.0})])
        self.assertAlmostEqual(ys[0]["dewpoint"], 9.26, places=1)
        self.assertEqual(ys[0]["frost"], 0)
        self.assertAlmostEqual(ys[1]["dewpoint"], -7.7, places=0)
        self.assertEqual(ys[1]["frost"], 1)
        self.assertIsNone(ys[2].get("dewpoint"))

    def test_moving_average(self):
        _, ys = run("moving_average.py", [(0, {"v1": 1}), (5, {"v1": 3}), (20, {"v1": 5})])
        self.assertEqual([y["mean"] for y in ys], [1, 2, 5])
        self.assertEqual(ys[1]["min"], 1)

    def test_charge_phase(self):
        _, ys = run("charge_phase.py", [(0, {"v1": 1.0}), (3600, {"v1": 1.0}), (3601, {"v1": 0.0}),
                                        (3602, {"v1": -2.0})])
        self.assertEqual([y["phase"] for y in ys], [1, 1, 0, -1])
        self.assertAlmostEqual(ys[1]["charge"], 1.0, places=6)
        self.assertEqual(ys[1]["phase_s"], 3600)
        self.assertEqual(ys[3]["phase_s"], 0)


if __name__ == "__main__":
    unittest.main()
