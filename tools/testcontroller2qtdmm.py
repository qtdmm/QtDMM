#!/usr/bin/env python3
# Copyright (c) 2026 The QtDMM developers
# SPDX-License-Identifier: GPL-3.0-or-later
"""Makes QtDMM device descriptions from TestController device files.

TestController (https://lygte-info.dk/project/TestControllerIntro%20UK.html)
describes instruments in text files (its folder Devices). This reads those of
SCPI instruments and writes one JSON file per model for QtDMM's folder
scpi-devices: what to ask, units, the keys for the functions, the *IDN?
answer, and for a power supply its channels, limits and commands. See "Your own SCPI instrument" in the handbook.

    testcontroller2qtdmm.py -o scpi-devices "Siglent SDL10xxXxx.txt"
    testcontroller2qtdmm.py --list Devices/*.txt

The result is a draft. Nothing is guessed: what has no clear counterpart
(scripts, setup pages, most commands sent at the start) is left out and listed
with its line, and a model whose values are not clear gets no file.

A device file is its author's work. Whoever passes a converted file on has to
look after its licence; the report names the author.

Python 3.8 or newer, nothing else needed.
"""

import argparse
import json
import os
import re
import sys

MAX_VALUES = 16
MAX_CHANNELS = 4   # of a supply

# what QtDMM makes of the answer to CONF? or FUNC? (Scpi::function()), and the
# key under the display for it; no key: None
FUNCTIONS = {
    "VOLT": "dcv", "VOLT:DC": "dcv", "VOLT:AC": "acv", "CURR": "dca", "CURR:DC": "dca", "CURR:AC": "aca",
    "RES": "ohm", "FRES": None, "CONT": "cont", "DIOD": "diode", "CAP": "cap", "FREQ": "freq", "PER": None,
    "TEMP": "temp",
}

# unit in the file, lower case -> (QtDMM's unit, mode)
UNITS = {
    "v": ("V", None), "vdc": ("V", "DC"), "vac": ("V", "AC"), "volt": ("V", None), "volts": ("V", None),
    "vrms": ("V", "AC"), "arms": ("A", "AC"), "a": ("A", None), "adc": ("A", "DC"), "aac": ("A", "AC"), "amp": ("A", None), "amps": ("A", None),
    "w": ("W", None), "watt": ("W", None), "va": ("VA", None), "wh": ("Wh", None), "ah": ("Ah", None), "hz": ("Hz", None),
    "ohm": ("Ω", None), "ohms": ("Ω", None), "r": ("Ω", None), "ω": ("Ω", None), "f": ("F", None), "s": ("s", None),
    "°c": ("°C", None), "c": ("°C", None), "°f": ("°F", None), "%": ("%", None), "%rh": ("%RH", None), "db": ("dB", None),
    "dbm": ("dBm", None), "dbv": ("dBV", None),
}
PREFIXES = {"p": 1e-12, "n": 1e-9, "u": 1e-6, "µ": 1e-6, "μ": 1e-6, "m": 1e-3, "k": 1e3, "M": 1e6, "G": 1e9}
PREFIXED = {"V", "A", "W", "Wh", "Ah", "Hz", "F", "Ω", "Ohm", "ohm", "s"}
NO_UNIT = {"", "-", "_", "#", "1"}

TYPES = {"DMM": "bench_dmm", "PS": "power_supply", "THERMOMETER": "thermometer"}

# makers of more than one word: the model is the rest of the name
MAKERS = ["Rohde & Schwarz", "Rohde&Schwarz", "GW Instek", "East Tester", "Chauvin Arnoux", "Tiny Devices", "Gossen Metrawatt",
          "AIM TTi", "Enova Gyrfalcon", "B&K Precision", "BK Precision"]


# commands taken over from #initCmd: how the instrument triggers and averages.
# QtDMM sends them at every connecting, so nothing else (QtDMM would refuse
# *RST, outputs and setpoints anyway)
START = re.compile(r"(TRIG|INIT|ABOR|SAMP)[\w:]*|[A-Z:]+:NPLC", re.I)


class Problem(Exception):
    """Why a model gets no file."""


class Line:
    """A line "#tag args" and the plain lines that follow it."""

    def __init__(self, number, tag, args):
        self.number = number
        self.tag = tag
        self.args = args
        self.body = []


def read_text(path):
    with open(path, "rb") as f:
        data = f.read()
    try:
        return data.decode("utf-8-sig")
    except UnicodeDecodeError:
        return data.decode("cp1252", errors="replace")


