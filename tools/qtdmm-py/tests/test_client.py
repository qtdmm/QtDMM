# Copyright (c) 2026 The QtDMM developers
# SPDX-License-Identifier: GPL-3.0-or-later
"""The package and its examples against a small stand-in for QtDMM's SCPI
server: it keeps setpoints, outputs and the results table and logs every
command. The real server is tested in tests/test_scpi.cpp."""

import json
import math
import os
import re
import socket
import subprocess
import sys
import threading
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
sys.path.insert(0, str(ROOT))

import qtdmm  # noqa: E402


def split(line):
    """Commands of a program message, split at ';' outside quotes."""
    out, part, quote = [], "", False
    for c in line:
        if c == '"':
            quote = not quote
        if c == ";" and not quote:
            out.append(part)
            part = ""
        else:
            part += c
    out.append(part)
    return [p.strip() for p in out]


class FakeQtdmm:
    """Enough of QtDMM's SCPI server for the client: INST:SEL, SOUR/OUTP,
    READ?, QTDMM:RESult, MARK, INIT/ABOR, SYST:ERR?."""

    def __init__(self, devices=("PSU", "DMM", "GEN", "OLD")):
        self.devices = list(devices)
        self.selected = None
        self.state = {}       # (device, key) -> value
        self.columns, self.rows, self.name = [], [], ""
        self.log_x = False
        self.log, self.errors, self.marks = [], [], []
        self.alarms = {}      # device -> [alarm dicts]
        self.recording = False
        self.supply_current = True   # False: a supply that reads its voltage only, as QtDMM's simulated one
        self.srv = socket.socket()
        self.srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.srv.bind(("127.0.0.1", 0))
        self.srv.listen(4)
        self.port = self.srv.getsockname()[1]
        threading.Thread(target=self._serve, daemon=True).start()

    def close(self):
        self.srv.close()

    def _serve(self):
        while True:
            try:
                conn, _ = self.srv.accept()
            except OSError:
                return
            threading.Thread(target=self._client, args=(conn,), daemon=True).start()

    def _client(self, conn):
        buf = b""
        with conn:
            while True:
                data = conn.recv(4096)
                if not data:
                    return
                buf += data
                while b"\n" in buf:
                    line, buf = buf.split(b"\n", 1)
                    answers = [a for a in (self.run(c) for c in split(line.decode())) if a is not None]
                    if answers:
                        conn.sendall((";".join(answers) + "\n").encode())

    def error(self, code, text):
        self.errors.append(f'{code},"{text}"')

    def read(self):
        """The supply's own reading is a diode's current at its voltage."""
        u = self.state.get((self.selected, "VOLT1"), 0.0)
        return 1e-9 * (2.718281828 ** (u / 0.045) - 1) if self.selected == "PSU" else 0.5

    def run(self, cmd):
        cmd = cmd.lstrip(":")
        self.log.append(cmd)
        head, _, args = cmd.partition(" ")
        h = head.upper()
        unq = args.strip().strip('"')
        if h == "SYSTEM:ERROR?":
            return self.errors.pop(0) if self.errors else '0,"No error"'
        if h in ("*CLS",):
            self.errors.clear()
            return None
        if h == "*OPC?":
            return "1"
        if h == "*IDN?":
            return "QtDMM,Fake,0,1"
        if h == "INSTRUMENT:SELECT":
            if unq.upper() not in self.devices:
                return self.error(-224, "Illegal parameter value")
            self.selected = unq.upper()
            return None
        if h == "INSTRUMENT:CATALOG?":
            return ",".join(f'"{d}"' for d in self.devices)
        m = re.fullmatch(r"SOURCE(\d):(VOLTAGE|CURRENT|FREQUENCY|FUNCTION|VOLTAGE:OFFSET)(\?)?", h)
        if m:
            key = m.group(2)[:4] + m.group(1) + ("OFFS" if "OFFSET" in m.group(2) else "")
            if m.group(3):
                v = self.state.get((self.selected, key), 0)
                return f'"{v}"' if isinstance(v, str) else f"{float(v):+E}"
            if key.startswith("VOLT") and float(args) > 30 and self.selected == "PSU":
                return self.error(-222, "Data out of range; above the limit")
            self.state[(self.selected, key)] = unq if key.startswith("FUNC") else float(args)
            return None
        m = re.fullmatch(r"OUTPUT(\d)(\?)?", h)
        if m:
            if m.group(2):
                return "1" if self.state.get((self.selected, "OUTP" + m.group(1))) else "0"
            self.state[(self.selected, "OUTP" + m.group(1))] = args.strip().upper() == "ON"
            return None
        if h == "READ?":
            if self.selected == "OLD":
                self.error(-230, "Data corrupt or stale")
                return "9.91E+37"
            return f"{self.read():+E}"
        if h == "QTDMM:REMOTE:TOKEN":
            self.token = unq
            return None
        if h == "QTDMM:CHANNEL:CATALOG?":
            return ('1,"voltage.dc","V",2,"current.dc","A"' if self.selected == "PSU" and self.supply_current
                    else '1,"voltage.dc","V"' if self.selected in ("PSU", "DMM") else "")
        if h == "UNIT?":
            return '"A"'
        if h == "QTDMM:RESULT:COLUMNS":
            self.columns, self.rows = [c.strip().strip('"') for c in split_args(args)], []
            self.log_x = False
            return None
        if h == "QTDMM:RESULT:AXIS:X:LOG":
            self.log_x = args.strip().upper() in ("ON", "1")
            return None
        if h == "QTDMM:RESULT:NAME":
            self.name = unq
            return None
        if h == "QTDMM:RESULT:ROW":
            row = [float(x) for x in args.split(",")]
            if len(row) != len(self.columns):
                return self.error(-109, "Missing parameter")
            self.rows.append(row)
            return None
        if h == "QTDMM:RESULT:COUNT?":
            return str(len(self.rows))
        if h == "QTDMM:RESULT:CLEAR":
            self.rows = []
            return None
        if h == "QTDMM:ALARM:DEFINE?":
            return json.dumps(self.alarms.get(self.selected, []))
        if h == "QTDMM:ALARM:DEFINE":
            alarm = json.loads(args)
            rest = [a for a in self.alarms.get(self.selected, []) if a["name"] != alarm["name"]]
            self.alarms[self.selected] = rest + [alarm]
            return None
        if h == "QTDMM:ALARM:DELETE":
            self.alarms[self.selected] = [a for a in self.alarms.get(self.selected, []) if a["name"] != unq]
            return None
        if h == "QTDMM:ALARM:LIST?":
            return ",".join(f'"{a["name"]}",OFF' for a in self.alarms.get(self.selected, [])) or '""'
        if h == "QTDMM:MARK":
            self.marks.append(split_args(args)[0].strip('"'))
            return None
        if h == "QTDMM:OUTPUT:ALL:OFF":
            for k in list(self.state):
                if k[1].startswith("OUTP"):
                    self.state[k] = False
            return None
        if h in ("INITIATE", "ABORT", "QTDMM:RECORD:SAVE", "QTDMM:REMOTE:HOLD"):
            self.recording = h == "INITIATE" or (self.recording and h != "ABORT")
            return None
        return self.error(-113, "Undefined header")


