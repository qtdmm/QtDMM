# Connecting a meter

## Add device

The quickest way: plug the meter in, switch it on and choose **Add
device...**, the device symbol at the left of the toolbar. It sets the meter up step
by step and keeps it in [My devices](my-devices.md). A window without a
meter - the first start - shows nothing but a big **Add device** button.

1. **How is it connected?** *Cable* (USB cable of the meter, USB-serial
   adapter, serial port), *Bluetooth*, *Network* or *sigrok*; also
   *Simulated* - test signals, a power supply or a function generator, to
   try QtDMM without hardware - and
   *Calculated*: a list of what can be calculated from your devices
   (*Formula*, *Integral*), with what each does and a search. Their
   settings follow on one page, then step 4 (see
   [Calculated values](calculated-values.md)).
2. **Where?** For a cable, Bluetooth or the network QtDMM looks right away,
   only there, and lists every port it finds, the recognised meters first. A USB cable
   names the meter family it belongs to (UT-D04: the serial UNI-T meters,
   UT-D09: UT61B+/D+/E+ and UT161, BU-86X: Brymen, the TFA AIRCO2NTROL), a
   Bluetooth meter its name, a USB-serial adapter its chip. A device you keep
   in My devices says so - also when the port has another name now
   (`/dev/ttyUSB0` for the saved `/dev/serial/by-id/...`, another
   `/dev/hidraw` number) - and a port in use says *In use here* or which
   open device has it. In the network these are the ports of a
   [qtdmm-bridge](remote-bridge.md) announcing itself by mDNS. Click one, or
   type the port (a Bluetooth address, `host:port` of a bridge or another
   RFC 2217 server) into **Port**. A device QtDMM may not open is listed with the
   reason, and **How to fix...** shows the commands - see
   [Troubleshooting](troubleshooting.md).
3. **Which meter?** The name, then the meter's settings, with the likeliest
   model chosen - only the models of that connection are offered. What is
   behind a serial port, a UT-D04 cable or a bridge port QtDMM cannot tell yet: choose
   yours. A Victron device needs its key here. One of My devices comes with
   its own name and model: it is changed, not added a second time.
4. **Connect it now?** *Connect* keeps it in My devices and connects it at
   once, *Save only* keeps it in My devices without connecting - *Connect*
   in its context menu reads it later (see [My devices](my-devices.md)).

sigrok skips step 2.

## Choosing the device by hand

