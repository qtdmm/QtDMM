[![Release](https://img.shields.io/github/v/release/qtdmm/QtDMM?sort=date)](https://github.com/qtdmm/QtDMM/releases)
[![License: GPL-3.0-or-later](https://img.shields.io/github/license/qtdmm/QtDMM)](https://github.com/qtdmm/QtDMM/blob/master/LICENSE)

[![Quality Gate](https://sonarcloud.io/api/project_badges/measure?project=qtdmm_QtDMM&metric=alert_status)](https://sonarcloud.io/dashboard?id=qtdmm_QtDMM)
[![Security](https://sonarcloud.io/api/project_badges/measure?project=qtdmm_QtDMM&metric=security_rating)](https://sonarcloud.io/dashboard?id=qtdmm_QtDMM)
[![Reliability](https://sonarcloud.io/api/project_badges/measure?project=qtdmm_QtDMM&metric=reliability_rating)](https://sonarcloud.io/dashboard?id=qtdmm_QtDMM)
[![Maintainability](https://sonarcloud.io/api/project_badges/measure?project=qtdmm_QtDMM&metric=sqale_rating)](https://sonarcloud.io/dashboard?id=qtdmm_QtDMM)

| Build               | Status |
| ------------------- | ------ |
| Windows             | [![Windows](https://github.com/qtdmm/QtDMM/actions/workflows/cmake-windows-platform.yml/badge.svg?branch=master)](https://github.com/qtdmm/QtDMM/actions/workflows/cmake-windows-platform.yml) |
| macOS               | [![macOS](https://github.com/qtdmm/QtDMM/actions/workflows/cmake-mac-platform.yml/badge.svg?branch=master)](https://github.com/qtdmm/QtDMM/actions/workflows/cmake-mac-platform.yml) |
| FreeBSD             | [![FreeBSD](https://github.com/qtdmm/QtDMM/actions/workflows/cmake-freebsd-platform.yml/badge.svg?branch=master)](https://github.com/qtdmm/QtDMM/actions/workflows/cmake-freebsd-platform.yml) |
| Flatpak             | [![Flatpak](https://github.com/qtdmm/QtDMM/actions/workflows/flatpak.yml/badge.svg?branch=master)](https://github.com/qtdmm/QtDMM/actions/workflows/flatpak.yml) |
| Nix                 | [![Nix](https://github.com/qtdmm/QtDMM/actions/workflows/nix.yml/badge.svg?branch=master)](https://github.com/qtdmm/QtDMM/actions/workflows/nix.yml) |
| Fedora Copr master  | [![Copr master](https://img.shields.io/badge/Fedora-Copr%20master-51A2DA?logo=fedora&logoColor=white)](https://copr.fedorainfracloud.org/coprs/frankb/QtDMM/package/qtdmm-git-master/) |
| Fedora Copr release | [![Copr release](https://copr.fedorainfracloud.org/coprs/frankb/QtDMM/package/qtdmm/status_image/last_build.png)](https://copr.fedorainfracloud.org/coprs/frankb/QtDMM/package/qtdmm/) |
| openSUSE (OBS)      | [![OBS build result](https://build.opensuse.org/projects/electronics/packages/QtDMM/badge.svg?type=default)](https://build.opensuse.org/package/show/electronics/QtDMM) |

# QtDMM

**QtDMM** is a cross-platform digital multimeter (DMM) readout application
with a built-in, configurable transient recorder. It's especially useful for users
of older multimeters whose original software no longer runs on modern operating
systems.

QtDMM provides a reliable, open-source alternative to outdated or proprietary DMM
software and runs on current **Linux**, **Windows**, **macOS** and **FreeBSD**
systems.

Website with downloads and the online handbook: **<https://qtdmm.de>**,
contact: <hello@qtdmm.de>.
Source code and bug reports: <https://github.com/qtdmm/QtDMM>.

![QtDMM with five meters on one bench: front panels, a needle meter and the graph](user/bench-five-meters.png)

## Features

**Measure**

- Hundreds of meters: handheld and bench multimeters, clamp meters,
  thermometers, luxmeters, air quality and battery monitors, solar
  chargers, your own Arduino/ESP32 board (see [Supported devices](user/supported-devices.md))
- Manual settings for meters not in the list yet
- Several devices at once on one bench, each with its own front panel,
  recording on one time base (see [My devices](user/my-devices.md))
- Up to 16 values per device: every channel of a supply, every probe of a
  thermometer
- Calculated values across devices (power from a voltage and a current),
  simulated meters, power supplies and function generators for demos and
  testing (see [Calculated values](user/calculated-values.md))

**Control**

- Power supplies: OWON SPM/SPE, Korad and clones, Rigol DP, Keysight
  E36300 and Rohde & Schwarz HMC/NGE/HMP with all channels - voltage,
  current limit, output, OVP/OCP, every setting read back
- Function generators: Rigol DG, Siglent SDG, Juntek JDS6600, the generator of the OWON SDS215S
- ARM and an emergency off for all outputs (ALL OFF, Ctrl+Pause)

**Show and analyse**

- LCD display and needle meter with auto-ranging scale; windows arranged
  automatically or freely
- Live graph with zoom, cursors, statistics and notes; several graphs
- XY diagram, histogram, heatmap and Poincaré plot
- Readings table: every value the meter sent, with time, mode and range
  (see [Readings table](user/readings-table.md))
- PASS/FAIL limit test with tolerance (see [Limit test](user/limit-test.md))
- Alarms: banner, sound, popup, program, recorder start/stop or output on/off when a
  reading leaves its range, overloads or stops coming (see [Alarms](user/alarms.md))

**Record and export**

- Transient recorder: started by hand, at a time or on a threshold
- Export as CSV, Excel (.xlsx), OpenDocument (.ods) or a LabPlot project;
  the graph as SVG, PDF, PNG or JPEG
- Projects: recordings, pictures, a photo of the setup and data sheets of a
  measurement in one folder (see [Project](user/project-basket.md))

**Connect**

- RS-232 and USB-serial, USB-HID cables (HE2325U/CH9325, CP2110, CH9329,
  Brymen BU-86X), USB-TMC instruments
- Bluetooth LE: UNI-T, APPA, ZOTEK/ANENG, OWON and HoldPeak meters, Victron
  "Instant Readout", BTHome sensors (see [Bluetooth LE](user/bluetooth.md))
- RFC 2217 with **qtdmm-bridge** on a Raspberry Pi, found by mDNS (see
  [Meters over the network](user/remote-bridge.md)); sigrok-cli for further
  bench meters (see [Bench meters](user/bench-meters.md))

**Automate and share**

- SCPI server over raw TCP, VXI-11 and HiSLIP: every device answers
  `*IDN?` and `READ?` for lxi-tools, Python or LabVIEW, announced by mDNS
  (see [SCPI server](user/scpi-server.md))
- Web view: QtDMM's windows in a browser (see [Web view](user/web-view.md))

## Key Advantages

- Old and new meters alike, where the maker's software no longer runs
- Meters, supplies and generators on one bench, measured and controlled
  together
- Linux, Windows, macOS and FreeBSD; no proprietary software required
- Fully **open source**, licensed under the GPL version 3 or later
- Easy to extend: a new meter is one decoder with its test vectors

## Documentation

- **[User Guide](user/index.md)** — connecting a meter, the recorder, CSV
  export, troubleshooting, keyboard shortcuts. The same pages are built into
  QtDMM as its handbook (F1).
- **[Protocols](protocols/index.md)** — the wire protocols of the supported
  meters: which decoder handles which device, the original protocol notes and
  captures, and the test vectors derived from them.
- **[Development](dev/index.md)** — building, testing, and extending QtDMM,
  including how to add support for a new meter; the Doxygen API
  documentation is at <https://qtdmm.github.io/QtDMM/api/>.
- **[Contributing](https://github.com/qtdmm/QtDMM/blob/master/CONTRIBUTING.md)** —
  reporting a bug or a meter, capturing a meter's frames, translations and
  pull requests.

This site is published at <https://qtdmm.de/docs/>. Build it locally with
`pip install mkdocs` and `mkdocs serve` from the repository root.

## Licensing

- **0.9.5 until today tuxmaster and various contributors, see AUTHORS file**
- **0.9.3 and before (c) 2001-2016 M.Toussaint <qtdmm@mtoussaint.de>**

QtDMM 0.9.0 and beyond is distributed under the GNU General Public License,
version 3 or (at your option) any later version. Versions before 0.9.0 are
licensed under the GNU GPL version 2 or later.