def parse(text):
    """The "#tag" lines of a file, comments (;) left out."""
    out = []
    for number, raw in enumerate(text.splitlines(), 1):
        line = raw.strip()
        if not line or line.startswith(";"):
            continue
        match = re.match(r"#([A-Za-z]\w*)", line)
        if match:
            out.append(Line(number, match.group(1).lower(), line[match.end():].strip()))
        elif out:
            out[-1].body.append(line)
    return out


def split_models(lines):
    """[(header lines, body lines)], one per model: each #metadef with the
    body behind #meta, then the model of #meta itself."""
    headers, body, current = [], [], None
    in_body = not any(l.tag == "meta" for l in lines)
    for line in lines:
        if line.tag == "metadef" and not in_body:
            current = []
            headers.append(current)
        elif line.tag == "meta":
            in_body = True
        elif in_body:
            body.append(line)
        elif current is not None:
            current.append(line)
    return [(h, body) for h in headers if first(h, "idstring") or first(h, "name")] + [([], body)]


def first(lines, tag):
    return next((l for l in lines if l.tag == tag and l.args), None)


def apply_header(header, body):
    """The body as it is for the model of @p header: its sections, without
    what the header removes, with its texts."""
    selected = {s for l in header if l.tag == "sections" for s in re.split(r"[\s,]+", l.args) if s}
    removed = [l.args for l in header if l.tag == "remove"]
    gone = [l.args for l in header if l.tag == "removeline" and l.args]
    texts = [l.args.split(None, 1) for l in header if l.tag == "replacetext" and l.args]
    texts = [(t[0], t[1] if len(t) > 1 else "") for t in texts]

    def text(s):
        for old, new in texts:
            s = s.replace(old, new)
        return s

    out, shown = [], True
    for line in body:
        if line.tag == "metasection":
            names = {s for s in re.split(r"[\s,]+", line.args) if s}
            shown = not names or not header or bool(names & selected)
            continue
        if not shown or any(("#%s %s" % (line.tag, line.args)).lower().startswith(r.lower()) for r in removed if r):
            continue
        copy = Line(line.number, line.tag, text(line.args))
        copy.body = [text(b) for b in line.body if not any(g in b for g in gone)]
        if not any(g in line.args for g in gone):
            out.append(copy)
    return out