Step 3 of [Add device](#add-device) and **Settings...** of a device in the
sidebar (Shift+F8 for the one chosen there) hold the settings of the meter:

1. Pick the **vendor** in the first box. The second box then lists only that
   vendor's models. *All vendors* shows the complete list; *Manual settings*
   lets you enter the serial parameters yourself.
2. Pick the **model**. Baud rate, data bits, parity, stop bits, DTR / RTS,
   protocol and display resolution come from QtDMM's device table; there is
   nothing to set, so they are not shown. You can also start typing
   into the model box; the search covers every vendor and switches the vendor
   box for you.
3. Choose the **port** (see below).

With *Manual settings* the serial parameters, the protocol and **DTR** /
**RTS** are shown: set them, DTR / RTS if the meter's cable needs them
powered. **Lines per reading** is for meters that send one line per value
(the Metex M-3850D sends four): each line becomes a value of its own, the
first one the main value. Leave it at 1 for all others.

Manual settings are for meters that are not in the table yet. If you find a
combination that works, please report it on the project page so it can be
added — see [Supported devices](supported-devices.md).

## Port types

The port box lists everything QtDMM found, prefixed with its type:

| Prefix | Backend | Typical entry |
|---|---|---|
| `Serial` | RS-232 and USB-serial adapters | `/dev/ttyUSB0`, `/dev/ttyS0` (Linux), `/dev/cuaU0` (FreeBSD), `COM3` (Windows) |
| `HID` | USB-HID cables: WCH CH9325 / Hoitek HE2325U (UT-D04 and compatible, many Uni-Trend meters), both revisions of the newer UT-D09 (SiLabs CP2110, or WCH CH9329 at a fixed 9600 8N1; the cable of the UT61B+/D+/E+) and Brymen's BU-86X adapter (BM52x/BM82x/BM86x) | `HID 0x1a86:0xe008 /dev/hidraw2` (Linux), `HID 0x1a86:0xe429 \\?\hid#…` (Windows) |
| `RFC2217` | serial port on another machine, via an RFC 2217 server | `localhost:4000` |
| `MODBUSTCP` | a Modbus device behind a Modbus TCP gateway (RTU on its serial side, e.g. an RDTech supply); *Connection* *Modbus TCP (gateway)* in the network fields | `MODBUSTCP 192.168.1.30:502` |
| `Sigrok` | any meter that `sigrok-cli` supports; the SCPI bench meters in the model list set this up in their own group ([Bench meters](bench-meters.md)) | `scpi-dmm:conn=/dev/ttyUSB0` |
| `BLE` | Bluetooth LE broadcasts: Victron SmartShunt / MPPT / Phoenix Inverter ([Bluetooth LE](bluetooth.md)); set up in its own group instead of the port box | `CB:09:E4:16:33:DB` |
| `BLEGATT` | Bluetooth LE connection: UNI-T UT60BT ([Bluetooth LE](bluetooth.md)); set up in the same group | `18:90:67:F1:AB:9E` |
| `TCPIP` | instruments that speak SCPI on the network, raw on port 5025 (LXI instruments, a USB-TMC-to-LAN bridge) ([Instruments on the network](#instruments-on-the-network)) | `TCPIP 192.168.1.20:5025`, `TCPIP0::192.168.1.20::5025::SOCKET` |
| `USBTMC` | instruments that speak SCPI over USB without a serial port (USB-TMC), on Linux through the kernel's `usbtmc` driver, on macOS and FreeBSD through libusb ([USB-TMC instruments](#usb-tmc-instruments)) | `USBTMC /dev/usbtmc0`, `USBTMC usb:5345:1235`, `USB0::0x5345::0x1235::INSTR` |

RFC2217 and sigrok entries are not detected automatically - except the
ports of a [qtdmm-bridge](remote-bridge.md) announcing itself by mDNS, which
[Add device](#add-device) lists under *Network*, where a `host:port` can be
typed as well. A sigrok meter is set up with its model, see
[Bench meters](bench-meters.md); `sigrok-cli --help` and the
[sigrok hardware list](https://sigrok.org/wiki/Supported_hardware#Multimeters)
tell you the driver string. The path to `sigrok-cli` is under **Settings →
General → Programs** if it is not in your `PATH`. Ports set up on the former
settings page *Special ports* are still offered.

Any program that fully implements RFC 2217 (including remote port setup) works
as the server, e.g. `ser2net`. QtDMM ships its own: **qtdmm-bridge**
(`tools/qtdmm-bridge/` in the sources), a single Python file for a Raspberry
Pi or any other box next to the meters:

```
qtdmm_bridge.py --list                                   # what is connected?
qtdmm_bridge.py --port 4000=/dev/ttyUSB0 --port 4001=/dev/ttyUSB1
```

It serves one meter per TCP port, needs only Python 3.11 and pyserial, keeps
the connection when a cable is unplugged and re-plugged, and takes the line
settings from QtDMM - the meter model is chosen in QtDMM as usual. On Linux
it also serves the **USB-HID cables** (`hid:1a86:e008` for a UT-D04/UT803
type cable, UT-D09, Brymen BU-86X), so a HID meter on a Raspberry Pi is
reachable over the network too. See its `README.md` for the configuration
file, the udev rule and the SSH-tunnel setup; there is no authentication, so
keep it on a trusted network. The whole setup, including running the bridge
as a service, is on [Meters over the network](remote-bridge.md).

### Windows: USB-serial cables without a COM port

Many meter cables are a USB-serial chip (Silicon Labs CP210x, WCH CH340,
FTDI). When Windows lists the cable, for example as "CP2102 USB to UART
Bridge Controller", but gives it no COM port, install the chip maker's
driver; for the CP210x that is the
[Silicon Labs CP210x VCP driver](https://www.silabs.com/software-and-tools/usb-to-uart-bridge-vcp-drivers)
(Universal Windows Driver; 6.6.0.0 and 11.6.0.420 tried with a
PeakTech 2025 A).

### PeakTech 2025 A

Choose *PeakTech 2025 A*, not *2025*: the older 2025 is another meter
with another protocol. Turn the meter's data output on.

### ZOYI ZT-703S with OpenOSC

The ZT-703S sends nothing with its own firmware. With
[OpenOSC](https://github.com/bve/OpenOSC), a free replacement firmware, it
is a USB serial port (`/dev/ttyACM0`, `COM5`) that QtDMM asks for each
reading (SCPI). Choose *ZOTEK ZT-703S OpenOSC* and that port; the baud rate
does not matter.

- The meter has to be in its multimeter mode: in scope mode its USB has no
  multimeter, and switching between the two reconnects USB.
- Connect it to a port of the computer, not through a hub, and with the
  performance profile 200/100 (OpenOSC's USB needs it).
- **The USB port is not isolated from the meter's inputs.** Do not measure
  mains or anything not referenced to the computer's ground while the USB
  cable is connected.

### USB-TMC instruments

Oscilloscopes, bench meters, power supplies and generators often speak SCPI over USB as a
*USB Test & Measurement Class* device instead of a serial port. On Linux the
kernel's `usbtmc` driver makes each one a `/dev/usbtmc0`, `/dev/usbtmc1`, ...;
*Add device* lists them under *Cable* with the maker and product the
instrument tells USB, and the port box offers them as `USBTMC /dev/usbtmc0`.
Choose the model as usual: the instrument's protocol is the model's, USB-TMC
only carries it. The list puts the maker's models first (Rigol, Keysight,
Rohde & Schwarz, OWON, Alientek by their USB ids) and the model the instrument's
USB product name mentions before them; QtDMM does not open the instrument
for that, a program using it is not disturbed.

- QtDMM asks one question at a time and waits up to a second for the
  answer; a command without a question mark is only sent.
- **Alientek DM40A, DM40B, DM40C** work with the free firmware
  [opendm40](https://github.com/opendm40/opendm40) only; the maker's own has
  no such interface. After a change of function the meter settles before its
  first value, up to 4 s, high resistances up to 8 s, and QtDMM waits for it.
  While the meter's own data logger runs there are no readings. In its wave view,
  with the second channel and during an inrush measurement it answers as for an
  overload, and QtDMM shows `OL`. Not tried with a real meter yet.
- Your user needs read and write access to `/dev/usbtmc*`. The packages
  install QtDMM's udev rule for it; for the AppImage or Flatpak, put
  `SUBSYSTEM=="usbmisc", KERNEL=="usbtmc*", TAG+="uaccess"` into
  `/etc/udev/rules.d/70-qtdmm.rules` (*Add device* shows the line and the
  commands when the access is missing). For libusb (below) add
  `SUBSYSTEM=="usb", ENV{DEVTYPE}=="usb_device", ENV{ID_USB_INTERFACES}=="*:fe03??:*", TAG+="uaccess"`.
- **macOS and FreeBSD** have no such driver: QtDMM talks to the instrument
  through libusb itself, port entry `USBTMC usb:5345:1235` (vendor and
  product id; a serial number after a third colon when two alike are
  plugged in), or its VISA name `USB0::0x5345::0x1235::INSTR` (as NI MAX,
  Keysight IO Libraries or PyVISA show it; on Linux that finds the
  instrument's `/dev/usbtmcN`). macOS needs nothing more. On FreeBSD your user needs access
  to the instrument's `/dev/ugen*`: the package installs
  `/usr/local/etc/devd/qtdmm.conf` (in the sources `assets/freebsd/qtdmm.conf`),
  which gives it to the group `dialer`; then `service devd restart`,
  `sudo pw groupmod dialer -m $USER`, log in again and plug the instrument in again.
- **Linux through libusb** (for tests, or when the kernel driver gives
  trouble): start QtDMM with `QTDMM_USBTMC_LIBUSB=1` in the environment.
  QtDMM then takes the instrument from the usbtmc driver while it is
  connected and gives it back afterwards (`/dev/usbtmcN` is gone
  meanwhile; the lists then show only the `USBTMC usb:…` entries); the udev rule above has
  a second line for this (the USB device with a USB-TMC interface).
- **Windows** has no way yet; a USB-TMC instrument can be read through
  sigrok-cli there ([Bench meters](bench-meters.md)).
- **Cable and port:** some instruments are picky. The OWON SDS215S runs at
  USB 2.0 high speed but reports bulk endpoints of 64 bytes, where high
  speed requires 512 (a firmware fault, not the driver's). Plugged directly
  into a USB 3 port it may not work; behind a USB 2.0 hub it does (also on
  today's computers, whose USB 2.0 ports are driven by the same xHCI
  controller). A short, good cable matters more than with a serial adapter. To
  look at an instrument: `lsusb -t` shows the speed (480M) and the hub it
  hangs on, `lsusb -v -d <vendor>:<product> | grep wMaxPacketSize` its
  endpoints.
- **Instruments on a bench away from the computer:** put a USB 2.0 hub with
  its own power supply on the bench and run one good cable to the computer
  (1.5 m is no problem, USB 2.0 allows up to 5 m); keep the cables from the
  hub to the instruments short. Better not a USB 3 hub for instruments like the SDS215S above.
- An instrument keeps an answer that was asked for but not read (another
  program quit while asking, or the answer came after QtDMM stopped
  waiting). QtDMM clears it when it opens the instrument and after a
  question without an answer, so the next question gets its own answer.

### Instruments on the network

Instruments with a LAN port (LXI) answer SCPI on port 5025; so does a
USB-TMC instrument behind a USB-to-LAN bridge (a Raspberry Pi, for example).
[Add device](#add-device) → *Network* lists those that announce themselves
over mDNS (`_scpi-raw._tcp`, `_lxi._tcp`); a click fills the fields below.
Any other one: choose the *Connection* (*SCPI over TCP (socket)*,
*qtdmm-bridge*, *RFC 2217*), type the *Address* and the *Port* (the standard
one comes with the connection: 5025 for SCPI). A VISA name
(`TCPIP0::192.168.1.20::5025::SOCKET`) or `host:port` pasted into the
address fills the fields. **Test** asks it `*IDN?` and shows the answer;
**Next** chooses the model it names (it asks itself when not tested). Every
SCPI model of the list works this way: the way is part of the port, not of
the model. The device settings show the same fields. In the settings file the
port is one entry, `TCPIP 192.168.1.20:5025` (`TCPIP host` alone means port
5025) or the VISA name.

- A connection that breaks shows as for an unplugged cable; QtDMM connects
  again by itself.
- Raw SCPI has no device clear: an answer that comes after QtDMM stopped
  waiting is dropped before the next question.
- **OWON VDS1022** (a USB PC oscilloscope): QtDMM reads it through the SCPI
  server of OWON's PC software, `TCPIP 127.0.0.1:5188` with the software
  running. QtDMM reads both channels: peak to peak, frequency, RMS,
  maximum, minimum and average. QtDMM can start that software itself: the
  device's right-click menu in the sidebar has *Start OWON VDS…*, and in its
  settings *Program* takes another command (empty: the installed one, from
  its desktop entry `owon-vds-tiny`) and *Start when connecting* starts it
  whenever the device is connected and the software does not answer yet.
  Only for an address of this computer.
- **VXI-11**, the older LAN protocol of VISA: choose it as *Connection*, or
  paste the VISA name (`TCPIP0::192.168.1.20::inst0::INSTR`). The device is
  `inst0` on nearly every instrument; a GPIB gateway has others
  (`gpib0,22`). QtDMM asks port 111 of the instrument for the VXI-11 port,
  so a firewall has to let both through. It has a device clear: after a
  question without answer the instrument is cleared. Tested against other
  programs' and QtDMM's own side of the protocol, not yet with a real
  instrument - tell us how yours works.
- **HiSLIP**, the newer LAN protocol of VISA: the same way, as *Connection*
  or by the VISA name (`TCPIP0::192.168.1.20::hislip0::INSTR`; another port
  than 4880 as `hislip0,4881`). One port, and a device clear as VXI-11 has.
  QtDMM speaks version 1.0, without encryption. Not yet tested with a real
  instrument either.

#### SCPI terminal

*Menu → SCPI terminal...* talks SCPI with an instrument by hand, in a window
of its own. Type its address as in *Add device* (`TCPIP host:5025`, a VISA
name for VXI-11, HiSLIP or USB, `USBTMC /dev/usbtmc0`) and press
*Connect*: the terminal asks `*IDN?` and names the instrument. A line with
`?` waits for its answer (2.5 s at most), a command is only written; the
log shows both with the time and how long the answer took, a binary block
only with its size. Up and Down go through the lines sent before, also
after a restart; the last ten addresses are kept. *Ask SYST:ERR? after each
line* shows an error the instrument reports. A line that may switch an
output on (`OUTP ON`) is sent only after a question. *Save log...* writes
the log into the open project.

The list before the line holds the commands the instrument's model knows,
found by its `*IDN?` answer (manufacturer and model), then those every
instrument knows (`*RST`, `SYST:ERR?` ...). One picked goes into the line;
under the line a short usage shows for the command being typed, in short
or long form (`MEAS:VOLT?`, `MEASure:VOLTage?`). QtDMM brings lists for a
few models; your own go into `scpi-commands.json` in the config directory
and come before the shipped ones:

```json
{ "sets": [ { "models": ["OWON,SPM"],
              "commands": [ { "command": "VOLTage", "usage": "<volts> - the voltage set" } ] } ] }
```

`models` holds the start of "manufacturer,model" as `*IDN?` answers it (an
empty list: every instrument); a command is written with its short form in
capitals. A usage with ` - ` (arguments, then what it does) puts a blank
after the command when it is picked.

For a device QtDMM has connected and reads over SCPI (SCPI supplies,
OWON SPM/SDS/XDM, Rigol DG, OpenOSC, another QtDMM ...), *SCPI terminal...*
in its menu in the sidebar, or the key with the terminal (`>_`) at the left of its front panel, talks
through that connection: the lines go
between QtDMM's own questions, which go on meanwhile. A command is followed
by `*OPC?` there, so the terminal knows when the instrument took it. Its
answers are not readings and change nothing on the front panel; a setpoint
or an output switched here shows there with the device's next read-back.
Binary blocks do not fit between the device's lines: ask those on a
connection of the terminal's own. With an address typed in, the terminal
opens a connection of its own; an instrument that takes only one
connection (USB-TMC, many on the network) is not reachable that way while
QtDMM has it connected as a device - use its menu then.

#### Your own SCPI instrument

An SCPI instrument that is not in the model list can be described in a file:
what QtDMM asks and what the answers mean. Put one file per instrument,
ending in `.json`, into the folder `scpi-devices` of the config directory
(next to `scpi-commands.json`) and start QtDMM again. The model is in the
list then, under the maker the file names, and is connected like any other
SCPI model.

```json
{ "vendor": "Acme", "model": "DMM100", "type": "bench_dmm",
  "idn": "ACME,DMM100,", "interval": 500,
  "serial": { "baud": 9600, "stopBits": 1 },
  "values": [
    { "query": "MEAS:VOLT?", "unit": "V", "mode": "DC", "name": "Input" },
    { "query": "MEAS:TEMP?", "unit": "°C", "every": 5 } ] }
```

Complete files, a multimeter with function keys, a power supply and a
function generator, are in
[assets/scpi-devices](https://github.com/qtdmm/QtDMM/tree/master/assets/scpi-devices)
of the sources; copy one and change it.

`vendor`, `model` and `values` (or `supply`, `generator` or `load`, below) are needed, the rest is
optional:

- `type`: `bench_dmm` (the default), `handheld_dmm`, `thermometer`,
  `environment`, `power_supply`, `function_generator`, `electronic_load`, `relay`, `generic` ...; it chooses the picture.
- `idn`: how the instrument's `*IDN?` answer starts, maker and model:
  `"ACME,DMM100,"` (with the last comma `DMM1000` is not meant), or a list
  of such texts. *Add device → Network* chooses the model by it. The
  [SCPI terminal](#scpi-terminal) shows the answer.
- `interval`: milliseconds between two questions, 50 to 10000, 500 without
  it (a supply, generator or load: see below). An instrument that needs longer than twice this for an answer needs a
  larger one, or its answers are taken for the wrong question.
- `serial`: `baud`, `bits`, `stopBits` and `parity` (`none`, `even`, `odd`),
  for an instrument on a serial port; 9600 8N1 without it.

Each of the up to 16 values has a `query`, a question ending in `?`, and:

- `unit`: `V`, `A`, `Ω`, `W`, `Hz`, `F`, `°C`, `%RH` ..., without a prefix;
  QtDMM shows mV or kΩ by itself. `factor` converts: an answer in mA is
  `"unit": "A", "factor": 0.001`.
- `mode`: `DC`, `AC`, `AC+DC`, `DIODE` or `CONT`.
- `function` instead of `unit` and `mode`: the question that tells what is
  measured, `CONF?` or `FUNC?` on most multimeters.
- `name`: how the value is called in QtDMM.
- `field`: which element of an answer with several (`12.5,0.25`), from 1.
  Values with the same question are read from one answer.
- `every`: asked in every n-th round only; one value has to be asked in
  every round.
- `before`: commands sent before the question (`INST:SEL CH2`), and
  `settle`: the milliseconds to wait between the two. QtDMM sends what the
  file says, each time: nothing that switches an output belongs here.

Some instruments have to be told to measure first. `init` is a list of
commands QtDMM sends once after connecting, and again when the instrument was
switched off and on; `initSettle` the milliseconds to wait behind them:

```json
  "init": [ "TRIG:COUN INF", "INIT" ], "initSettle": 200,
```

Behind them QtDMM asks the first `function`, or `*OPC?` without one. An
instrument that measures without end after `INIT` may never answer `*OPC?`:
name another question with `confirm` then (`"confirm": "SYST:VERS?"`).

They go out without a question, also after a loose cable in the middle of a
measurement. So a file with a command there that resets the instrument
(`*RST`, `*RCL`, `SYST:PRES`), switches an output or a load (`OUTP`, `INP`) or
sets a voltage, current or power is refused. QtDMM knows the usual names only:
a maker's own command for the same is up to you. `SYST:REM` locks the keys of
many instruments.

Keys under the display come from a list `keys`, next to `values`:

```json
  "errors": true,
  "keys": [
    { "key": "dcv", "command": "CONF:VOLT:DC" },
    { "key": "ohm", "command": "CONF:RES" },
    { "label": "Zero", "command": "CAL:ZERO", "settle": 500 } ]
```

- `key`: one of QtDMM's own buttons: `dcv`, `acv`, `dca`, `aca`, `ohm`,
  `cont`, `diode`, `cap`, `freq` and `temp` light up for the function
  measured; `hold`, `range`, `auto`, `rel` and the others of
  [`QTDMM:KEY`](scpi-server.md) work too. Or `label`: a button with this
  text, up to 12 characters, at most 12 of them.
- `command`: what the key sends, a command without an answer.
- `settle`: the milliseconds the instrument needs after it.

After a key QtDMM asks what is measured now (the first `function`), or
`*OPC?` without one; `confirm` names another question, for an instrument
that does not know `*OPC?`. With `"errors": true` it asks `SYST:ERR?` then
and shows why the instrument refused. A key is also pressed by
`QTDMM:KEY "own:zero"` over SCPI, so think twice before giving one to an
output.

**A power supply** has `supply` instead of `values`. QtDMM gives it the same
front panel as the [supplies it knows](#scpi-bench-supplies-rigol-dp-keysight-agilent-hp-rs):
it measures voltage, current and power of each channel and sets what the
file has a command for.

```json
{ "vendor": "Acme", "model": "PSU302", "idn": "ACME,PSU302,", "errors": true,
  "supply": {
    "select": "INST:NSEL {ch}",
    "channels": [ { "name": "CH1", "uMax": 30, "iMax": 2 },
                  { "name": "CH2", "uMax": 6, "iMax": 5 } ],
    "measure": { "voltage": "MEAS:VOLT?", "current": "MEAS:CURR?" },
    "voltage": "VOLT", "current": "CURR", "ovp": "VOLT:PROT",
    "output": { "query": "OUTP?", "on": "OUTP ON", "off": "OUTP OFF" } } }
```

- `channels`: 1 to 4, with what each can set: `uMax`, `iMax` and, where it
  is not 0 V, `uMin`. QtDMM never asks for more than that.
- `select`: the command that chooses a channel; `{ch}` is its number, from 1.
  It goes out in one line with each command. An instrument with the channel
  in its commands has `{ch}` there instead: `"voltage": "CH{ch}:VOLT"`. With
  one channel neither is needed.
- `measure`: the questions for the output's voltage and current.
- `voltage`, `current`, `ovp`, `ocp`: the commands for the setpoints and the
  protection, without a value. QtDMM sends `VOLT 5.000` and asks `VOLT?`
  behind it; a setpoint counts only when the supply gives it back.
- `output`: `query` has to answer `ON` or `1`, `OFF` or `0`.
- `mode`: a question that answers `CV` or `CC`.
- `interval`: 50 to 300, 200 without it.

Setting needs `uMax` and `iMax` of every channel, `voltage` and all three of
`output`. Without one of them the supply is only measured, and the log says
which one is missing. Switching an output on asks first, or ARM; E-Stop and
Ctrl+Pause switch it off.

After connecting, and after each pause in which the device did not answer,
QtDMM reads the output and the setpoints first: a supply switched off and on
meanwhile starts with its own. Until then the front shows dashes and nothing
switches the output on, no script and no alarm either; off always works. A
device that does not answer these questions is switched on only on its
front, with a question, also when ARMed (a relay card's tooltip says it).

Try a new file with nothing connected to the supply, and compare its display
with QtDMM's: limits that are too high or an `off` that does something else
are mistakes QtDMM cannot see.

**A function generator** has `generator` instead of `values`, and the same
front panel as the Rigol DG. QtDMM reads frequency and amplitude of each
channel and sets what the file has a command for.

```json
{ "vendor": "Acme", "model": "AWG25", "idn": "ACME,AWG25,", "errors": true,
  "generator": {
    "channels": [ { "name": "CH1", "fMax": { "sine": 25e6, "square": 5e6, "ramp": 1e6, "pulse": 5e6 },
                    "ampMax": 10, "offsetMax": 5 } ],
    "shape": "FUNC", "frequency": "FREQ", "amplitude": "VOLT", "amplitudeUnit": "VOLT:UNIT",
    "offset": "VOLT:OFFS", "duty": "FUNC:PULS:DCYC", "symmetry": "FUNC:RAMP:SYMM",
    "output": { "query": "OUTP?", "on": "OUTP ON", "off": "OUTP OFF" } } }
```

- `channels`: 1 or 2. `fMax` names the shapes the generator has (`sine`,
  `square`, `ramp`, `pulse`), each with its highest frequency in Hz; `fMin`
  is the lowest one. `ampMax` (and `ampMin`) are in Vpp; offset and half the
  amplitude together stay within `offsetMax`.
- `shape`, `frequency`, `amplitude`, `offset`, `duty` (of the pulse) and
  `symmetry` (of the ramp): the commands without a value, read back with a
  `?` behind them. With two channels each has `{ch}` for the channel's
  number: `"SOUR{ch}:FREQ"`.
- `amplitudeUnit`: the command for the amplitude's unit. QtDMM sends it with
  `VPP` before each amplitude. Give it when the generator can be set to Vrms
  or dBm: otherwise 5 Vpp may become 5 Vrms, nearly three times as much.
- `shapes`: the generator's names where they are not `SIN`, `SQU`, `RAMP`
  and `PULS`: `"shapes": { "ramp": "TRI" }`.
- `output` and `interval` as for a supply.

Setting needs `fMax`, `ampMax` and `offsetMax` of every channel, `shape`,
`offset` and all three of `output`; else the generator is only read, and the
log says which one is missing. Look at the output of a new file with an
oscilloscope before anything is connected to it.

**An electronic load** has `load` instead of `values`, and the same front
panel as the [simulated one](calculated-values.md#simulated-electronic-load).
QtDMM measures voltage, current and power of each channel and sets what the
file has a command for.

```json
{ "vendor": "Acme", "model": "EL300", "idn": "ACME,EL300,", "errors": true,
  "load": {
    "channels": [ { "name": "CH1", "iMax": 30, "uMax": 150, "pMax": 300, "rMin": 0.1, "rMax": 5000 } ],
    "measure": { "voltage": "MEAS:VOLT?", "current": "MEAS:CURR?", "power": "MEAS:POW?" },
    "mode": { "set": "FUNC", "cc": "CURR", "cv": "VOLT", "cr": "RES", "cp": "POW" },
    "current": "CURR", "voltage": "VOLT", "resistance": "RES", "power": "POW",
    "input": { "query": "INP?", "on": "INP ON", "off": "INP OFF" } } }
```

- `channels`: 1 to 4, each with its ratings in A, V, W and Ω. QtDMM never
  asks for more than that.
- `measure`: without `power` it is voltage times current.
- `mode`: `set` is the command for the mode, `cc`, `cv`, `cr` and `cp` the
  word behind it for each mode the load has. `FUNC?` has to answer the same
  word or a longer form of it (`CURRENT`).
- `current`, `voltage`, `resistance`, `power`: the command for the setpoint of
  CC, CV, CR and CP, without a value, read back with a `?` behind it.
- `input`: `query` has to answer `ON` or `1`, `OFF` or `0`.
- `select` and `interval` as for a supply.

Setting needs `set`, all three of `input` and at least one setpoint, each
setpoint with its word and its rating in every channel (`iMax`, `uMax`,
`rMax`, `pMax`). Leave out the setpoint of a mode whose rating you do not
know; with one missing the load is only measured, and the log says which.
Switching the input on asks first, or ARM; E-Stop and Ctrl+Pause switch it
off.

**From TestController:** its device files (folder `Devices`) describe many
SCPI instruments too. The Python script
[testcontroller2qtdmm.py](https://github.com/qtdmm/QtDMM/blob/master/tools/testcontroller2qtdmm.py)
of QtDMM's sources makes descriptions of them:

```
testcontroller2qtdmm.py -o scpi-devices "Siglent SDL10xxXxx.txt"
```

`--list` writes nothing and only says what is possible. The files are drafts:
the script guesses nothing, so it lists what it left out (setup pages, scripts,
commands sent when connecting other than those for the trigger) and makes no file for a model whose values
are not clear. A multimeter whose file has a script for the function needs
`--function "CONF?"` or `"FUNC?"`. Device files belong to their authors; look
after the licence before you pass a converted one on.

A power supply becomes a `supply` where the file says plainly how it is set,
read back and switched. The limits come from the setup page's field for the
same command; where there is none, add `uMax` and `iMax` from the data sheet,
QtDMM only measures until then. All others are read, not set, and the report
says why. Compare limits and commands with the manual before you connect
anything to the supply.

A file with a mistake is left out; the log says which file and which field.
A device whose file is missing is not connected and says so; it works again
once the file is back and QtDMM is started again.

### Siglent SDG function generators

The SDG1000X, SDG1000X Plus, SDG2000X and SDG6000X, over USB or the network:
shape, frequency, amplitude, offset, duty cycle of the pulse, symmetry of the
ramp and the output of both channels are on the front panel, and every
setting is read back. Connecting sets nothing.

The amplitude counts for the **load** set on the generator (in its output
settings, or `C1:OUTP LOAD,HZ` in the [SCPI terminal](#scpi-terminal)).
With *50 Ω* chosen and nothing of 50 Ω connected, twice the voltage is there.
QtDMM reads the load and allows up to 20 Vpp at high-Z and 10 Vpp at 50 Ω,
less at high frequencies, as the data sheets have it.

Made from Siglent's programming guide and data sheets; no generator has been
tried yet (the `*` behind the models).

### OWON SPM series (power supply with multimeter)

The SPM3051, SPM6053, SPM3103 and SPM6103 are a one-channel power supply
and a 4½-digit multimeter in one box. Their USB port at the back is a
serial port (`/dev/ttyACM0`, `COM5`) that QtDMM asks for the readings
(SCPI), at 115200 baud. Choose *OWON SPM6103* (or your model) and that
port; the keys on the device stay usable.

The device has four values: the output's voltage (the main value), current
and power, and the multimeter's reading. A protection that tripped (OVP,
OCP, over-temperature) shows in the status line. Its front panel in QtDMM
sets the voltage, the current limit, OVP/OCP and the output.

Made from OWON's programming manual; the SPM6103 has been tried on a device,
the other models not yet (the `*` in the model list).

### SCPI bench supplies (Rigol DP, Keysight, Agilent, HP, R&S)

Rigol DP711/712 and DP821A/831A/832(A), Keysight E36311A/12A/13A and Rohde &
Schwarz HMC804x, NGE102B/103B and HMP2020-4040 connect over USB as
[USB-TMC instruments](#usb-tmc-instruments): choose the model and the
`USBTMC` port. Every output channel gives voltage, current and power as
values (12 on the HMP4040). Their front panel in QtDMM shows all channels
and sets each one's voltage and current limit, its output (ON asks first,
or ARM), the OVP threshold (Rigol also OCP) and shows CV/CC on a Rigol;
every setting is read back from the supply. E-Stop and Ctrl+Pause switch
their outputs off too. QtDMM sends no remote command, the keys on the
supply stay usable.

With one channel, over USB or the network: Agilent N5763A and N5767A. Also
HP 6611C to 6614C, 6631B to 6634B, 66312A and 66332A; these have GPIB and
need an adapter that passes SCPI on over the network.

Made from libsigrok's scpi-pps profiles; no supply has been tried yet (the
`*` in the model list).

### Electronic loads (Siglent SDL1000X, Rigol DL3000)

Siglent SDL1020X and SDL1030X, also the -E models, and Rigol DL3021 and
DL3031, also the A models, connect over USB as
[USB-TMC instruments](#usb-tmc-instruments) or over the network (an option on
the Rigols without the A). Voltage, current and power are their values. The
front panel in QtDMM chooses the mode, sets its current, voltage, resistance
or power and switches the input (IN asks first, or ARM; so does another mode
while the input is on). Every setting is read back from the load, and what is
changed on the load shows in QtDMM. E-Stop and Ctrl+Pause switch the input
off too.

QtDMM leaves the ranges as chosen on the load. With another mode chosen there
(LED, a list, a battery test) the display shows the load's name for it (LED,
LIST, BATT) in place of CC CV CR CP, and no setpoint, until a mode is chosen
in QtDMM.

- **Siglent:** CC and CV are set; CR and CP are only shown, as Siglent's
  programming guide does not say how far power and resistance go. A
  [device description](#your-own-scpi-instrument) with the ratings of your
  load sets them as well.
- **Rigol:** all four modes are set. A value outside the range chosen on the
  load is refused, with the reason as ERR. When the load switches its input
  off by itself, the display says why in place of ERR: over voltage (OVP),
  current (OCP), power (OPP) or temperature (OTP); IN asks again with it.

Made from the programming guides; no load has been tried yet (the `*` in the
model list).

### Relay cards (Devantech ETH and WIFI)

Devantech's network relay cards - ETH002, ETH008, ETH484, ETH8020, ETH1610
and the WIFI ones - have the front of the [simulated relay
card](calculated-values.md#simulated-relay-card): a tile per relay, a click
switches it. *Add device → Network*, the connection *TCP (a relay card's own
protocol)*, the card's address and port 17494 (the card's default), then the
model.

- **Relays:** named as the card numbers them (R1 ... R8; the ETH484 has
  R1-R4 and the outputs R9-R16). A relay counts as switched when the card
  gives it back; one switched on the card's web page shows a moment later.
  The names, the relays exempted from *All off* and those not asked for are
  stored with the device in *My devices*; the right click on a tile sets
  them, *Show all relays* brings hidden ones back.
- **Values:** each relay 1 or 0, then the digital inputs (1/0) and the
  analog inputs as the card's raw counts (the full scale differs by model).
  At most 16 values: on the ETH8020 and ETH1610 the relays first.
- **Before on:** a question, or ARM. **All off** leaves exempted relays
  alone, the emergency off switches every relay off: with one command, or
  relay after relay while a hidden one is on.
- **Password:** with a TCP/IP password set on the card, enter it in the
  device's settings (*Relay card → Password*); QtDMM logs in with it. It is
  not the password of the card's web page. Without it, or with a wrong one,
  the card refuses every relay and the tile says why. It is stored as plain
  text with the device on this computer and does not go into a bench file.

Made from Devantech's documentation and libsigrok; no card has been tried
yet (the `*`).

### USB relay cards (dcttech)

The small USB relay cards with 1, 2, 4 or 8 relays that call themselves
*USBRelay1* ... *USBRelay8* (maker *www.dcttech.com*, USB `16c0:05df`, sold
under many names) have the same front. *Add device → Cable* lists them with
their serial number and chooses the model. They need no driver; on Linux the
udev rule of QtDMM's packages, or the line *Add device* shows, lets you open
them.

- **Relays:** a relay counts as switched when the card gives it back. The
  card is read four times a second.
- **Serial number:** QtDMM finds the card by it when it is plugged into
  another USB port. Another card is never switched in its place: with a
  different number, or with two cards of the same number, connecting says so.
- **Before on, All off, E-Stop, names:** as with the [network
  cards](#relay-cards-devantech-eth-and-wifi).

Other devices with the same USB numbers are left alone. Made from libsigrok;
no card has been tried yet (the `*`).

### USB relay modules (LC Tech LCUS)

The LCUS-1, -2, -4 and -8 and their many clones show up as a USB serial port
with a CH340 chip: *Add device → Cable*, their port, then the model by hand.
They have the front of the other cards; a relay counts as switched when the
module says so, and one after the other is asked all the time.

If the status line says *Timeout*, the module may be one of the older ones
that switch but do not answer; QtDMM does not support those.

Made from TestController's description; no module has been tried yet (the
`*`).

### Modbus relay modules (Ebyte, Eletechsup)

The Ebyte **ME31** modules with relays (ME31-XXAX0060, -XAAX0440, -AXAX4040,
-AAAX2240, -AAAX4220) and the **MA01** (RS-485) and **MA02** (RS-232) ones
have the front of the other relay cards, and so have the Eletechsup
**10IOA01**, **10IOA02**, **10IOA04** and **10IOA08** (RS-485, as many inputs as
relays). Their digital inputs are values too, 1 or 0; their analog inputs are
not read.

- **On a cable:** *Add device → Cable*, the port of the RS-485 or RS-232
  adapter, then the model by hand; 9600 baud, as they are sold.
- **On the network** (ME31 with an Ethernet socket): *Connection → Modbus TCP
  (gateway)*, port 502. The module is sold as a client with the address
  192.168.3.7: set it to *Server* first, on its display or with Ebyte's
  software. With its *protocol switching* off, take the plain *TCP*
  connection instead.
- **Modbus address:** *Relay card → Modbus address* in the device's settings.
  An ME31 or 10IOA is sold with 1, an MA01 or MA02 with 32 (its switches plus one).
  With a wrong address the module does not answer and the status line says
  *Timeout*.
- **Another model than chosen:** the module says which it is; choose that one
  in the device's settings. Until then the front has only the chosen model's
  relays; the emergency off switches all of the module's off.
- A module can be set to switch its outputs by its own inputs. The front shows
  that, but QtDMM cannot keep such a relay off.
- **10IOA:** the module takes all its relays in one command. QtDMM reads them
  right before, so one switched by something else stays as it is; only if
  that happens in the same moment, it is put back.

One device per port: QtDMM does not share an RS-485 line between several
modules. Made from TestController's descriptions; no module has been tried
yet (the `*`).

### USB relay modules (ICStation)

The ICSE013A (2 relays), ICSE012A (4) and ICSE014A (8) are serial devices:
*Add device → Cable*, their port, then the model by hand. **They never say how
their relays are**, which makes them different from the other cards:

- **NO ACK** in the status row: a tile shows what QtDMM sent, not whether the
  relay switched. A module that is not ready or not there looks the same.
- **After connecting** every tile shows `? --`, and QtDMM sends nothing.
- **The first relay switched on** asks whether the module was *just plugged in*
  or is *already running*; it has to be started once after power-on, and
  QtDMM cannot find out. Not sure: *Already running*. If nothing clicks then, plug the
  module in anew, connect again and choose *Just plugged in* - on a module
  that runs already this switches relays on for a moment.
- **The first command sets all relays:** the others go off, whatever they
  were, also those exempted from *All off*.
- **Alarms, scripts and SCPI** cannot switch a relay on before that question was
  answered on the front; off always goes. After the emergency off the status
  line says *Off sent, not confirmed*.

For a load that must not switch by mistake take a card that answers. Made
from libsigrok; no module has been tried yet (the `*`).

## Connecting

Click **Connect** (F3) in the toolbar. QtDMM connects on its own at
start-up once a meter has been chosen in the settings; a fresh start
waits for you to configure one. The status line at the bottom shows what is
happening:

- *Connecting …* — the port is open, waiting for the first frame.
- *connected (USB)* — readings arrive; the display and the recorder are
  live. The way (USB, serial port, Bluetooth, network) is in the status
  line, the port in its tooltip. Without a device the status line is empty.
- *Timeout on device …* — the port is open but nothing has arrived for three
  seconds. Check that the meter is switched on, that its RS-232 output is
  enabled (many meters have a button or menu entry for it), and DTR/RTS. With
  a USB-HID cable the message says whether the cable answers while the meter
  stays silent.
- *Lost connection to … Retrying every 5 s.* — the port went away: cable
  unplugged, bridge or sigrok-cli gone, connection refused. QtDMM keeps
  trying as long as **Connect** is pressed and picks up again as soon as the
  device is back; the recording continues where it was.
- *No permission to access …* — see [Troubleshooting](troubleshooting.md).

Clicking **Connect** again disconnects and frees the port for other programs.

## The display

The LCD-style display mirrors the meter: value, unit, the annunciators -
AUTO at the left (lit while the meter ranges by itself, off in a manual
range), AC, DC, diode, continuity and HOLD (an H in a square) at the right;
for AC+DC a "+" lights between AC and DC. Unlit ones stay faintly visible,
like on the meter itself. Only those a meter of its kind has are there: a
thermometer has HOLD, MAX and MIN, a luxmeter or sound level meter AUTO as
well, an anemometer or air quality meter AVG as well, a Victron device none;
one a reading lights shows anyway. After them, at the left, a battery
when the meter tells its battery: one bar low, two half full, three full. A
meter that only reports a low battery shows it with one bar, and nothing
otherwise; one that tells nothing never shows it. Then the bar graph (multimeters and clamp
meters only; the others leave its room empty) and, below the value, the minimum
and maximum since the last **Reset** (F4), each as the meter showed it
("MIN 221.18 mV" stays so when the meter has moved on to V). A range change
(mV to V, kΩ to MΩ) keeps them; they start afresh when the meter switches to
another function (V DC to Ω, DC to AC, °C to °F). An overload changes
nothing.

The display is a window like the [needle meter](analog-meter.md), one for
each device connected (its front panel); digits and lettering scale with
it. The device's name stands on the frame above the display, like the model
name on an instrument. Until the device sends a value, the display says why
instead of showing digits: *Connecting ...*, *No data*,
*No connection* or *Not connected*; the sidebar shows the same in short
next to the device, with a grey dot. **LCD** in the toolbar or the menu
(Ctrl+1) hides and shows all of them. Bar graph and min/max (off by default) are set on the
*Appearance* settings page, in the group *Digital display (LCD)*.

**LCD colours** on the *Appearance* settings page, for all displays:
*Classic* (the yellow-green of most meters), *Backlight blue* (light
segments on blue, the default), *Amber*, *High contrast* (black on white) or
*Custom*, the tint set below it (*Custom face*). The same colours under **Colour scheme** in a
display's right-click menu are that display's own, until *Default* or until its device is closed; the bench keeps them. Colours
changed in the settings reach every display without colours of its own.

**PASS/FAIL test** and **Limits...** in the same menu judge each reading
against limits; see [PASS/FAIL limit test](limit-test.md).

For a meter with more than one value (a second display, the CO2,
temperature and humidity of the TFA AirCO2ntrol, or the four values of a
Metex M-3850D) the sidebar chooses the value shown big and the two at most
on the small line (**LCD** in the menu of a value, see
[The meter's values](my-devices.md#the-meters-values), or **Values...** in the
front panel's context menu); until then the small
line has the first values after the big one. A meter set up by
hand gets as many values as it sends. The min/max memory follows it too. It only changes the display:
the graph's recording, its triggers and the export stay with the main value
(value 1). It is kept with the window layout; a meter without that value
shows its main value.

For meters whose keys QtDMM knows (the UNI-T UT60BT, UT61B+/D+/E+ and
UT161), a row of the meter's keys sits under the display: SELECT (yellow),
RANGE and AUTO, REL, LIGHT and HOLD (blue, on the right as on the meter);
the UT61B+/D+/E+ and UT161 also
have Hz/%, MIN/MAX and PEAK. A click presses the key on the meter. HOLD, AUTO, REL, MIN/MAX and PEAK
light up as the meter reports them. As on the meter, MIN/MAX and PEAK are
left by holding the key down (about a second). Over Bluetooth the keys
work once the link is up, about five seconds after connecting (see
[Bluetooth](bluetooth.md)); before that the status bar says the key did
not reach the meter. Tried on the UT60BT; the UT61B+/D+/E+ and UT161 use
the same commands.

The UT171A/B/C have HOLD, RANGE, AUTO, REL, MIN/MAX, PEAK and Hz/%, as
UNI-T's software sends them; RANGE and REL work once a reading came. Not
tried on a meter yet.

The UNI-T iENV meters (UT333BT, UT353BT, UT363BT, UT383BT) have HOLD, MAX
and MIN (the UT363BT AVG instead of MIN), as UNI-T's app offers them. The
UT363BT and UT383BT have UNIT for the next unit of the main value (m/s,
km/h, ft/min, knots, mph; lx/fc), the UT333BT °C/°F, the UT353BT
FAST/SLOW. UNIT and °C/°F work once the first reading has told the unit.
The display shows MAX, MIN and AVG as the meter reports them. The keys are
tried on the UT333BT and the UT363BT.

The ZOTEK meters (ZOYI, BSIDE, ANENG) have the keys of ZOTEK's app, each
choosing its function: on the ZT-5B and ZT-5BQ AUTO, CAP, Diode, NCV, Hz,
°C/°F, HOLD and ZERO (in capacitance), on the ZT-300AB MIN/MAX, on the
ZT-5566SE MIN/MAX and HOLD ([Bluetooth](bluetooth.md)). The OWON meters
have the keys of OWON's app: SELECT, RANGE, Hz/%, REL, MIN/MAX, LIGHT and
HOLD, as each model has them; the CM2100B SELECT, ZERO, LIGHT and HOLD
([Bluetooth](bluetooth.md#owon)).

The bench multimeters read over SCPI (OWON XDM, HP 34401A, Agilent, Keysight
and Siglent, *Generic SCPI multimeter*) have a key for each function: DCV,
ACV, DCA, ACA, Ω, CONT, Diode, CAP, Hz and TEMP (the 34401A no CAP and no
TEMP). The key of the function the meter measures lights, so it changes with
the next reading, not with the click. For current the leads have to be in
the current sockets. Not tried on a meter yet. [Another QtDMM as a
device](scpi-server.md#another-qtdmm-as-a-device) has the keys of its meter.

The small handle at the panel's lower edge, or **Hide controls** in its
right-click menu, folds the row away; the handle brings it back. A device
whose only key is the one of its [SCPI terminal](#scpi-terminal) starts with the
row folded.

## Window layout

The main window has eight window types: the digital display, the needle meter,
the graph, the [readings table](readings-table.md), the
[Poincaré plot](poincare-plot.md), the [XY diagram](xy-diagram.md), the
[histogram](histogram.md) and the [heatmap](heatmap.md). The toolbar buttons
(or Ctrl+1 … Ctrl+5 for the first five) show and hide them, all of a kind at once; the arrow beside one
lists the windows of that kind to tick, the front panels by device, and
*New...* opens another needle meter, Poincaré plot, XY diagram, histogram,
heatmap or graph. Recording, Live, Clear, Export, Import
and Print are in the graph's right-click menu, with their keys; Record also
in the menu, as it records the whole bench. A fresh QtDMM starts as a
compact instrument with display and meter only; starting a recording shows
the graph.

The first start opens the main window at 800×600 (at most 84 % of the
screen); the views fill it. When you switch on
the graph or the table for the first time, the window grows to make room -
down for the graph, to the right for the table - up to most of the screen;
it never shrinks by itself. Once you have sized or snapped the window
yourself, it keeps your size. A view switched on while the window is
maximized gets its room when the window comes back to its size. Showing or
hiding the sidebar (**Devices**, F9) widens or narrows the window by its
width, so the views keep their arrangement; maximized, they share the room. The window title names the configured meter; in the sidebar its dot in
[My devices](my-devices.md) blinks green while readings come in and turns
grey when none has come for three seconds.

**Arrange** in the toolbar (in the menu while the toolbar is hidden) chooses how the windows are
placed:

- **Displays on top** (the default): display and meter share a strip at the
  top, the graph takes the space below and the readings table a column on
  the right. Everything follows the size of the main window.
  Where the table and the graph do not fit beside each other, the table
  stands below the graph and the area scrolls.
  Displays that do not fit beside each other get a second line. A supply,
  generator or load keeps the height it needs to be read with its controls,
  as long as the displays together leave the graph 40 % of the height. In a
  lower window it folds its controls away; unfold them with the handle and
  they stay, the area scrolls instead.
- **Displays on the left**: the same with display and meter in a column on
  the left.
- **Fixed**: keeps the layout as it is. From *Displays on top* or *on the
  left* it takes that layout over; from *Free* the windows snap into a grid
  made from where they are (it shows for a moment first). A window shown
  later gets a place at the bottom edge, a hidden one leaves its space to its
  neighbours.
- **Free**: place and size the windows yourself; QtDMM remembers where they
  are.

In the arranged modes the gaps between the windows are dividers: drag one to
share the space differently (the mouse pointer changes on them; they can
also be taken a few pixels inside a window's edge). Drag a window with
Ctrl held - or at its title bar - onto another one and the two swap places;
dropped elsewhere it goes back. A layout changed like this is remembered.
In *Displays on top* and *on the left* it lasts until a window is shown or
hidden; then the windows are placed by the rule again.

A **bench** keeps a measuring set-up in a file (`*.qtdmm-workspace`): the
devices connected with their front panels, which windows are shown with
which values, the arrangement with its dividers, the title bars, the
toolbar, the design and the size of the main window - for instance one
set-up for the bench and one for the battery in the van. Its commands are
in the context menu of the node **Bench** in the sidebar and at the arrow
of the project button:

- **Save bench** (Ctrl+S) writes into the file of the bench in use, without
  a question, with a new picture of the windows. A bench not saved yet
  asks for its name and description only, one dialog: it goes into the
  project's benches under its name (a name taken there gets a number).
- **Save bench as...** asks for a name and a description, shows the
  picture of the windows that goes into the file, then for the file.
- **New empty bench** switches the outputs of supplies and generators off,
  closes every device and starts the windows anew, as **Bench (new)**; an
  open project stays open. *Save bench* then asks for its name.
- **Load bench...** and **Recent benches** load one.
- **Move bench to project** (once there is a second project), see
  [Project](project-basket.md).

A star after the bench's name (**Bench · Lab 1 \***) says the set-up
differs from its file: a device added or removed, a window shown or
hidden, other values in a window, the arrangement, design, title bars or
toolbar, a device's settings - a supply's channels and limits, say. What is
turned while it runs is no change: the setpoints of a supply or a
generator, its outputs on or off, an integral's HOLD. Saving or loading
takes the star away.

Before a changed bench goes - another one loaded, a new empty one, the
project closed or another one opened, QtDMM quit - one question asks:
**Save** (the bench; one not saved yet asks for its name), **Discard** or
**Cancel**, which leaves everything as it is. Recordings not saved that
would be lost are named in the same question; *Save and export...* then
saves the bench and exports them. A bench never loaded or saved - built
by hand, or QtDMM's own set-up from the last start - is asked about as
soon as it has a device; *Save* then asks for its name (into the project
when one is open). Without a device it goes without a question.

Loading a bench connects its devices; devices connected now that it
does not have are closed (with
the question above when one has a recording not saved). The file keeps a copy of
each device's entry in My devices, with its alarms and PASS/FAIL test: an
entry that is there wins (a port changed since), one that is missing - on
another computer, or deleted - is added back from the copy. Its alarms
come back without their programs (a file may come from anyone): set them
again under *Alarms...* if you want them. A Victron device's key is not
written to the file; enter it again in the device's settings. Saved benches of
QtDMM 26.2 to 26.4 before this (layout only) are still read; their
window's device is connected first.

**Save the bench** (settings, General, on by default): at exit the
bench is saved as it stands, a named one into its file, and the next
start opens it so. The bench never saved is kept without a question.
Switched off, a changed named bench asks at exit, and QtDMM starts with
the layout it had when the option was switched off, or with the bench
loaded last.

**Recent benches** lists the benches loaded or saved
last by their names, favourites first, then newest first; the tooltip shows
the description, the picture and the file. **Clear list** empties it but for
the favourites. The node **Recent benches** at
the top of the sidebar shows the same benches, shown once one was saved:
favourites first, then by name, so they keep their places; the bench in
use is bold, its name also stands after **Bench**. A double click or Enter loads one, its context menu also opens its folder or takes
it off the list; its star makes it a favourite (see [My devices](my-devices.md)). A file that is gone is grey. The list is shared by all
QtDMM windows; how many it shows is set under **Preferences** >
**Appearance** > **Recent benches** (10, *none* hides it).

**Hide title bars** (F10) takes the title bars away so the windows sit
flush next to each other - the default for the arranged modes. Right-click
a window for its menu: **Hide view** comes first, in the graph and the
readings table too; in *Free* mode Ctrl+drag moves a window without title
bar. Window
layouts of versions before 26.1 are not taken over.

**Hide toolbar** (Ctrl+M) in the menu takes the toolbar away for more room;
the same key brings it back, and so does the small arrow at the right end of
the status line, which is always there. A note says so when
the toolbar goes (*Do not show this again* switches it off). The menu then
opens with F7 at the top right of the window, and the other keys keep working.

**Design** in the menu, or on the *Appearance* settings page, sets the colours
of the window: *System* (the look of your desktop), *Light* (polished
aluminium), *Dark*, or *Light Metal* and *Dark Metal* (the default), the two
with the instruments on brushed metal. The readings table
and a graph in the colours *Neutral* follow; the LCD colours, the graph's
colours and the style of the needle meter are chosen separately.

**Settings → Appearance → Symbols** chooses the toolbar and menu symbols:
*Coloured* (KDE's Oxygen icons, the default), *Plain* (KDE's monochrome Breeze
icons, light or dark to match the window) or, on Linux and BSD where the
desktop has an icon theme, *System + plain* or *System + coloured* - your
desktop's symbols, with the plain or the coloured set for QtDMM's own
symbols and anything the theme lacks. Choose the one that matches your
theme: *coloured* for Oxygen, Papirus or Humanity, *plain* for Breeze or
Adwaita. Settings from before the two entries take the one that suits the
desktop's theme. The list of a project shows folders and files with the
symbols of the set chosen too. **Symbols
with text** below it puts the names under the toolbar buttons. The toolbars
cannot be moved; Ctrl+M hides and shows them.
