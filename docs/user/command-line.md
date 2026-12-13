# Command line

```
qtdmm [options] [file...]
```

A `file` opens a project (`project.qtdmm` or a packed `.qtdmm-project`), a
bench (`.qtdmm-workspace`) or a recording (`.qtdmm-rec` or CSV), as a double
click in the file manager does. When QtDMM runs already with these settings,
it opens the file there instead of asking.

## Opening files by a double click

A package (deb, rpm, Arch, Nix, Flatpak) registers QtDMM for its files. For
the AppImage or a program built from the sources, **Settings → General →
Set up desktop integration** puts QtDMM into the application menu and
registers it for recordings, benches and projects, for this user
(`~/.local/share`); the desktop file starts the AppImage where it is now.
After moving the AppImage, set it up once more; **Remove** takes it back.

| Option | Meaning |
|---|---|
| `--config-id <id>` | Use the named configuration instead of `default`. Each id has its own settings file: its window, its views and the devices it connects. |
| `--connect <id>` | Connect the entry `<id>` of *My devices* at the start, after those connected last time; repeat it for more. Its readings reach the SCPI server (`INSTrument:SELect`), and it records with the others; see [SCPI server](scpi-server.md#qtdmms-own-commands). The ids are listed by `QTDMM:DEVice:CATalog?`. `--also <id>` (before 26.4) does the same. |
| `--load <file>` | Show the recording `<file>` (CSV or `.qtdmm-rec`) in the graph at the start, as *Import* does, and print how long loading took. |
| `--config-dir <dir>` | Directory for the configuration files (default: the platform's user config location). |
| `--vxi11-rpc auto\|system\|own` | For this run, where VXI-11 gets its portmapper from: the system's rpcbind, an own one on port 111, or automatically (see [SCPI server](scpi-server.md#vxi-11)). Replaces the setting without changing it. |
| `--vxi11-portmapper-port <port>` | For tests and development: VXI-11 with an own portmapper on this port instead of 111 (0: any free one), for this run. VISA libraries and lxi-tools ask port 111 and do not find it there; a client of your own (or a test) asks this port. |
| `--debug` | Print every frame received from the meter as hex to the console. Useful when a meter is not decoded correctly — include this output in a bug report. |
| `--debug-device <id>` | Print only the frames of the entry `<id>` of *My devices*; repeat it for more. Without the HID, Bluetooth and service messages of `--debug`. |
| `-h`, `--help` | Show the options. |
| `-v`, `--version` | Show the version. |

## Several meters at once

One QtDMM reads several meters, all alike. *Use* in the context menu
of an entry of [My devices](my-devices.md) (or dragging it onto
**Bench**, or *Connect* at the end of the assistant *Add
device*) connects the device in the same QtDMM, with a front panel of its
own; `--connect <id>` does the same at the start, and over SCPI
`QTDMM:DEVice:OPEN`. The node **Bench** of the sidebar (F9)
lists them with the values they read; *Remove from bench*
in the context menu closes one (see [My devices](my-devices.md#several-meters-front-panels-and-the-active-device)). They record together, on one
time base, and a [calculated value](calculated-values.md) reads them by
their names.

`--config-id` keeps a set of settings of its own (a file of its own).
A second QtDMM started with another id runs on its own, without a link to
the first; started with the same id it says that this one runs already.
The settings files of the instances of QtDMM 26.3 and earlier stay where
they are.

## Debug output

`--debug` writes each received frame as a line with the time, the device and the hex bytes, e.g.

```
12:34:56.789 UT61E: 30 30 30 30 30 31 3B 30 30 30 3A 30 0D 0A
```

These lines are exactly what the decoder test fixtures are made of, so a short
capture together with what the meter displayed at the time is the most useful
thing to attach when reporting a decoding problem.