class Converter:
    def __init__(self, path, header, body, options):
        self.path = path
        self.header = header
        self.lines = apply_header(header, body)
        self.options = options
        self.notes = []
        self.scripts = {}
        for line in self.lines:
            if line.tag == "scpicmd" and line.args:
                self.scripts.setdefault(line.args.split()[0].lower(), line)

    def note(self, line, text):
        entry = "line %d: %s" % (line.number, text) if line else text
        if entry not in self.notes:
            self.notes.append(entry)

    def get(self, tag):
        return first(self.header, tag) or first(self.lines, tag)

    # -- names

    def name(self):
        line = self.get("name")
        if not line:
            raise Problem("no #name")
        name = " ".join(line.args.split())
        for maker in MAKERS:
            if name.lower().startswith(maker.lower() + " "):
                return maker, name[len(maker) + 1:]
        if " " not in name:
            raise Problem("the name %r has no maker and model" % name)
        maker, model = name.split(" ", 1)
        return maker, model

    def idn(self):
        line = self.get("idstring")
        if not line:
            return None
        fields = [f.strip() for f in line.args.split(",")]
        if len(fields) < 2 or not fields[0] or not fields[1]:
            self.note(line, "the *IDN? text %r has no maker and model, no \"idn\"" % line.args)
            return None
        return ",".join(fields)

    # -- questions and commands

    def resolve(self, command, line):
        """(text to send, factor) of a command of the file: itself, or what
        its own name (#scpiCmd) stands for; (None, 1) when that is a script."""
        command = command.strip()
        word = command.split(None, 1)[0] if command else ""
        script = self.scripts.get(word.lower())
        if not script:
            return command, 1
        parts = script.args.split(None, 2)
        kind = parts[1].lower() if len(parts) > 1 else ""
        real = parts[2].strip() if len(parts) > 2 else ""
        if kind not in ("txrx", "txrx?", "tx") or not real or "(" in real or "#" in real or " " in command:
            self.note(line, "%r is a script (line %d)" % (word, script.number))
            return None, 1
        factor = 1
        for step in script.body:
            match = re.fullmatch(r":readmath:value([*/])(\d+(?:\.\d+)?(?:[eE][+-]?\d+)?);?", "".join(step.split()))
            number = float(match.group(2)) if match else 0
            if not number:
                self.note(line, "%r calculates with the answer (line %d)" % (word, script.number))
                return None, 1
            factor *= number if match.group(1) == "*" else 1 / number
        return real, factor

    def questions(self, line):
        """[(question, factor, the channel's command before it)] of
        #askValues; those of one mode only are left out, where they come last."""
        out, conditional, select = [], None, ""
        for part in split_commands(line.args):
            part = part.strip()
            if not part or re.match(r"\[[^\]:]*\]$", part) or part.upper() == "*WAI":
                continue   # a delay
            if re.search(r"\[mode:", part, re.I):
                self.note(line, "%r is for some modes only, left out" % part)
                conditional = conditional or part
                continue
            if conditional:
                raise Problem("line %d: the questions before %r depend on the mode" % (line.number, part))
            if re.match(r":?INST(RUMENT)?(:N?SEL(ECT)?)?\s+\w+$", part, re.I):
                select = part   # for all questions from here on
                continue
            real, factor = self.resolve(part, line)
            if real is None:
                raise Problem("line %d: the question %r is a script" % (line.number, part))
            if not is_question(real):
                raise Problem("line %d: %r is no plain question" % (line.number, real))
            out.append((real, factor, select))
        return out

    # -- values

    def unit(self, text, line):
        """(unit, mode, factor) for QtDMM, None when it is none for a value."""
        if text in NO_UNIT:
            return "", None, 1
        if text.lower() in UNITS and not (text[0] in PREFIXES and text[1:] in PREFIXED):
            return UNITS[text.lower()] + (1,)
        if len(text) > 1 and text[0] in PREFIXES and text[1:] in PREFIXED:
            unit, mode = UNITS[text[1:].lower()]
            return unit, mode, PREFIXES[text[0]]
        self.note(line, "unit %r kept as it is" % text)
        return text, None, 1

    def values(self):
        ask = first(self.lines, "askvalues")
        if not ask:
            raise Problem("no #askValues: it does not say what to ask")
        rows = []
        for line in self.lines:
            if line.tag == "value":
                parts = line.args.split(None, 3)
                if len(parts) < 2:
                    raise Problem("line %d: a #value without a unit" % line.number)
                modes = [m for m in re.split(r"[\s,]+", parts[3]) if m] if len(parts) > 3 else []
                rows.append((line, parts[0].replace("_", " "), parts[1], modes))
        if not rows:
            raise Problem("no #value")
        math = first(self.lines, "askvaluesmathformat")
        if math:
            raise Problem("line %d: the answer is calculated with (%s)" % (math.number, math.args[:40]))
        questions = self.questions(ask)
        if not questions:
            raise Problem("line %d: no question is left" % ask.number)

        function = self.function_question(rows, questions)
        if function:
            return [{"query": questions[0][0], "function": function}]

        if len(questions) == len(rows) > 1 and len(set(questions)) == len(rows):
            if len({frozenset(r[3]) for r in rows}) > 1:
                self.note(ask, "as many questions as values: taken one for one, check the units")
        else:
            rows = self.places(rows)
        fields = self.fields(ask, len(questions), len(rows))
        out = []
        for i, (line, name, unit_text, _) in enumerate(rows):
            query, factor, select = questions[i] if len(questions) > 1 else questions[0]
            unit, mode, scale = self.unit(unit_text, line)
            value = {"query": query}
            if select:
                value["before"] = select
            if fields[i] > 1:
                value["field"] = fields[i]
            if unit:
                value["unit"] = unit
            if mode:
                value["mode"] = mode
            factor = float("%.12g" % (factor * scale))
            if factor != 1:
                value["factor"] = int(factor) if factor == int(factor) else factor
            value["name"] = name
            out.append(value)
        if len(out) > MAX_VALUES:
            self.note(rows[MAX_VALUES][0], "QtDMM has %d values at most, the last %d are left out" % (MAX_VALUES, len(out) - MAX_VALUES))
        return out[:MAX_VALUES]

    def places(self, rows):
        """The values in the order of the answers. A mode shows its own
        values and those without a mode, in their order: a place that is the
        same value in every mode is clear."""
        known = [l.args.split()[0] for l in self.lines if l.tag == "cmdmode" and l.args]
        used = [r for r in rows if not r[3] or not known or any(m in known for m in r[3])]
        for row in rows:
            if row not in used:
                self.note(row[0], "value %r is in none of the modes, left out" % row[1])
        modes = known or list(dict.fromkeys(m for r in used for m in r[3])) or [None]
        at = []
        for mode in modes:
            for place, row in enumerate([r for r in used if not r[3] or mode in r[3]]):
                if place == len(at):
                    at.append(row)
                elif (at[place][1], at[place][2]) != (row[1], row[2]):
                    raise Problem("line %d: which value the answer is depends on the mode" % row[0].number)
        if not at:
            raise Problem("no value is left")
        return at

    def fields(self, ask, questions, values):
        """Which element of its question's answer each value is."""
        layout = first(self.lines, "askvaluesreadformat")
        letters = layout.args.split()[0] if layout else ""
        if questions > 1:
            if questions < values or "x" in letters.lower():
                raise Problem("line %d: %d questions for %d values" % (ask.number, questions, values))
            if questions > values:
                self.note(ask, "%d questions for %d values, the last ones are left out" % (questions, values))
            return [1] * values
        if not letters:
            return list(range(1, values + 1))
        places = [i for i, c in enumerate(letters, 1) if c.lower() != "x"]
        if len(places) < values:
            raise Problem("line %d: %d elements read for %d values" % (layout.number, len(places), values))
        return places[:values]

    def function_question(self, rows, questions):
        """The question whose answer names the function, for a multimeter
        with one value that is something else in each mode; None for others."""
        modes = [l for l in self.lines if l.tag == "cmdmode" and len(l.args.split()) > 1]
        codes = [m.args.split()[1].upper().strip('"') for m in modes]
        if len(questions) != 1 or len(rows) < 2 or not any(c in FUNCTIONS for c in codes) or not all(r[3] for r in rows):
            return None
        for mode, code in zip(modes, codes):
            if code not in FUNCTIONS:
                self.note(mode, "QtDMM does not know the function %r, it shows no value there" % code)
        if questions[0][1] != 1:
            raise Problem("line %d: the answer has a factor" % rows[0][0].number)
        if self.options.function:
            return self.options.function
        ask = first(self.lines, "askmode")
        if not ask:
            raise Problem("no #askMode: name the question for the function with --function")
        real = None
        commands = [c for c in split_commands(ask.args) if c.strip() and not re.match(r"\[[^\]]*\]$", c.strip())]
        if len(commands) == 1:
            real, factor = self.resolve(commands[0], ask)
            if factor != 1:
                real = None
        if not real or not is_question(real):
            raise Problem("line %d: #askMode is no plain question, name one with --function (CONF? or FUNC?)" % ask.number)
        return real

    # -- keys

    def keys(self):
        out, seen = [], set()
        for line in self.lines:
            if line.tag != "cmdmode" or len(line.args.split()) < 2:
                continue
            parts = line.args.split(None, 2)
            key = FUNCTIONS.get(parts[1].upper().strip('"'))
            if not key or key in seen:
                continue
            made = self.key_command(line, ([parts[2]] if len(parts) > 2 else []) + line.body)
            if made:
                seen.add(key)
                out.append(dict([("key", key)] + made))
        return out

    def key_command(self, line, texts):
        commands, settle = [], 0
        for part in [p.strip() for t in texts for p in split_commands(t)]:
            delay = re.match(r"\[(\d+)\]$", part)
            if delay:
                settle += int(delay.group(1))
                continue
            if not part or part.startswith("[") or part.upper() == "*CLS":
                continue   # [*OPC] and the like: QtDMM asks behind the key itself
            real, _ = self.resolve(part, line)
            if real is None:
                self.note(line, "the key is made without it: check it, a wait goes into \"settle\"")
                continue
            if is_question(real) or re.search(r"[#(]", real) or not real.isascii():
                self.note(line, "no key: %r cannot be sent as it is" % real)
                return None
            commands.append(real)
        if not commands:
            self.note(line, "no key: no plain command")
            return None
        # each command starts at the root, also behind a ";"
        text = ";".join([commands[0]] + [c if c[0] in ":*" else ":" + c for c in commands[1:]])
        return [("command", text)] + ([("settle", min(settle, 10000))] if settle else [])

    # -- a power supply

    def interface(self, *names):
        """The command of "#interface name ...", the first of @p names there is."""
        for name in names:
            found = [l for l in self.lines if l.tag == "interface" and l.args.split(None, 1)[:1] == [name] and len(l.args.split(None, 1)) > 1]
            if len({l.args.split(None, 1)[1].strip() for l in found}) > 1:
                raise Problem("line %d: more than one %s" % (found[1].number, name))
            if found:
                return found[0].args.split(None, 1)[1].strip()
        return None

    def columns(self, name):
        text = self.interface(name) or ""
        if not re.fullmatch(r"\d+(\s+\d+)*", text):
            raise Problem("no %s that names the values" % name)
        return [int(c) for c in text.split()]

    @staticmethod
    def channel_command(text, what):
        """(what chooses the channel, the command) of an #interface text,
        "{ch}" for "(channel)"."""
        parts = [p.strip() for p in re.split(r";|\[\|\]", text)]
        parts = [p.replace("(channel)", "{ch}") for p in parts if p and not re.fullmatch(r"\[[^\]]*\]", p)]
        if not 1 <= len(parts) <= 2 or (len(parts) == 2 and not re.fullmatch(r":?[A-Za-z][\w:]*(?: \w*)?\{ch\}", parts[0])):
            raise Problem("%s is no plain command: %s" % (what, text))
        return (parts[0] if len(parts) == 2 else ""), parts[-1]

    def setpoint(self, what):
        """(select, command without its value) of what the interface calls
        setVoltage ...; None when there is none. QtDMM reads it back with
        "?" behind the command, so the file has to do the same."""
        names = {"Voltage": ("Voltage", "CHVoltage"), "Current": ("Current", "CHCurrent")}.get(what, (what,))
        text = self.interface(*["set" + n for n in names])
        if not text:
            return None
        select, command = self.channel_command(text, "set" + what)
        match = re.fullmatch(r"(:?[A-Za-z][\w:{}]*) \(value\)", command)
        if not match or re.search(r"[{}]", match.group(1).replace("{ch}", "")):
            raise Problem("set%s has its value not behind the command: %s" % (what, text))
        command = match.group(1)
        back = self.interface(*["get" + n for n in names])
        if not back:
            raise Problem("no get%s: whether it was set cannot be read back" % what)
        if not self.same(self.channel_command(back, "get" + what), (select, command + "?")):
            raise Problem("get%s does not read back what set%s sets: %s" % (what, what, back))
        for line in self.lines:
            reads = [b.split(":read:", 1)[1].strip() for b in line.body if b.lower().startswith(":read:")]
            # TTi: "V1 12.000"; QtDMM needs the number alone
            if line.tag == "cmdsetup" and any(b.lower().startswith(":readformat:") for b in line.body) and any(
                    self.bare(r) == self.bare(command.replace("{ch}", str(ch)) + "?") for r in reads for ch in range(1, MAX_CHANNELS + 1)):
                raise Problem("line %d: the answer to %s? is more than a number" % (line.number, command))
        return select, command

    @staticmethod
    def bare(command):
        return re.sub(r"\s+", " ", command.strip()).lstrip(":").lower()

    def same(self, a, b):
        return (self.bare(a[0]), self.bare(a[1])) == (self.bare(b[0]), self.bare(b[1]))

    def output(self):
        """(select, {"query", "on", "off"})."""
        text, query = self.interface("setOn"), self.interface("getOn")
        if not text or not query:
            raise Problem("no %s: an output that cannot be switched and read back" % ("setOn" if not text else "getOn"))
        words = re.search(r'\(value\s*\?\s*"([\w ]+)"\s*:\s*"([\w ]+)"\)', text)
        select, command = self.channel_command(text.replace(words.group(0), "(value)") if words else text, "setOn")
        on, off = words.groups() if words else ("1", "0")
        if command.count("(value)") != 1 or not re.fullmatch(r":?[\w:{} ,]*", command.replace("(value)", "")):
            raise Problem("setOn is no plain command: %s" % text)
        asked = self.channel_command(query, "getOn")
        if not is_question(asked[1].replace("{ch}", "1")):
            raise Problem("getOn is no plain question: %s" % query)
        if self.bare(asked[0]) != self.bare(select):
            raise Problem("setOn and getOn choose the channel differently")
        return select, {"query": asked[1], "on": command.replace("(value)", on), "off": command.replace("(value)", off)}

    @staticmethod
    def template(texts):
        """One text for those of channel 1, 2 ...: "MEAS:VOLT? CH{ch}";
        None when the channel's number is not all that differs."""
        if len(set(texts)) == 1:
            return texts[0]
        for match in re.finditer("1", texts[0]):
            made = texts[0][:match.start()] + "{ch}" + texts[0][match.end():]
            if all(made.replace("{ch}", str(ch)) == text for ch, text in enumerate(texts, 1)):
                return made
        return None

    def limit(self, select, command, ch):
        """(lowest, highest, unit) a setup page allows for @p command on
        channel @p ch: the field that writes this very command. None without
        one or when several differ."""
        wanted = [self.bare(p.replace("{ch}", str(ch))) for p in (select, command) if p]
        found = set()
        for line in self.lines:
            if line.tag != "cmdsetup" or line.args.split()[:1] != ["number"]:
                continue
            writes = [b.split(":write:", 1)[1] for b in line.body if b.lower().startswith(":write:")]
            if len(writes) != 1:
                continue
            parts = [self.bare(p.strip().rstrip("#")) for p in re.split(r";|\[\|\]", writes[0]) if p.strip()]
            if parts != wanted:
                continue
            number = r"[-+]?\d+(?:\.\d*)?"
            for text in line.body:
                match = re.fullmatch(r"(\S+)\s+(%s)\s+(%s)" % (number, number), text)
                if match and not text.startswith(":"):
                    found.add((float(match.group(2)), float(match.group(3)), match.group(1)))
        return found.pop() if len(found) == 1 else None

    def supply(self, values):
        """"supply" for a power supply whose commands are clear; Problem says
        why not, it is only read then."""
        volts, amps = self.columns("readVoltage"), self.columns("readCurrent")
        if len(volts) != len(amps) or len(volts) > MAX_CHANNELS:
            raise Problem("%d voltages and %d currents" % (len(volts), len(amps)))
        voltage, current = self.setpoint("Voltage"), self.setpoint("Current")
        if not voltage or not current:
            raise Problem("no setVoltage and setCurrent")
        select, output = self.output()
        if len({self.bare(s) for s in (voltage[0], current[0], select)}) != 1:
            raise Problem("the channel is chosen for some commands only, the output may be that of all channels")
        out, befores = {}, []
        for key, columns, unit in (("voltage", volts, "V"), ("current", amps, "A")):
            if max(columns) >= len(values):
                raise Problem("no value %d for the %s" % (max(columns), key))
            asked = [values[c] for c in columns]
            if any(v.get("unit") != unit or "factor" in v or "field" in v for v in asked):
                raise Problem("the %s is no answer of its own in %s" % (key, unit))
            out[key] = self.template([v["query"] for v in asked])
            befores += [(ch, v.get("before", "")) for ch, v in enumerate(asked, 1)]
            if not out[key]:
                raise Problem("the questions for the %s differ by more than the channel" % key)
        if any(self.bare(before) != self.bare(select.replace("{ch}", str(ch))) for ch, before in befores):
            raise Problem("the channel is chosen differently for measuring and setting")
        commands = [out["voltage"], out["current"], voltage[1], current[1]] + list(output.values())
        if len(volts) > 1 and not select and not all("{ch}" in c for c in commands):
            raise Problem("a command does not say which channel it is for")

        channels = []
        for ch in range(1, len(volts) + 1):
            channel = {"name": "CH%d" % ch}
            for (_, command), key in ((voltage, "u"), (current, "i")):
                limit = self.limit(select, command, ch)
                if limit and limit[1] > max(limit[0], 0) and limit[2].lower()[:1] == ("v" if key == "u" else "a"):
                    low, high = (int(n) if n == int(n) else n for n in limit[:2])
                    if key == "u" and low:
                        channel["uMin"] = low
                    channel[key + "Max"] = high
                else:
                    self.note(None, "%s: no clear limit for %s, so QtDMM only measures: add \"%sMax\" from its data sheet" % (channel["name"], command, key))
            channels.append(channel)
        made = {"channels": channels, "measure": out, "voltage": voltage[1], "current": current[1]}
        if select:
            made = dict([("select", select)], **made)
        for what in ("OVP", "OCP"):
            try:
                setting = self.setpoint(what)
                if setting and self.bare(setting[0]) != self.bare(select):
                    raise Problem("set%s chooses the channel differently" % what)
                if setting and len(volts) > 1 and not select and "{ch}" not in setting[1]:
                    raise Problem("set%s does not say which channel it is for" % what)
            except Problem as e:
                self.note(None, "%s left out: %s" % (what, e))
                continue
            if setting:
                made[what.lower()] = setting[1]
        made["output"] = output
        used = set(volts + amps)
        for i, value in enumerate(values):
            if i not in used and value.get("unit") != "W":
                self.note(None, "value %r left out, a supply has voltage, current and power" % value["name"])
        if self.interface("setAllOn"):
            self.note(None, "QtDMM does not switch the output of all channels: %s" % self.interface("setAllOn"))
        if any(re.search(r"SYST\w*:(REM|RWL)", l.args, re.I) for l in self.lines if l.tag == "initcmd"):
            self.note(None, "TestController switches it to remote first; if it takes no settings, try \"init\": [ \"SYST:REM\" ]")
        if all("uMax" in c and "iMax" in c for c in channels):
            self.note(None, "a supply that QtDMM sets: check limits and commands before something is connected")
        return made

    # -- the start

    def start(self):
        """[("init", commands), ("initSettle", ms)] from #initCmd."""
        line = first(self.lines, "initcmd")
        if not line:
            return []
        commands, left, settle = [], [], 0
        for part in [p.strip() for p in split_commands(line.args)]:
            delay = re.match(r"\[(\d+)\]$", part)
            if delay:
                settle += int(delay.group(1)) if commands else 0
            elif part and not part.startswith("["):
                real = None if part.split()[0].lower() in self.scripts else part
                if real and len(real.split()) <= 2 and START.fullmatch(real.split()[0].lstrip(":")):
                    commands.append(real)
                elif part.upper() != "*CLS" and not is_question(part):
                    left.append(part)
        if left:
            self.note(line, "not sent when connecting: %s" % "; ".join(left))
        if not commands:
            return []
        return [("init", commands[:20])] + ([("initSettle", min(settle, 10000))] if settle else [])

    # -- all of it

    def serial(self):
        line = first(self.lines, "baudrate")
        if not line:
            return None
        match = re.match(r"(\d+)(?:([NEO])([5-8])([12]))?", line.args, re.I)
        if not match or not 300 <= int(match.group(1)) <= 4000000:
            self.note(line, "baud rate %r not understood" % line.args)
            return None
        out = {"baud": int(match.group(1))}
        if match.group(2):
            parity = {"N": "none", "E": "even", "O": "odd"}[match.group(2).upper()]
            if match.group(3) != "8":
                out["bits"] = int(match.group(3))
            if match.group(4) != "1":
                out["stopBits"] = int(match.group(4))
            if parity != "none":
                out["parity"] = parity
        if line.args[match.end():].strip():
            self.note(line, "handshake or control lines %r: not possible in a description" % line.args[match.end():].strip())
        return out

    def convert(self):
        driver = first(self.lines, "driver")
        if driver and not driver.args.lower().startswith("scpi"):   # none: SCPI
            raise Problem("no SCPI instrument (driver %s)" % driver.args)
        vendor, model = self.name()
        out = {"comment": self.comment(), "vendor": vendor, "model": model}
        kind = first(self.lines, "interfacetype")
        out["type"] = TYPES.get(kind.args.split()[0].upper() if kind else "", "generic")
        idn = self.idn()
        if idn:
            out["idn"] = idn
        serial = self.serial()
        if serial:
            out["serial"] = serial
        values = self.values()
        if out["type"] == "power_supply":
            kept = list(self.notes)
            try:
                out["supply"] = self.supply(values)
            except Problem as e:
                self.notes = kept
                self.note(None, "only read, not set: %s" % e)
        if "supply" not in out:
            out["values"] = values
        out.update(self.start())
        if any("function" in v for v in values) and "values" in out:
            keys = self.keys()
            if keys:
                out["keys"] = keys
        self.left_out("supply" in out)
        return out

    def comment(self):
        author = self.get("author")
        return "Draft made by testcontroller2qtdmm.py from %s%s; not tried" % (
            os.path.basename(self.path), " by " + author.args if author else "")

    def left_out(self, switched):
        line = first(self.lines, "finalcmd")
        if line:
            self.note(line, "not sent when disconnecting: %s" % line.args)
        line = first(self.lines, "outputoff")
        if line and not switched:
            self.note(line, "QtDMM does not switch its output, not even off: %s" % line.args)
        eol = first(self.lines, "eol")
        if eol and "\\n" not in eol.args:
            self.note(eol, "lines end in %r here, QtDMM ends them in \\n" % eol.args)
        setup = sum(l.tag == "cmdsetup" for l in self.lines)
        if setup:
            self.note(None, "%d setup controls left out" % setup)


