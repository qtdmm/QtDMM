#!/usr/bin/env python3
# Copyright (c) 2026 The QtDMM developers
# SPDX-License-Identifier: GPL-3.0-or-later
"""tools/testcontroller2qtdmm.py on device files written for this test.

The files it makes have to be those in tests/data/testcontroller/expected,
which test_scpidescription reads as QtDMM does. After a wanted change:
tests/test_testcontroller.py --update
"""

import contextlib
import importlib.util
import io
import json
import os
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.join(HERE, "data", "testcontroller")
EXPECTED = os.path.join(DATA, "expected")
sys.dont_write_bytecode = True
spec = importlib.util.spec_from_file_location("testcontroller2qtdmm", os.path.join(HERE, "..", "tools", "testcontroller2qtdmm.py"))
tool = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tool)
SOURCES = [os.path.join(DATA, n) for n in ("meter.txt", "supply.txt", "fields.txt")]


def run(*args):
    out = io.StringIO()
    with contextlib.redirect_stdout(out):
        code = tool.main(list(args))
    return code, out.getvalue()


def convert(text, *args):
    """The report and the files made of the device file @p text."""
    with tempfile.TemporaryDirectory() as folder:
        source = os.path.join(folder, "device.txt")
        with open(source, "w", encoding="utf-8") as f:
            f.write(text)
        _, report = run("-o", os.path.join(folder, "out"), source, *args)
        made = {}
        if os.path.isdir(os.path.join(folder, "out")):
            for name in os.listdir(os.path.join(folder, "out")):
                with open(os.path.join(folder, "out", name), encoding="utf-8") as f:
                    made[name] = json.load(f)
        return report, made


HEAD = "#idString ACME,X1,\n#name Acme X1\n"


class Converter(unittest.TestCase):
    maxDiff = None

    def test_expected(self):
        with tempfile.TemporaryDirectory() as folder:
            code, _ = run("-o", folder, *SOURCES)
            self.assertEqual(code, 0)
            self.assertEqual(sorted(os.listdir(folder)), sorted(os.listdir(EXPECTED)))
            for name in os.listdir(folder):
                with open(os.path.join(folder, name), encoding="utf-8") as made, \
                        open(os.path.join(EXPECTED, name), encoding="utf-8") as expected:
                    self.assertEqual(made.read(), expected.read(), name)

    def test_left_out_is_told(self):
        _, report = run("--list", *SOURCES)
        for part in ("line 23: QtDMM does not send what is sent when connecting: *RST;SYST:REM", "'Delay' is a script (line 24)", "the key is made without it",
                     "does not know the function 'VOLT:RAT'", "'CONF:TEMP #' cannot be sent", "1 setup controls", "not even off: OUTP OFF",
                     "unit 'widgets' kept"):
            self.assertIn(part, report)

    def test_not_guessed(self):
        for text, why in (
            ("#driver Modbus\n", "no SCPI instrument"),
            ("#value U V D3\n", "no #askValues"),
            ("#value U V D3\n#value I A D3\n#value P W D3\n#askValues A?;B?\n", "2 questions for 3 values"),
            ("#value U V D3\n#askValues VOLT 5\n", "no plain question"),
            ("#value U V D3\n#askValues get?\n#scpiCmd get? #pgm#\nx\n", "is a script"),
            ("#value U V D3\n#askValues A?\n#askValuesMathFormat abs(value)\n", "calculated"),
            ("#value U V D3\n#askValues [mode:M]A?;B?\n", "depend on the mode"),
            ("#value U V D3 M1\n#value I A D3 M2\n#askValues A?\n#cmdMode M1 X\n#cmdMode M2 Y\n", "depends on the mode"),
            ("#value U V D3 M1\n#value I A D3 M2\n#askValues A?\n#cmdMode M1 VOLT\n#cmdMode M2 CURR\n", "--function"),
        ):
            report, made = convert(HEAD + text)
            self.assertEqual(made, {}, text)
            self.assertIn(why, report, text)

    def test_function_by_hand(self):
        text = HEAD + "#value U V D3 M1\n#value I A D3 M2\n#askValues A?\n#cmdMode M1 VOLT\n#cmdMode M2 CURR\n"
        _, made = convert(text, "--function", "FUNC?")
        self.assertEqual(made["acme_x1.json"]["values"], [{"query": "A?", "function": "FUNC?"}])

    def test_nothing_overwritten(self):
        with tempfile.TemporaryDirectory() as folder:
            target = os.path.join(folder, "acme_pm3.json")
            with open(target, "w", encoding="utf-8") as f:
                f.write("mine")
            run("-o", folder, SOURCES[2])
            with open(target, encoding="utf-8") as f:
                self.assertEqual(f.read(), "mine")
            run("-o", folder, "--force", SOURCES[2])
            with open(target, encoding="utf-8") as f:
                self.assertNotEqual(f.read(), "mine")


if __name__ == "__main__":
    if "--update" in sys.argv:
        print(run("--force", "-o", EXPECTED, *SOURCES)[1])
    else:
        unittest.main()
