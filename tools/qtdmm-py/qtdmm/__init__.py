# Copyright (c) 2026 The QtDMM developers
# SPDX-License-Identifier: GPL-3.0-or-later
"""Drive a measurement from Python through QtDMM's SCPI server.

QtDMM is the hub: the script talks to QtDMM only, QtDMM talks to the
devices. Supplies and generators are set, meters read, results go back
into QtDMM's window *Results*.

    import qtdmm
    with qtdmm.connect() as qd:
        psu = qd.device("SPM6103")
        dmm = qd.device("UT61E")
        table = qd.results(["U[V]", "I[A]"], name="1N4148")
        psu.current = 0.05
        psu.output = True
        for u in qtdmm.sweep(0, 0.8, 41):
            psu.voltage = u
            table.add(u, dmm.read(avg=3))

Only the standard library; see docs/user/python.md.
"""

from __future__ import annotations

import json
import math
import os
import re
import socket
import sys
import threading
import time
from contextlib import contextmanager

__all__ = ["connect", "sweep", "add_device", "add_option", "Client", "Device", "Results", "ScpiError"]
__version__ = "1.0"

DEFAULT_PORT = 5025


def _watch_stop():
    """Started by QtDMM (QTDMM_RUNNER): its Stop closes our stdin. That
    raises KeyboardInterrupt in the script as Ctrl+C would, so finally
    blocks and closing the connection (outputs off) still run."""
    import signal

    main = threading.main_thread().ident

    try:
        fd = sys.stdin.fileno()
    except (OSError, ValueError):
        return

    def wait():
        # the bare file descriptor: a buffered sys.stdin would hold its lock
        # at interpreter shutdown, a fatal error for a daemon thread
        try:
            while os.read(fd, 1024):
                pass
        except OSError:
            return
        # a real SIGINT for the main thread: it also ends a time.sleep()
        if hasattr(signal, "pthread_kill"):
            signal.pthread_kill(main, signal.SIGINT)
        else:   # Windows: wakes the main thread's sleep as well
            signal.raise_signal(signal.SIGINT)

    threading.Thread(target=wait, name="qtdmm-stop", daemon=True).start()


DEVICE = "DEVICE"
# the names QtDMM also takes for a device without metavar="DEVICE", and
# the kind of device each one wants
_DEVICE_NAMES = {"psu": "supply", "supply": "supply", "meter": "meter", "dmm": "meter",
                 "gen": "generator", "generator": "generator", "load": "", "scope": ""}
_KINDS = ("supply", "generator", "meter", "voltage")


def add_option(parser, *flags, label=None, **kwargs):
    """parser.add_argument with a label for QtDMM's form ("Tolerance"
    for --tol); without one the form makes it from the name."""
    action = parser.add_argument(*flags, **kwargs)
    action.qtdmm_label = label
    return action


def add_device(parser, *flags, kind=None, label=None, **kwargs):
    """parser.add_argument for a device name: QtDMM's form for the script
    offers the connected devices to choose from (metavar DEVICE). kind
    "supply", "generator" or "meter" offers only those; "voltage" those
    with a value in V, a generator too."""
    if kind is not None and kind not in _KINDS:
        raise ValueError(f"kind is one of {', '.join(_KINDS)}")
    kwargs.setdefault("metavar", DEVICE)
    action = add_option(parser, *flags, label=label, **kwargs)
    action.qtdmm_kind = kind
    return action


def _describe(parser):
    """The parser's arguments as JSON for QtDMM's form (QTDMM_DESCRIBE=1),
    then the script ends before it does anything."""
    import argparse
    import json

    out = []
    for a in parser._actions:
        if isinstance(a, (argparse._HelpAction, argparse._VersionAction)):
            continue
        if a.dest in ("host", "port"):   # QtDMM sets them (QTDMM_HOST, QTDMM_PORT)
            continue
        switch = isinstance(a, (argparse._StoreTrueAction, argparse._StoreFalseAction))
        kind = "switch" if switch else "choice" if a.choices else \
            "int" if a.type is int else "float" if a.type is float else "text"
        device = not switch and (a.metavar == DEVICE or a.dest.lower() in _DEVICE_NAMES)
        device_kind = getattr(a, "qtdmm_kind", None)
        if device_kind is None:
            device_kind = _DEVICE_NAMES.get(a.dest.lower(), "")
        default = a.default
        if switch:
            # checked means: the flag is given
            default = False
        out.append({
            "dest": a.dest,
            "flag": a.option_strings[-1] if a.option_strings else "",
            "kind": "device" if device else kind,
            "default": "" if default is None or default is argparse.SUPPRESS else str(default),
            "help": (a.help or "") if a.help is not argparse.SUPPRESS else "",
            "choices": [str(c) for c in a.choices] if a.choices else [],
            "required": bool(a.required or not a.option_strings),
            "label": getattr(a, "qtdmm_label", None) or "",
            "device": device_kind if device else "",
        })
    sys.stdout.write("QTDMM-ARGS:" + json.dumps({"description": parser.description or "", "arguments": out}) + "\n")
    sys.stdout.flush()
    sys.exit(0)


