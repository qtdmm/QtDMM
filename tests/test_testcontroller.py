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
SOURCES = [os.path.join(DATA, n) for n in ("meter.txt", "supply.txt", "fields.txt", "outputs.txt")]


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
SUPPLY = HEAD + """#interfaceType PS
#value U V D3
#value I A D3
#askValues MEAS:VOLT?;MEAS:CURR?
#interface readVoltage 0
#interface readCurrent 1
#interface setVoltage VOLT (value)
#interface getVoltage VOLT?
#interface setCurrent CURR (value)
#interface getCurrent CURR?
#interface setOn OUTP (value)
#interface getOn OUTP?
#cmdSetup number Voltage Main
:read: VOLT?
:write: VOLT
Volt 0 30
#cmdSetup number Current Main
:write: CURR #
Amps 0 2.5
"""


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
        for part in ("line 23: not sent when connecting: *RST; SYST:REM; OUTP ON", "'Delay' is a script (line 24)", "the key is made without it",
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

    def test_supply(self):
        report, made = convert(SUPPLY)
        self.assertEqual(made["acme_x1.json"]["supply"], {
            "channels": [{"name": "CH1", "uMax": 30, "iMax": 2.5}], "measure": {"voltage": "MEAS:VOLT?", "current": "MEAS:CURR?"},
            "voltage": "VOLT", "current": "CURR", "output": {"query": "OUTP?", "on": "OUTP 1", "off": "OUTP 0"}})
        self.assertIn("check limits", report)
        # the channel's number in the commands
        two = SUPPLY.replace("PS\n", "PS PS:2\n").replace("#value I A D3\n", "#value I A D3\n#value U2 V D3\n#value I2 A D3\n")
        two = two.replace("MEAS:VOLT?;MEAS:CURR?", "V1O?;I1O?;V2O?;I2O?").replace("readVoltage 0", "readVoltage 0 2").replace("readCurrent 1", "readCurrent 1 3")
        for word in ("VOLT", "CURR", "OUTP"):
            two = two.replace("t%s %s" % ({"VOLT": "Voltage", "CURR": "Current", "OUTP": "On"}[word], word), "t%s %s(channel)" % ({"VOLT": "Voltage", "CURR": "Current", "OUTP": "On"}[word], word))
        _, made = convert(two)
        supply = made["acme_x1.json"]["supply"]
        self.assertEqual((supply["measure"]["voltage"], supply["voltage"], supply["output"]["off"]), ("V{ch}O?", "VOLT{ch}", "OUTP{ch} 0"))
        self.assertEqual(supply["channels"], [{"name": "CH1"}, {"name": "CH2"}])   # the pages write VOLT, not VOLT1

    def test_supply_not_guessed(self):
        """What is not clear leaves the supply as it was: only read."""
        for old, new, why in (
            ("#interface readVoltage 0\n", "", "no readVoltage"),
            ("readVoltage 0", "readVoltage 1", "no answer of its own in V"),
            ("setVoltage VOLT (value)", "setVoltage VSET:(value)", "not behind the command"),
            ("setVoltage VOLT (value)", "setVoltage A;B;VOLT (value)", "no plain command"),
            ("getVoltage VOLT?", "getVoltage MEAS:VOLT?", "does not read back"),
            ("#interface getCurrent CURR?\n", "", "no getCurrent"),
            ("#interface getOn OUTP?\n", "", "no getOn"),
            ("getOn OUTP?", "getOn get(value)", "no plain question"),
            ("setOn OUTP (value)", "setOn (value) ? x : y", "no plain command"),
            (":read: VOLT?\n", ":read: VOLT?\n:readformat: xf\n", "more than a number"),
            ("setVoltage VOLT (value)", "setVoltage INST (channel);VOLT (value)", "does not read back"),
            ("#interface setOn", "#interface setVoltage OTHER (value)\n#interface setOn", "more than one setVoltage"),
        ):
            self.assertIn(old, SUPPLY)
            report, made = convert(SUPPLY.replace(old, new, 1))
            self.assertEqual([v["query"] for v in made["acme_x1.json"].get("values", [])], ["MEAS:VOLT?", "MEAS:CURR?"], why)
            self.assertNotIn("supply", made["acme_x1.json"], why)
            self.assertIn("only read, not set: ", report)
            self.assertIn(why, report)

    def test_supply_without_limit(self):
        for old, new in (("Volt 0 30\n", ""), ("Volt 0 30", "Volt 0 MaxVoltage"), ("Volt 0 30", "Percent 0 100"),
                         ("#cmdSetup number Current", "#cmdSetup number Voltage Other\n:write: VOLT\nVolt 0 60\n#cmdSetup number Current")):
            report, made = convert(SUPPLY.replace(old, new, 1))
            self.assertEqual(made["acme_x1.json"]["supply"]["channels"], [{"name": "CH1", "iMax": 2.5}], new)
            self.assertIn('add "uMax"', report)
            self.assertNotIn("a supply that QtDMM sets", report)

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