def split_args(args):
    out, part, quote = [], "", False
    for c in args:
        if c == '"':
            quote = not quote
        if c == "," and not quote:
            out.append(part)
            part = ""
        else:
            part += c
    out.append(part)
    return out


class ClientTest(unittest.TestCase):
    def setUp(self):
        self.fake = FakeQtdmm()

    def tearDown(self):
        self.fake.close()

    def test_sweep(self):
        self.assertEqual(qtdmm.sweep(0, 1, 3), [0, 0.5, 1])
        log = qtdmm.sweep(10, 1000, 3, log=True)
        self.assertAlmostEqual(log[1], 100)
        self.assertEqual(qtdmm.sweep(5, 9, 1), [5.0])
        with self.assertRaises(ValueError):
            qtdmm.sweep(0, 10, 3, log=True)

    def test_supply_and_results(self):
        with qtdmm.connect(port=self.fake.port) as qd:
            self.assertEqual(qd.devices(), ["PSU", "DMM", "GEN", "OLD"])
            psu = qd.device("PSU")
            psu.voltage = 0.6
            psu.current = 0.05
            psu.output = True
            self.assertAlmostEqual(psu.voltage, 0.6)
            self.assertTrue(psu.output)
            self.assertIn("INSTrument:SELect \"PSU\"", self.fake.log)
            self.assertIn("SOURce1:VOLTage 0.6", self.fake.log)
            table = qd.results(["U[V]", "I[A]"], name="D1")
            table.add(0.6, psu.read())
            self.assertEqual(len(table), 1)
            self.assertEqual(self.fake.columns, ["U[V]", "I[A]"])
            self.assertEqual(self.fake.name, "D1")
            with self.assertRaises(ValueError):
                table.add(1)
            with self.assertRaises(qtdmm.ScpiError) as e:
                psu.voltage = 50
            self.assertEqual(e.exception.code, -222)
            self.assertIn("limit", e.exception.message)
            # the connection works on after an error
            self.assertAlmostEqual(psu.voltage, 0.6)
        # closing switched off what the script switched on
        self.assertFalse(self.fake.state[("PSU", "OUTP1")])

    def test_hold_keeps_outputs(self):
        with qtdmm.connect(port=self.fake.port) as qd:
            qd.device("PSU").channel(2).output = True
            qd.hold()
        self.assertTrue(self.fake.state[("PSU", "OUTP2")])

    def test_unknown_device(self):
        with qtdmm.connect(port=self.fake.port) as qd:
            with self.assertRaises(qtdmm.ScpiError) as e:
                qd.device("NOPE")
            self.assertEqual(e.exception.code, -224)

    def test_generator(self):
        with qtdmm.connect(port=self.fake.port) as qd:
            gen = qd.device("GEN")
            gen.function = "SIN"
            gen.frequency = 1e3
            gen.amplitude = 2
            gen.offset = 0.5
            self.assertEqual(gen.function, "SIN")
            self.assertEqual(gen.frequency, 1000)
            self.assertEqual(gen.amplitude, 2)
            self.assertEqual(gen.offset, 0.5)
            gen.function = "Sinc"
            self.assertIn('SOURce1:FUNCtion "Sinc"', self.fake.log)

    def test_read_and_stable(self):
        with qtdmm.connect(port=self.fake.port) as qd:
            dmm = qd.device("DMM")
            self.assertEqual(dmm.read(avg=2, interval=0), 0.5)
            self.assertEqual(dmm.unit, "A")
            self.assertEqual(dmm.wait_stable(0.01, seconds=0.2, interval=0.05), 0.5)

    def test_recording_and_mark(self):
        with qtdmm.connect(port=self.fake.port) as qd:
            with qd.recording(save="run.csv"):
                self.assertTrue(self.fake.recording)
                qd.mark("here", "a note")
            self.assertFalse(self.fake.recording)
            self.assertIn('QTDMM:RECord:SAVE "run.csv"', self.fake.log)
            self.assertEqual(self.fake.marks, ["here"])

    def test_alarms(self):
        with qtdmm.connect(port=self.fake.port) as qd:
            dmm = qd.device("DMM")
            dmm.set_alarm("hot", condition="above", a=60, mark_graph=False, message='say "hot"; now')
            dmm.set_alarm("hot", seconds=2)
            self.assertEqual(dmm.alarms(), [{"name": "hot", "condition": "above", "a": 60, "mark-graph": False,
                                             "message": 'say "hot"; now', "seconds": 2}])
            self.assertEqual(dmm.alarm_states(), {"hot": "off"})
            dmm.delete_alarm("hot")
            self.assertEqual(dmm.alarms(), [])

    def test_channel_for(self):
        with qtdmm.connect(port=self.fake.port) as qd:
            psu = qd.device("PSU")
            self.assertEqual(psu.channels(), [(1, "voltage.dc", "V"), (2, "current.dc", "A")])
            self.assertEqual(psu.channel_for("A")._channel, 2)
            self.assertIsNone(qd.device("DMM").channel_for("A"))
            self.assertIsNone(qd.device("GEN").channel_for("V"))

    def test_channel_catalog_regex(self):
        # same matches as the old pattern with alternation, also with doubled quotes
        old = re.compile(r'(\d+),"((?:[^"]|"")*)","((?:[^"]|"")*)"')
        for answer in ['1,"voltage.dc","V",2,"current.dc","A"', '3,"say ""hi""","",4,"x","Ohm"',
                       '', '5,"""",""""""', '1,"open']:
            self.assertEqual(qtdmm._CHANNEL_RE.findall(answer), old.findall(answer), answer)
        # a long unterminated string: linear, no backtracking blow-up
        self.assertEqual(qtdmm._CHANNEL_RE.findall('1,"' + '""' * 20000 + 'x'), [])

    def test_stale_reading_is_nan(self):
        with qtdmm.connect(port=self.fake.port) as qd:
            self.assertTrue(math.isnan(qd.device("OLD").read(avg=2, interval=0)))
            self.assertEqual(qd.device("DMM").read(), 0.5)   # the queue was drained

    def test_token_from_environment(self):
        os.environ["QTDMM_TOKEN"] = "t0k"
        try:
            with qtdmm.connect(port=self.fake.port):
                pass
        finally:
            del os.environ["QTDMM_TOKEN"]
        self.assertEqual(self.fake.token, "t0k")

    def test_port_from_environment(self):
        os.environ["QTDMM_PORT"] = str(self.fake.port)
        try:
            with qtdmm.connect() as qd:
                self.assertTrue(qd.identify().startswith("QtDMM"))
        finally:
            del os.environ["QTDMM_PORT"]

    def test_stop_by_closing_stdin(self):
        """Started by QtDMM (QTDMM_RUNNER=1), closing stdin is Ctrl+C: finally runs."""
        code = ("import time, qtdmm\n"
                "try:\n"
                "    print('running', flush=True)\n"
                "    time.sleep(30)\n"
                "except KeyboardInterrupt:\n"
                "    print('interrupted', flush=True)\n"
                "finally:\n"
                "    print('cleanup', flush=True)\n")
        env = dict(os.environ, PYTHONPATH=str(ROOT), QTDMM_RUNNER="1")
        p = subprocess.Popen([sys.executable, "-u", "-c", code], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                             env=env, text=True)
        self.assertEqual(p.stdout.readline().strip(), "running")
        p.stdin.close()
        p.wait(timeout=20)   # a busy CI runner delivers the SIGINT late
        out = p.stdout.read()
        p.stdout.close()
        self.assertEqual(out.split(), ["interrupted", "cleanup"])

    def test_describe(self):
        """QTDMM_DESCRIBE=1: the arguments as JSON for QtDMM's form, nothing else runs."""
        import json
        env = dict(os.environ, PYTHONPATH=str(ROOT), QTDMM_DESCRIBE="1")
        code = ("import argparse, qtdmm\n"
                "p = argparse.ArgumentParser(description='A test')\n"
                "p.add_argument('--host')\n"
                "qtdmm.add_device(p, '--psu', required=True, help='the supply')\n"
                "p.add_argument('--meter')\n"
                "qtdmm.add_device(p, '--vm', kind='meter', label='Voltmeter')\n"
                "qtdmm.add_option(p, '--tol', type=float, label='Tolerance')\n"
                "p.add_argument('--stop', type=float, default=0.8, help='V')\n"
                "p.add_argument('--points', type=int, default=41)\n"
                "p.add_argument('--shape', choices=['SIN', 'SQU'], default='SIN')\n"
                "p.add_argument('--log', action='store_true')\n"
                "p.add_argument('name')\n"
                "a = p.parse_args()\n"
                "print('SCRIPT RAN')\n")
        r = subprocess.run([sys.executable, "-c", code], env=env, capture_output=True, text=True, timeout=30)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertNotIn("SCRIPT RAN", r.stdout)
        line = [l for l in r.stdout.splitlines() if l.startswith("QTDMM-ARGS:")][0]
        d = json.loads(line[len("QTDMM-ARGS:"):])
        self.assertEqual(d["description"], "A test")
        args = {a["dest"]: a for a in d["arguments"]}
        self.assertNotIn("host", args)
        self.assertEqual((args["psu"]["kind"], args["psu"]["required"], args["psu"]["flag"]), ("device", True, "--psu"))
        self.assertEqual(args["meter"]["kind"], "device")            # by its name
        self.assertEqual((args["psu"]["device"], args["meter"]["device"]), ("supply", "meter"))
        self.assertEqual((args["vm"]["device"], args["vm"]["label"]), ("meter", "Voltmeter"))
        self.assertEqual((args["tol"]["label"], args["stop"]["label"]), ("Tolerance", ""))
        self.assertEqual((args["stop"]["kind"], args["stop"]["default"]), ("float", "0.8"))
        self.assertEqual(args["points"]["kind"], "int")
        self.assertEqual((args["shape"]["kind"], args["shape"]["choices"]), ("choice", ["SIN", "SQU"]))
        self.assertEqual((args["log"]["kind"], args["log"]["default"]), ("switch", "False"))
        self.assertEqual((args["name"]["flag"], args["name"]["required"]), ("", True))

    def run_example(self, *args):
        env = dict(os.environ, PYTHONPATH=str(ROOT))
        r = subprocess.run([sys.executable, *args, "--port", str(self.fake.port)], cwd=ROOT / "examples",
                           env=env, capture_output=True, text=True, timeout=60)
        self.assertEqual(r.returncode, 0, r.stderr)
        return r.stdout

    def test_examples(self):
        self.run_example("diode_curve.py", "--psu", "PSU", "--points", "5", "--settle", "0")
        self.assertIn("READ? (@2)", self.fake.log)   # the supply's current, not its voltage
        self.assertEqual(self.fake.columns, ["U[V]", "I[A]"])
        self.assertEqual(len(self.fake.rows), 5)
        self.assertFalse(self.fake.state[("PSU", "OUTP1")])
        self.run_example("diode_curve.py", "--psu", "PSU", "--vmeter", "DMM", "--points", "5", "--settle", "0")
        self.assertEqual(self.fake.columns, ["U_D[V]", "I[A]"])   # over the diode's voltage
        self.fake.supply_current = False   # not needed: it comes from the resistor's voltage
        self.run_example("diode_curve.py", "--psu", "PSU", "--vmeter", "DMM", "--resistor", "150", "--points", "3",
                         "--settle", "0")
        self.assertEqual(len(self.fake.rows), 3)
        self.fake.supply_current = True
        self.run_example("bode.py", "--gen", "GEN", "--meter", "DMM", "--points", "3", "--settle", "0")
        self.assertEqual(self.fake.columns, ["f[Hz]", "Vout[V]", "Gain[dB]"])
        self.assertTrue(self.fake.log_x)   # asked for its log X axis
        self.assertEqual(len(self.fake.rows), 3)
        self.run_example("ac_bandwidth.py", "--gen", "GEN", "--meter", "DMM", "--points", "3", "--settle", "0")
        self.assertEqual(len(self.fake.rows), 3)
        # the fake meter's 0.5 V is below the cutoff: one row, the load off again
        self.run_example("battery_discharge.py", "--load", "PSU", "--meter", "DMM", "--cutoff", "1", "--save", "d.csv")
        self.assertEqual(len(self.fake.rows), 1)
        self.assertIn("Cutoff", self.fake.marks)
        self.assertFalse(self.fake.state[("PSU", "OUTP1")])


if __name__ == "__main__":
    unittest.main()