if os.environ.get("QTDMM_DESCRIBE") == "1":
    import argparse as _argparse

    def _parse(self, *args, **kwargs):
        _describe(self)

    _argparse.ArgumentParser.parse_args = _parse
    _argparse.ArgumentParser.parse_known_args = _parse
    _argparse.ArgumentParser.parse_intermixed_args = _parse


# a logic node (qtdmm.node) reads its stdin itself: its end is the stop
if os.environ.get("QTDMM_RUNNER") == "1" and sys.stdin is not None and os.environ.get("QTDMM_NODE") != "1":
    _watch_stop()


if os.environ.get("QTDMM_RUNNER") == "1":
    # run from QtDMM: a refused command in one line, not a traceback
    # through the package
    _excepthook = sys.excepthook

    def _short_scpi_error(kind, value, tb):
        if issubclass(kind, ScpiError):
            while tb is not None and tb.tb_next is not None \
                    and tb.tb_next.tb_frame.f_globals.get("__name__") != __name__:
                tb = tb.tb_next
            # as a traceback line: the script editor links it
            where = f'File "{tb.tb_frame.f_code.co_filename}", line {tb.tb_lineno}: ' if tb is not None else ""
            sys.stderr.write(f"{where}QtDMM refused a command: ScpiError {value}\n")
        else:
            _excepthook(kind, value, tb)

    sys.excepthook = _short_scpi_error


# one entry of QTDMM:CHANnel:CATalog?: 1,"voltage.dc","V"; a quote inside a
# string is doubled. Written without alternation, so it never backtracks.
_QUOTED = r'"([^"]*(?:""[^"]*)*)"'
_CHANNEL_RE = re.compile(r'(\d+),' + _QUOTED + ',' + _QUOTED)


class ScpiError(RuntimeError):
    """QtDMM refused a command: `code` is the SCPI error number (-203 outputs
    not allowed, -222 out of range, -241 no such device, ...)."""

    def __init__(self, code: int, message: str, command: str = ""):
        super().__init__(f"{code},{message}" + (f" ({command})" if command else ""))
        self.code = code
        self.message = message
        self.command = command


def sweep(start: float, stop: float, n: int, log: bool = False) -> list[float]:
    """n values from start to stop, both included; log: evenly spaced in decades."""
    if n < 2:
        return [float(start)]
    if log:
        if start <= 0 or stop <= 0:
            raise ValueError("a log sweep needs start and stop above 0")
        a, b = math.log10(start), math.log10(stop)
        return [10 ** (a + (b - a) * i / (n - 1)) for i in range(n)]
    return [start + (stop - start) * i / (n - 1) for i in range(n)]


def _json(value) -> str:
    """Compact JSON for a command: a quote inside a string as \\u0022, as
    QtDMM finds the end of a command (';') by the quotes."""
    text = json.dumps(value, separators=(",", ":"))
    return re.sub(r"\\.", lambda m: "\\u0022" if m.group(0) == '\\"' else m.group(0), text)


def _quote(text: str) -> str:
    return '"' + str(text).replace('"', '""') + '"'


def _number(text: str) -> float:
    """A SCPI number; 9.91E37 (no value) is NaN, +-9.9E37 (overload) infinite."""
    v = float(text)
    if abs(v) >= 9.9e37:
        return math.nan if abs(v) > 9.905e37 else math.copysign(math.inf, v)
    return v


_ERROR = re.compile(r'(?:^|;)(-?\d+),("(?:[^"]|"")*")$')


