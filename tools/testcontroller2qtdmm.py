#!/usr/bin/env python3
# Copyright (c) 2026 The QtDMM developers
# SPDX-License-Identifier: GPL-3.0-or-later
"""Makes QtDMM device descriptions from TestController device files.

TestController (https://lygte-info.dk/project/TestControllerIntro%20UK.html)
describes instruments in text files (its folder Devices). This reads those of
SCPI instruments and writes one JSON file per model for QtDMM's folder
scpi-devices: what to ask, units, the keys for the functions, the *IDN?
answer. See "Your own SCPI instrument" in the handbook.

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
        out["values"] = self.values()
        out.update(self.start())
        if any("function" in v for v in out["values"]):
            keys = self.keys()
            if keys:
                out["keys"] = keys
        self.left_out()
        return out

    def comment(self):
        author = self.get("author")
        return "Draft made by testcontroller2qtdmm.py from %s%s; not tried" % (
            os.path.basename(self.path), " by " + author.args if author else "")

    def left_out(self):
        line = first(self.lines, "finalcmd")
        if line:
            self.note(line, "not sent when disconnecting: %s" % line.args)
        line = first(self.lines, "outputoff")
        if line:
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
        if key in ("values", "keys"):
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
            print("  %s: %s, %d value(s), %d key(s)" % (title, target, len(description["values"]), len(description.get("keys", []))))
            for note in notes:
                print("    - " + note)
    print("%d file(s) %s" % (made, "possible" if options.list else "written"))
    return 0 if made else 1


if __name__ == "__main__":
    sys.exit(main())
