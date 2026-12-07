# QtDMM Handbook

QtDMM reads digital multimeters and other instruments over serial, USB-HID,
USB-TMC, Bluetooth LE, RFC 2217 or sigrok, shows the live readings on an
LCD-style display and a needle meter, and records them in a transient
recorder with thresholds, statistics and export. Several devices run side by
side on one bench, each with its own front panel; they can be combined into
calculated values, and power supplies and function generators are
controlled from their front panels too.

## Contents

- [Connecting a meter](connecting.md) — choosing the device, port types,
  manual settings, the status line; power supplies (OWON SPM, SCPI supplies).
- [My devices](my-devices.md) — your meters with their connections, switched
  with two clicks.
- [Needle meter](analog-meter.md) — the moving-coil style instrument: scale,
  red zone, readouts, styles.
- [The recorder](recorder.md) — live graph, recording and view; starting manually, at a time or on a threshold;
  zoom, pan and cursors; statistics; CSV export and import.
- [Readings table](readings-table.md) — every reading the meter sent, with
  time, mode and range; copy to a spreadsheet or export as CSV.
- [Project](project-basket.md) — optional: the files of a project in one folder,
  its benches, recordings, pictures, PDFs, LabPlot projects.
- [Poincaré plot](poincare-plot.md) — each reading against the next: how
  much the value scatters, noise against drift, SD1 and SD2.
- [XY diagram](xy-diagram.md) — one value against another: a diode's current
  against its voltage, a sensor against a reference.
- [Histogram](histogram.md) — how the readings of one value are distributed:
  one peak, two levels, outliers.
- [Heatmap](heatmap.md) — a third measured value shown by colour across two
  measurement axes.
- [Alarms](alarms.md) — a banner, sound, popup, program or the recorder when
  the reading leaves its range or stops coming.
- [PASS/FAIL limit test](limit-test.md) — nominal ± tolerance or lower and
  upper limit: PASS or FAIL, HI or LO and the deviation on the display.
- [Supported devices](supported-devices.md) — every meter QtDMM knows, with
  protocol and serial settings.
- [Your own board](microcontroller.md) — an Arduino, ESP32 or Pico sending
  its values as text lines (Serial Plotter, Teleplot).
- [Calculated values](calculated-values.md) — power from a voltage and a
  current meter: formulas over the values of your devices; simulated
  values, a simulated power supply and function generator for demos without
  hardware.
- [Bench meters through sigrok-cli](bench-meters.md) — Keysight, Agilent, HP
  and Siglent SCPI meters over USB-TMC, LAN or serial, with sigrok-cli doing
  the talking.
- [Bluetooth LE](bluetooth.md) — UNI-T, APPA, ZOTEK, OWON and HoldPeak meters
  over a Bluetooth connection; Victron devices and BTHome sensors over their
  broadcasts.
- [Meters over the network](remote-bridge.md) — qtdmm-bridge on a Raspberry Pi,
  serial and HID meters over RFC 2217, running it as a service.
- [SCPI server](scpi-server.md) — the meter as a network instrument: `*IDN?`,
  `READ?` over raw TCP, VXI-11 or HiSLIP for lxi-tools, Python or LabVIEW,
  announced by mDNS.
- [Python scripts](python.md) — measurements run from Python through QtDMM:
  sweep a supply or generator, read meters, results as a table and XY graph.
- [Web view](web-view.md) — the windows of QtDMM in a browser, to look at:
  a second screen, a colleague, a kiosk.
- [Command line](command-line.md) — options, several meters at once, debug output.
- [Keyboard and mouse](keyboard.md) — shortcuts in the main window and the
  graph, and how to give a command a key of your own.
- [Troubleshooting](troubleshooting.md) — permission errors, "QtDMM is
  running already", HID devices.

Press **Shift+F1** in QtDMM and click any control to get a short explanation
of it right where it is.