class Client:
    """One connection to QtDMM's SCPI server (connect())."""

    def __init__(self, host: str | None = None, port: int | None = None, timeout: float = 10.0):
        if os.environ.get("QTDMM_DESCRIBE") == "1":
            # QtDMM only asks what the script takes: never act on the bench
            sys.exit(0)
        if host is None:
            host = os.environ.get("QTDMM_HOST", "localhost")
        if port is None:
            port = int(os.environ.get("QTDMM_PORT", DEFAULT_PORT))
        self.host, self.port = host, port
        self._sock = socket.create_connection((host, port), timeout=timeout)
        self._buf = b""
        self._on: set[tuple[str, int]] = set()   # outputs this script switched on
        self._hold = False
        self.write("*CLS")
        # run by QtDMM: the token says which script this is (and whether it
        # may switch outputs)
        token = os.environ.get("QTDMM_TOKEN")
        if token:
            self.write(f"QTDMM:REMote:TOKen {_quote(token)}")

    # -- the wire ---------------------------------------------------------
    def _line(self) -> str:
        while b"\n" not in self._buf:
            chunk = self._sock.recv(65536)
            if not chunk:
                raise ConnectionError("QtDMM closed the connection")
            self._buf += chunk
        line, self._buf = self._buf.split(b"\n", 1)
        return line.decode(errors="replace").strip()

    def _transact(self, program: str) -> str:
        """Sends program with the error query appended; the answers before
        it, or ScpiError for the first error it caused."""
        self._sock.sendall((program + ";:SYSTem:ERRor?\n").encode())
        line = self._line()
        m = _ERROR.search(line)
        if not m:
            raise ConnectionError(f"unexpected answer to {program!r}: {line!r}")
        code = int(m.group(1))
        if code != 0:
            # the queue may hold more: drain it, report the first
            for _ in range(50):
                self._sock.sendall(b"SYSTem:ERRor?\n")
                if self._line().startswith("0,"):
                    break
            raise ScpiError(code, m.group(2)[1:-1].replace('""', '"'), program)
        return line[: m.start()]

    def write(self, command: str) -> None:
        """Sends a command (or several joined with ';'); ScpiError when refused."""
        self._transact(command)

    def query(self, query: str) -> str:
        """The answer to one query; ScpiError when refused."""
        return self._transact(query)

    def close(self) -> None:
        """Switches off what this script switched on (unless hold()), then closes.
        QtDMM does the same when a connection drops."""
        if self._sock is None:
            return
        try:
            if not self._hold:
                self._switch_off_own()
        finally:
            self._sock.close()
            self._sock = None

    def __enter__(self) -> "Client":
        return self

    def __exit__(self, *exc) -> None:
        self.close()

    def _switch_off_own(self) -> None:
        for name, channel in sorted(self._on):
            try:
                self.write(f"INSTrument:SELect {_quote(name)};:OUTPut{channel} OFF")
            except (ScpiError, OSError):
                pass
        self._on.clear()

    # -- QtDMM ------------------------------------------------------------
    def identify(self) -> str:
        return self.query("*IDN?")

    def devices(self) -> list[str]:
        """The names of the open devices, for device()."""
        answer = self.query("INSTrument:CATalog?")
        return [n for n in re.findall(r'"((?:[^"]|"")*)"', answer) if n]

    def device(self, name: str) -> "Device":
        """An open device by its name in QtDMM (INSTrument:CATalog?)."""
        dev = Device(self, name)
        self.write(f"INSTrument:SELect {_quote(name)}")   # unknown: ScpiError -224 now
        return dev

    def mark(self, title: str, text: str = "") -> None:
        """A note at the newest reading in the graph and the readings table."""
        cmd = f"QTDMM:MARK {_quote(title)}"
        if text:
            cmd += f",{_quote(text)}"
        self.write(cmd)

    @contextmanager
    def recording(self, save: str | None = None, raw: bool = False):
        """Records while the block runs (INITiate ... ABORt); with save the
        recording is written to that file in QtDMM's folder for recordings.
        QtDMM may ask for a length first when its settings say so: answer it
        there, or switch that question off."""
        self.write("INITiate")
        try:
            yield self
        finally:
            self.write("ABORt")
            if save:
                self.write(f"QTDMM:RECord:SAVE {_quote(save)}" + (",RAW" if raw else ""))

    def results(self, columns: list[str], name: str = "", log_x: bool = False, log_y: bool = False) -> "Results":
        """Starts the table in QtDMM's window Results: "U[V]" is the column U in V;
        log_x, log_y: the graph's axes logarithmic."""
        return Results(self, columns, name, log_x, log_y)

    def all_off(self) -> None:
        """The emergency off: every output of every device in QtDMM."""
        self.write("QTDMM:OUTPut:ALL:OFF")
        self._on.clear()

    def hold(self, on: bool = True) -> None:
        """Keep the outputs this script switched on when it ends (a long test
        that runs on); off by default."""
        self.write(f"QTDMM:REMote:HOLD {'ON' if on else 'OFF'}")
        self._hold = on