def split_commands(text):
    """Split at ";" outside quotes."""
    return re.findall(r'(?:[^;"]|"[^"]*"|")+', text)


def is_question(text):
    """One question, as QtDMM sends it: a header ending in "?"."""
    header, mark, rest = text.partition("?")
    return (bool(mark) and bool(re.fullmatch(r"[:*]?[A-Za-z][\w:.*]*", header)) and (not rest or rest[0] == " ")
            and "?" not in rest and ";" not in rest and text.isascii() and text.isprintable())


def file_name(model):
    return re.sub(r"[^a-z0-9]+", "_", ("%(vendor)s %(model)s" % model).lower()).strip("_") + ".json"


def to_json(description):
    """A line per value and key, as a person would write it."""
    def short(value):
        return json.dumps(value, ensure_ascii=False)

    rows = []
    for key, value in description.items():
        if key == "supply":
            inner = ['    "%s": %s' % (k, short(v)) for k, v in value.items()]
            rows.append('  "supply": {\n%s\n  }' % ",\n".join(inner))
        elif key in ("values", "keys"):
            rows.append('  "%s": [\n%s\n  ]' % (key, ",\n".join("    " + short(v) for v in value)))
        else:
            rows.append('  "%s": %s' % (key, short(value)))
    return "{\n" + ",\n".join(rows) + "\n}\n"


