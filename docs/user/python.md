# Python scripts

A script drives the measurement, QtDMM does the rest: it talks to the
devices, records, shows the results and keeps them in the project. The
script talks to QtDMM only, through its [SCPI server](scpi-server.md), with
the small package `qtdmm` - pure Python, nothing else to install.

## Installing

```
pip install "git+https://github.com/qtdmm/QtDMM#subdirectory=tools/qtdmm-py"
```

or, from a checkout of QtDMM, `pip install tools/qtdmm-py`. The package
is not on PyPI. QtDMM also brings it along (`share/qtdmm/python`): a script
QtDMM runs finds it without installing.

In QtDMM switch on **Settings → SCPI server**. A script that sets
supplies or generators also needs **Remote control may switch outputs**
there; without it those commands are refused (`ScpiError` -203). A script
started from QtDMM's Scripts menu does not use that setting: there only the
tick "It may set power supplies…" of that script counts.

## A first script

```python
import qtdmm

with qtdmm.connect() as qd:                 # localhost, port from QTDMM_PORT or 5025
    psu = qd.device("SPM6103")              # the names as in QtDMM (qd.devices())
    dmm = qd.device("UT61E")
    table = qd.results(["U[V]", "I[A]"], name="1N4148")
    psu.current = 0.05
    psu.output = True
    for u in qtdmm.sweep(0, 0.8, 41):
        psu.voltage = u                     # waits until the supply confirmed it
        table.add(u, dmm.read(avg=3))
```

The rows appear in QtDMM's window **Results** while the script runs.

## What the package offers

| Call | What it does |
|---|---|
| `qtdmm.connect(host=None, port=None)` | the connection; use it with `with`. Host and port from `QTDMM_HOST` and `QTDMM_PORT` (QtDMM sets them when it runs a script), else localhost:5025 |
| `qd.devices()` | the names of the open devices |
| `qd.device(name)`, `.channel(n)` | a device, one of its channels (a supply's second output, a meter's second value) |
| `dev.read(avg=1, interval=0.2)` | the newest reading, or the mean of several; NaN while there is none |
| `dev.wait_stable(tol, seconds=1, timeout=30)` | waits until the reading stays within `tol` for `seconds`, returns its mean |
| `dev.unit` | the unit of the reading |
| `dev.channels()`, `dev.channel_for("A")` | the device's values as (channel, quantity, unit); the first channel in a unit, e.g. a supply's own current - None when it has none |
| `dev.voltage`, `dev.current`, `dev.output` | a supply: read back from the device, set and wait for the confirmation |
| `dev.function`, `dev.frequency`, `dev.amplitude`, `dev.offset`, `dev.output` | a generator, the same way |
| `dev.alarms()`, `dev.alarm_states()` | the device's alarms as dicts (keys as in [QTDMM:ALARm:DEFine?](scpi-server.md)), each one's state: `off`, `pending`, `raised`, `acknowledged` |
| `dev.set_alarm(name, condition="above", a=60, seconds=2, ...)` | adds the alarm or changes the given keys of an existing one (`-` written `_`: `mark_graph=False`). Sound and program stay as set in QtDMM; a new alarm beeps |
| `dev.delete_alarm(name)`, `dev.delete_alarm()`, `dev.acknowledge_alarms()` | deletes one alarm or all of the device; acknowledges the raised ones |
| `qd.results(columns, name="", log_x=False, log_y=False)`, `.add(...)`, `.clear()`, `len()` | the table in the window Results; `log_x`/`log_y` make its graph's axes logarithmic |
| `qd.mark(title, text="")` | a note at the newest reading in the graph |
| `with qd.recording(save=None):` | records while the block runs, saves the recording when `save` names a file |
| `qd.all_off()` | the emergency off: every output of every device; other scripts that run are stopped, yours goes on |
| `qd.hold()` | the outputs this script switched on stay on when it ends |
| `qtdmm.sweep(start, stop, n, log=False)` | n values from start to stop, log: evenly in decades |
| `qtdmm.add_device(parser, "--psu", kind=..., label=..., ...)` | an argparse argument for a device name: QtDMM's form offers the connected devices (of that kind) |
| `qtdmm.add_option(parser, "--tol", label=..., ...)` | `add_argument` with a label for QtDMM's form |