def connect(host: str | None = None, port: int | None = None, timeout: float = 10.0) -> Client:
    """A connection to QtDMM; host and port from QTDMM_HOST and QTDMM_PORT
    (set when QtDMM runs the script), else localhost:5025."""
    return Client(host, port, timeout)


class Device:
    """A device open in QtDMM: a meter, a supply or a generator. Every call
    chooses it first (INSTrument:SELect), so several devices take turns.
    Setting an output value waits until the device confirmed it (*OPC?)."""

    def __init__(self, client: Client, name: str, channel: int = 1):
        self._client = client
        self.name = name
        self._channel = channel

    def __repr__(self) -> str:
        return f"<qtdmm.Device {self.name!r} channel {self._channel}>"

    def channel(self, n: int) -> "Device":
        """The same device, its channel n (a supply's second output, a meter's second value)."""
        return Device(self._client, self.name, n)

    def _select(self) -> str:
        return f"INSTrument:SELect {_quote(self.name)};:"

    def _set(self, command: str) -> None:
        # *OPC? waits for the read-back; a value the device did not take is -240
        self._client.query(self._select() + command + ";*OPC?")

    def _ask(self, query: str) -> str:
        return self._client.query(self._select() + query)

    @property
    def _src(self) -> str:
        return f"SOURce{self._channel}:"

    # -- meter --------------------------------------------------------------
    def read(self, avg: int = 1, interval: float = 0.2) -> float:
        """The newest reading of this channel; with avg the mean of that many,
        interval seconds apart. NaN while there is none."""
        values = []
        for i in range(max(1, avg)):
            if i:
                time.sleep(interval)
            try:
                values.append(_number(self._ask(f"READ? (@{self._channel})")))
            except ScpiError as e:
                # -230: no fresh reading (none yet, or stale): NaN, as documented
                if e.code != -230:
                    raise
                values.append(math.nan)
        good = [v for v in values if not math.isnan(v)]
        return sum(good) / len(good) if good else math.nan

    @property
    def unit(self) -> str:
        return self._ask(f"UNIT? (@{self._channel})").strip('"')

    def wait_stable(self, tol: float, seconds: float = 1.0, timeout: float = 30.0,
                    interval: float = 0.2) -> float:
        """Waits until the reading stays within tol for seconds; its mean.
        TimeoutError when it does not settle within timeout."""
        start = time.monotonic()
        run: list[float] = []      # the readings since it last moved beyond tol
        since = start
        while time.monotonic() - start < timeout:
            v = self.read()
            now = time.monotonic()
            if not math.isnan(v):
                if run and max(run + [v]) - min(run + [v]) > tol:
                    run, since = [], now
                if not run:
                    since = now
                run.append(v)
                if now - since >= seconds:
                    return sum(run) / len(run)
            time.sleep(interval)
        raise TimeoutError(f"{self.name}: not stable within {tol} after {timeout} s")

    def channels(self) -> list[tuple[int, str, str]]:
        """The device's values as (channel, what it measures, unit), e.g.
        (2, "current.dc", "A"); empty before its first reading."""
        answer = self._ask("QTDMM:CHANnel:CATalog?")
        return [(int(n), port, unit) for n, port, unit in
                _CHANNEL_RE.findall(answer)]

    def channel_for(self, unit: str, start: int = 1) -> "Device | None":
        """The first channel from @p start whose unit is @p unit ("A", "V"):
        the current of a supply that measures it, say; None when it has none."""
        for n, _, u in self.channels():
            if n >= start and u == unit:
                return self.channel(n)
        return None

    # -- supply and generator -----------------------------------------------
    @property
    def voltage(self) -> float:
        """A supply's voltage, a generator's amplitude (Vpp): the setpoint as the device read it back."""
        return _number(self._ask(self._src + "VOLTage?"))

    @voltage.setter
    def voltage(self, value: float) -> None:
        self._set(f"{self._src}VOLTage {value:.9g}")

    @property
    def current(self) -> float:
        """A supply's current limit."""
        return _number(self._ask(self._src + "CURRent?"))

    @current.setter
    def current(self, value: float) -> None:
        self._set(f"{self._src}CURRent {value:.9g}")

    @property
    def output(self) -> bool:
        return self._ask(f"OUTPut{self._channel}?").strip() == "1"

    @output.setter
    def output(self, on: bool) -> None:
        # just connected QtDMM reads the setpoints first and refuses ON until then: *OPC? waits
        first = "*OPC?;:" if on else ""
        self._set(f"{first}OUTPut{self._channel} {'ON' if on else 'OFF'}")
        key = (self.name, self._channel)
        if on:
            self._client._on.add(key)
        else:
            self._client._on.discard(key)

    @property
    def function(self) -> str:
        """A generator's shape: SIN, SQU, RAMP, PULS or the device's own name."""
        return self._ask(self._src + "FUNCtion?").strip('"')

    @function.setter
    def function(self, shape: str) -> None:
        known = shape.upper() in ("SIN", "SINUSOID", "SQU", "SQUARE", "RAMP", "PULS", "PULSE")
        self._set(f"{self._src}FUNCtion {shape if known else _quote(shape)}")

    @property
    def frequency(self) -> float:
        return _number(self._ask(self._src + "FREQuency?"))

    @frequency.setter
    def frequency(self, hz: float) -> None:
        self._set(f"{self._src}FREQuency {hz:.9g}")

    @property
    def amplitude(self) -> float:
        """A generator's amplitude, peak to peak (the same as voltage)."""
        return self.voltage

    @amplitude.setter
    def amplitude(self, vpp: float) -> None:
        self.voltage = vpp

    @property
    def offset(self) -> float:
        return _number(self._ask(self._src + "VOLTage:OFFSet?"))

    @offset.setter
    def offset(self, volts: float) -> None:
        self._set(f"{self._src}VOLTage:OFFSet {volts:.9g}")


    # -- alarms -------------------------------------------------------------
    def alarms(self) -> list[dict]:
        """The device's alarms as dicts, the keys of QTDMM:ALARm:DEFine? (name,
        condition, a, b, seconds, hysteresis, message, ...). Sounds and
        programs are not part of them: they belong to the computer QtDMM runs on."""
        return json.loads(self._ask("QTDMM:ALARm:DEFine?"))

    def alarm_states(self) -> dict[str, str]:
        """Each alarm's state: "off", "pending", "raised" or "acknowledged"."""
        names = {"OFF": "off", "PEND": "pending", "RAIS": "raised", "ACKN": "acknowledged"}
        items = re.findall(r'"((?:[^"]|"")*)",(\w+)', self._ask("QTDMM:ALARm:LIST?"))
        return {n.replace('""', '"'): names.get(st, st) for n, st in items}

    def set_alarm(self, name: str, **fields) -> None:
        """Adds the alarm name, or changes the one of that name. Keys as in
        alarms(), "-" written "_": set_alarm("hot", condition="above", a=60,
        seconds=2, mark_graph=False). What is not given keeps its value
        (a new alarm: the default)."""
        alarm = next((a for a in self.alarms() if a.get("name") == name), {})
        alarm.update({k.replace("_", "-"): v for k, v in fields.items()})
        alarm["name"] = name
        self._client.write(self._select() + "QTDMM:ALARm:DEFine " + _json(alarm))

    def delete_alarm(self, name: str | None = None) -> None:
        """Deletes the alarm name; without a name every alarm of the device."""
        self._client.write(self._select() + ("QTDMM:ALARm:DELete:ALL" if name is None
                                             else f"QTDMM:ALARm:DELete {_quote(name)}"))

    def acknowledge_alarms(self) -> None:
        """Acknowledges the raised alarms, as the banner's button."""
        self._client.write(self._select() + "QTDMM:ALARm:ACKnowledge")


class Results:
    """The table in QtDMM's window Results (QTDMM:RESult)."""

    def __init__(self, client: Client, columns: list[str], name: str = "",
                 log_x: bool = False, log_y: bool = False):
        self._client = client
        self.columns = list(columns)
        cmd = "QTDMM:RESult:COLumns " + ",".join(_quote(c) for c in self.columns)
        if name:
            cmd += f";:QTDMM:RESult:NAME {_quote(name)}"
        if log_x:
            cmd += ";:QTDMM:RESult:AXIS:X:LOG ON"
        if log_y:
            cmd += ";:QTDMM:RESult:AXIS:Y:LOG ON"
        client.write(cmd)

    def add(self, *values: float) -> None:
        """A row, one value per column."""
        if len(values) != len(self.columns):
            raise ValueError(f"{len(values)} values for {len(self.columns)} columns")
        self._client.write("QTDMM:RESult:ROW " + ",".join(f"{float(v):.9g}" for v in values))

    def clear(self) -> None:
        self._client.write("QTDMM:RESult:CLEar")

    def __len__(self) -> int:
        return int(self._client.query("QTDMM:RESult:COUNt?"))