def main(argv=None):
    parser = argparse.ArgumentParser(description="Makes QtDMM device descriptions from TestController device files.",
                                     epilog="The files are drafts: read the report, then try them with the instrument.")
    parser.add_argument("files", nargs="+", help="TestController device files (*.txt)")
    parser.add_argument("-o", "--output", default=".", help="folder for the JSON files (default: this one)")
    parser.add_argument("-l", "--list", action="store_true", help="only say what would be made, write nothing")
    parser.add_argument("-m", "--model", help="only the models with this text in their name")
    parser.add_argument("-f", "--force", action="store_true", help="overwrite files that are there")
    parser.add_argument("--function", metavar="QUESTION", help="the multimeter's question for its function (CONF?, FUNC?), where the file has a script")
    options = parser.parse_args(argv)
    if options.function and not is_question(options.function):
        parser.error("--function: a question ending in ? is expected")

    made, names, models = 0, set(), set()
    for path in options.files:
        try:
            lines = parse(read_text(path))
        except OSError as e:
            print("%s: %s" % (path, e.strerror), file=sys.stderr)
            continue
        results = []
        for header, body in split_models(lines):
            converter = Converter(path, header, body, options)
            title = converter.get("name")
            title = title.args if title else "?"
            if options.model and options.model.lower() not in title.lower():
                continue
            if re.search(r"xx|\dx\d", title, re.I) and not header:
                continue   # the name of the family behind its models
            try:
                results.append((title, converter.convert(), converter.notes))
            except Problem as e:
                results.append((title, None, [str(e)]))
        print("%s" % os.path.basename(path))
        for title, description, notes in results:
            target = None
            if description:
                target = file_name(description)
                if target in names or description["model"] in models:
                    notes, description = ["a model of this name was made already"], None
            if not description:
                print("  %s: no file - %s" % (title, "; ".join(notes)))
                continue
            names.add(target)
            models.add(description["model"])   # QtDMM tells descriptions apart by it
            full = os.path.join(options.output, target)
            if not options.list:
                if os.path.exists(full) and not options.force:
                    print("  %s: %s is there already (--force)" % (title, full))
                    continue
                os.makedirs(options.output, exist_ok=True)
                with open(full, "w", encoding="utf-8") as f:
                    f.write(to_json(description))
            made += 1
            if "supply" in description:
                what = "supply with %d channel(s)" % len(description["supply"]["channels"])
            else:
                what = "%d value(s), %d key(s)" % (len(description["values"]), len(description.get("keys", [])))
            print("  %s: %s, %s" % (title, target, what))
            for note in notes:
                print("    - " + note)
    print("%d file(s) %s" % (made, "possible" if options.list else "written"))
    return 0 if made else 1


if __name__ == "__main__":
    sys.exit(main())