A refused command raises `qtdmm.ScpiError` with the SCPI error `code`
(-222 beyond a device's limit, -224 an unknown device name, ...).

When the script ends - also by an error or Ctrl+C - the outputs it
switched on go off, unless `qd.hold()` was called. QtDMM does the same
when the connection drops.

`qd.recording()` starts QtDMM's recorder at once, without the question for
a length; the length chosen last in QtDMM ends it, if there is one.

## Scripts in QtDMM

The toolbar button **Scripts** runs scripts from inside QtDMM; no
`pip install` needed, QtDMM brings the package along. It lists:

- the scripts of the open project (its folder `scripts`, the default
  project's too),
- older scripts of your own (`scripts` in QtDMM's configuration folder),
- the examples, in the submenu *Examples* (read only; *Copy to the project* puts one into the
  project's `scripts` to change it; one there of that name is replaced
  only after asking, the old file goes to the trash).

Each has *Run*, *Ask before running*, *May switch outputs*, *On the toolbar* (a button on the toolbar right after
*Scripts*), *Key...* (a key that runs it; one another command has is
refused), *Edit* and *Delete...* (to the trash, after asking; its button
and key go too). A script of blocks is one entry with the blocks' icon:
*Run* writes its Python (`name.py`, as F5 does) and runs it, *Edit* opens
the blocks, *Delete...* takes the blocks and that `name.py`. A `name.py`
changed by hand is a script of its own. In the project view the folder *Scripts* holds them: a
script opens in the script editor with a double click, and *Run script*
runs it. *New script...* asks how you want to write it: with **blocks**
(an empty `name.blocks.json`) or in **Python** (a small start with the names
of the open devices, `name.py`); either goes into the project's `scripts`
and opens in the script editor.

**Imports.** A script imports `qtdmm` and modules from your own folder
(`scripts` in QtDMM's configuration folder), not from the folder it lies
in: a project may come from someone else, and QtDMM's question before a
new project script covers that script only, not a `qtdmm.py` or `.pyc`
beside it. Put helper modules into your own folder.

**A form instead of a command line.** A script that reads its arguments
with `argparse` (and imports `qtdmm`) gets a form when it runs from QtDMM:
a field per argument, with its help - a number field, a list for
`choices`, a box for a switch, and for a device a list of the connected
devices by name (the script gets their SCPI name). An argument is a device
when it is added with `qtdmm.add_device(parser, "--psu", help="the supply")`
(that is `metavar="DEVICE"`) or is called `--psu`, `--meter`, `--gen`,
`--load`, `--dmm`, `--scope`. `kind="supply"`, `"generator"` or `"meter"`
lists only those (`--psu`, `--gen`, `--meter` and `--dmm` imply it);
`kind="voltage"` lists the devices with a value in volts, a generator
too (its RMS); with
one device that fits, it is chosen. `label="Power supply"` names the field;
for other arguments `qtdmm.add_option(parser, "--tol", label="Tolerance",
...)` does the same, else the name of the argument is the label. The form
also holds the tick whether the script may switch outputs. The last values
are filled in; *Next time run with these values without asking* skips the
form, *Ask before running* in the script's menu brings it back. A script
without `argparse` gets the same window with one line *Arguments*, taken
as on a command line (with a space in quotes). To build the form QtDMM
starts the script briefly with `QTDMM_DESCRIBE=1`: the package answers at
`parse_args()` and ends it, and `connect()` does nothing then.

```python
import argparse, qtdmm

p = argparse.ArgumentParser(description="U/I curve of a diode")
qtdmm.add_device(p, "--psu", kind="supply", label="Power supply", required=True, help="the supply")
qtdmm.add_option(p, "--stop", type=float, default=0.8, label="Last voltage", help="in V")
a = p.parse_args()
```

The **script editor** is a window of its own, a tab per file: Python
highlighted, line numbers, Tab as four spaces, the indent kept (one more
after a `:`), the matching bracket marked. Ctrl+F finds and marks every
place (F3 the next one, Esc closes the bar), Ctrl+H replaces, Ctrl+G goes
to a line, Ctrl+/ comments lines in and out, Ctrl+D doubles a line,
Alt+Up and Alt+Down move it; Ctrl and the mouse wheel change the size of the
text. The status line shows the cursor, insert or overwrite (Ins), the line
ends (kept when saving) and the size. **Settings → Scripts** has the font,
line numbers, wrapping, a line at a column and whether saving removes the
blanks at line ends. F5 saves and runs the script; its output shows below the text,
and the lines of a traceback are links to the line; a command QtDMM
refused shows as one such line, not a traceback through the package.
*Device* lists the
open devices and inserts `qd.device("...")`. *External editor* opens the
file in your own editor; what you save there is read in again.

A `.blocks.json` opens in the script editor as **blocks**, the way the
QtDMM Automation Editor shows them: the
categories, the blocks to drag, the workspace and the Python they make.
The name of a device or an alarm in a block offers the open devices and
their alarms to pick; any other name can be typed too.
**F5** saves the blocks, writes their Python next to them as `name.py` and
runs that, its output below the blocks. `name.py` says at its top that it
is written from the blocks: it is the script in the Scripts menu, on the
toolbar and for an alarm's *Script when raised*, and it is written anew with
every run. Changed by hand (or another file of that name), F5 asks before
replacing it. It is trusted as the blocks are: your own always, a project's
once you trusted it, a new one of yours from the start. A line of a
traceback in `name.py` leads to the block it came from (selected and
scrolled to); a block deleted since the run is reported in the status line.

*Edit as Python* above the generated Python turns the tab into a Python
script, not yet saved: `name.py` (when that is the one F5 wrote), else a
free `name-2.py`; there is no way back to the blocks, the blocks file stays
as it was.

A script runs as a program of its own with Python 3 (*Python
interpreter...* opens **Settings → Scripts**, where another one is chosen,
such as a venv with numpy). It reaches
QtDMM on a connection of its own, also with the SCPI server switched off.
What it prints shows in the window **Script output**, which has *Stop*:
the script gets Ctrl+C, so `finally` blocks run, and its outputs go off.

The first run of a script asks whether it may set supplies and generators
and switch their outputs. A script that came with a project somebody else
made is a program with your rights: QtDMM asks before it runs it the first
time, and again when it has changed.

## A script as a calculated value

A script can also compute a value of its own from other values, as a
device in *My devices*: `import qtdmm.node`, a function `@node.step`, see
[Calculated values: Logic node](calculated-values.md#logic-node-script).

## Examples

In `tools/qtdmm-py/examples`, each with `--help`:

- `diode_curve.py` - U/I curve of a diode or LED with a supply and a meter
- `bode.py` - magnitude response of a filter with a generator and a scope
  channel, gain in dB over a log frequency sweep
- `ac_bandwidth.py` - how far up in frequency a multimeter's AC range reads
  right
- `battery_discharge.py` - a load on until the battery is below a voltage,
  recorded, with marks

They also run against QtDMM's [simulated power supply and function
generator](calculated-values.md#simulated-power-supply) (*Add device*, the
tile **Simulated**), to try a script before the real bench is set up. The
simulated supply has no current reading: `diode_curve.py` needs a meter
across the diode there (`--vmeter` with `--resistor`).
