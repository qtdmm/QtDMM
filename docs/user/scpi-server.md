# SCPI server: the meter as a network instrument

Bench multimeters have a LAN port and answer SCPI queries - `*IDN?`,
`READ?` - from any program that can open a TCP socket. QtDMM can do the
same for the meter it reads: switch on the **SCPI server** under
**Settings → SCPI server** and a consumer multimeter on a USB cable, a
Victron device over Bluetooth or the simulated meter becomes an instrument
that [lxi-tools](https://github.com/lxi-tools/lxi-tools), LabVIEW,
a Python script or a second QtDMM can query - over a plain TCP socket,
over **HiSLIP**, the LAN protocol of VISA (NI-VISA, LabVIEW, Keysight IO
Libraries, PyVISA), or over **VXI-11**, its older one (lxi-tools, older
VISA).

The server mostly reports: it never changes what a meter measures. Power
supplies are the exception: with *Remote control may switch outputs* on,
a script sets their voltages and switches their outputs (see
[Power supplies](#power-supplies)).

## Switching it on

| Setting | Meaning |
|---|---|
| Enable the SCPI server | off by default |
| Port | 5025 is the usual raw-socket SCPI port. When it is taken - a second QtDMM, say - the next free one is used; the sidebar shows the actual port |
| Listen on | *This computer only* binds to `localhost`; *All network interfaces* opens the port to the network |
| Also HiSLIP | the same commands for VISA on a second port, off by default; see *VISA (HiSLIP)* below |
| HiSLIP port | 4880 is the port VISA tries when the address names none; taken, the next free one is used |
| Also VXI-11 | the same commands over VXI-11, off by default; needs port 111, see *VXI-11* below |
| Portmapper | for VXI-11: *Automatic* (the system's rpcbind when it runs, else an own one), *System rpcbind* or *Own, on port 111* |
| Announce by mDNS | with the port open to the network, QtDMM registers as `_scpi-raw._tcp` (and `_hislip._tcp`, `_vxi-11._tcp`) so that `lxi discover -m` and every DNS-SD browser list it as "QtDMM *host*" (or "QtDMM *instance*" with `--config-id`) |

The sidebar (F9) lists them under **Services**: *SCPI*, *HiSLIP* and
*VXI-11* with their port (for VXI-11 the portmapper's, 111), or *off*. The dot is dark green while the service waits for a
client and turns bright green while one is connected, the tooltip has the
address and the number of clients. *failed* with a red dot means switched
on but not running, usually because all ten ports from the one set here
are taken; the tooltip and the status line of these settings say why. A
double click opens these settings; the context menu also copies the
address (`localhost:5025`, `TCPIP::localhost::hislip0::INSTR`,
`TCPIP::localhost::INSTR`).
There is **no authentication**: whoever can reach the port can read the
meter, start the recorder, set the limit test, connect or disconnect - and
fetch a picture of the QtDMM window (`HCOPy:SDUMp:DATA?`), which shows the
readings, the window title and whatever the readings table holds, the
newest photo of the project, what scripts printed and the link of the web
view. Keep *This computer
only* unless the network is yours; from elsewhere use an SSH tunnel
(`ssh -L 5025:localhost:5025 bench`).

## Talking to it

```
$ lxi scpi -a bench.local -p 5025 -r "*IDN?"
QtDMM,Uni-Trend UT61E,0,2026.9.22
$ lxi scpi -a bench.local -p 5025 -r "READ?;UNIT?;CONF?"
+1.234500E+00;"V";"VOLT:DC AUTO"
$ printf 'READ?\n' | nc bench.local 5025
```

```python
import socket
s = socket.create_connection(("bench.local", 5025))
s.sendall(b"READ?\n")
print(float(s.recv(64)))      # 1.2345
```

One program message per line; several commands go on one line separated
by `;` and their answers come back the same way. As in IEEE 488.2, a
command after `;` continues at the level of the one before
(`SYST:ERR?;VERS?`); start it with `:` to begin at the top again
(`QTDMM:REC?;:CALC:AVER:MIN?`). Mnemonics take the long or the short form
(`MEASure?`, `MEAS?`), case does not matter.

| Command | Answer |
|---|---|
| `*IDN?` | `QtDMM,QtDMM,0,<version>`; the devices: `INSTrument:CATalog?` |
| `READ?` `FETCh?` `MEASure?` `MEASure:VOLTage:DC?` `[SENSe:]DATA?` `VALue1?` | the reading in SI base units as `+1.234500E+00`; `9.9E+37` for overload, `9.91E+37` (not a number) when nothing arrived in the last 5 s, or the meter shows no number (`----`, a fault word such as `FUSE`). A device of several values (a supply, a load: U, I, P) answers `MEASure:VOLTage?`, `MEASure:CURRent?` and `MEASure:POWer?` with the first of that quantity, `READ?` and `MEASure?` with its first value |
| `READ? (@2)` `FETCh? (@1:3)` `READ? (@1,3)` | the meter's other values as channels, 1 the main value: one (`(@2)`), a list or a range; several answer in the list's order, separated by commas: `+8.0E+02,+2.25E+01,+4.5E+01`. The channels are the values on the meter's Device page; a channel it has not gives error -222, a broken list -104 |
| `READ2?` `FETCh2?` `VALue2?` | short for `(@2)` (Victron, Fluke 45), same rules; `READ3?` ... alike |
| `UNIT?` `UNIT2?` `UNIT? (@1:3)` | the base unit, `"V"` |
| `CONFigure?` `CONFigure2?` `CONFigure? (@2)` | function and range, `"VOLT:DC AUTO"` - functions `VOLT:DC`, `VOLT:AC`, `CURR:DC`, `CURR:AC`, `RES`, `CONT`, `CAP`, `FREQ`, `TEMP`, `DIOD`, `PER`, `POW` |
| `STATus:QUEStionable?` | bit 0 overload, bit 1 hold, bit 2 meter not connected (also while QtDMM reconnects it), bit 3 no current reading, bit 11 the [PASS/FAIL test](limit-test.md)'s FAIL LO, bit 12 its FAIL HI (as Keysight's) |
| `STATus:OPERation?` | 16 while the recorder runs, plus 512 while an alarm is raised (acknowledged or not) |
| `INITiate` / `ABORt` | starts / stops the recorder; while it records, or over a recording shown and not saved yet, `INITiate` is ignored with error -213 *Init ignored*. On any meter they start and stop the recording of all meters of this QtDMM, as *Record* does (in the window with its questions) |
| `INPut ON|OFF`, `INPut?` | connects / disconnects the meter, asks whether it is; the connection starts after the command, so `INPut ON;INPut?` still answers 0 |
| `HCOPy:SDUMp:DATA?` | a screenshot of the QtDMM window as PNG (IEEE 488.2 block), like a bench instrument's screen dump; `HCOPy:SDUMp:DATA:FORMat PNG\|BMP\|JPG` chooses the format |
| `SYSTem:ERRor?` `SYSTem:ERRor:COUNt?` | the error queue: `0,"No error"`, `-113,"Undefined header"`, `-230,"Data corrupt or stale"`, ... |
| `CALCulate:AVERage:MINimum?` `…:MAXimum?` `…:AVERage?` `…:COUNt?` | the min/max memory as the display shows it, of its primary value (the main value at first): minimum, maximum, mean and number of readings since the last reset (overloads and held readings not counted); `9.91E+37` while it is empty |
| `CALCulate:AVERage:MAXimum? (@2)` `CALCulate2:AVERage:MAXimum?` `…? (@1:3)` | the same for a value of the meter (channels as for `READ?`), its own memory whatever the display shows; several answer separated by commas |
| `CALCulate:AVERage:CLEar` | resets min/max, like F4: the display's and those of all values |
| `CALCulate:AVERage:CLEar (@2)` `CALCulate2:AVERage:CLEar` | resets the memory of that value alone |
| `CALCulate:LIMit[:STATe] ON\|OFF`, `CALCulate:LIMit[:STATe]?` | the [PASS/FAIL test](limit-test.md) on or off, as the display's menu (34465A); `CALCulate:FUNCtion LIMit` with `CALCulate:STATe ON\|OFF` does the same (34410A), `CALCulate:FUNCtion?` answers `LIM` |
| `CALCulate:LIMit:LOWer[:DATA] <value>\|MIN\|MAX\|DEF`, `…:UPPer[:DATA] …`, and `…?` | the limits in SI base units (MIN/MAX ±1.0E+15, DEF 0). Setting one turns the test into *Lower and upper limit*, the other limit kept; the queries answer the limits as the test uses them, also for nominal ± tolerance |
| `CALCulate:LIMit:CLEar` | resets the PASS/FAIL count |
| `*RST` `*CLS` `*OPC?` `*TST?` `*ESR?` `*STB?` `SYSTem:VERSion?` | the usual IEEE 488.2 replies |
| `INSTrument:CATalog?`, `INSTrument:CATalog:FULL?` | the meters of this QtDMM by name, `"UT61E_BENCH"`, with `FULL` also by number: `"UT61E_BENCH",1`. The name is the one in *My devices* (else the instance's), in upper case, other characters than letters and digits as `_`; two of the same name: the later one `_2`. A name stays with its meter while it is open. `INSTrument:SELect` also takes the name as *My devices* shows it (`INST:SEL "UT61E bench"`) |
| `INSTrument[:SELect] <name>`, `INSTrument:NSELect <n>`, `INSTrument?`, `INSTrument:NSELect?` | chooses the meter the other commands go to, by name or number, as on a multi-channel bench instrument; the first meter at first. One choice for all clients: two clients that choose in turn reach each other's meter, so send `INST SIM_B;MEAS?` in one line. When the meter chosen is closed, or a choice fails (an unknown name: -224), none is chosen - a command after it on the line goes nowhere, not to the meter chosen before: queries answer as without a meter (`9.91E+37`, `INST?` `""`), other commands error -241, until `INSTrument` chooses again or the first meter is connected after none |

### QtDMM's own commands

What a bench meter does not have - the graph, the alarms, the keys of a
Bluetooth meter, the other open devices - is under `QTDMM:`.

| Command | Answer |
|---|---|
| `QTDMM:RECord?` | what the graph does - `LIVE`, `REC` (recording), `VIEW` (a recording that ended, a file) or `IDLE` (nothing yet) - with the seconds it spans, the number of readings and the unit: `REC,42.250,170,"V"` |
| `QTDMM:RECord:DATA? [<n>\|MAX][,(@list)]` | the last n readings of the graph (100 without n, at most 10000) as CSV in an IEEE 488.2 block: a line `seconds,value`, then one line per reading, seconds since the start; `9.9E+37` for an overload, `nan` for a gap. A channel list picks the value (1 the main value, the default): `QTDMM:RECord:DATA? 500,(@2)`; with several the lines begin with the channel, `channel,seconds,value`, the last n of each, one channel after the other (each value has its own times) |
| `QTDMM:RECord:SAVE "<file>"[,RAW]` | writes the recording that ended to `<file>` in the folder *Documents/QtDMM* (made when missing), as the export does: on the grid of the sample time, or every reading with `RAW`; CSV without a suffix, `.xlsx`, `.ods` the QtDMM recording `.qtdmm-rec` (with the marks) the CSV for LabPlot `.labplot.csv` (numbers only) and the LabPlot project `.lml` (with a graph) by theirs. A file name only, no folder (error -257), and no file that exists already (-257); -221 while it records or with nothing recorded, -250 when it cannot be written or was cancelled at the window (quitting waits for it), -241 when the device was closed meanwhile. The next command of the same client runs when the file is there, a large recording takes seconds; QtDMM and the other clients go on. Its columns are named after the meter (`Sim A: value` ...); at the meter that led the recording the devices that recorded with it follow (`Sim B: value` ...). The recording counts as saved then, theirs too |
| `QTDMM:ALARm?` | the number of alarms raised (acknowledged ones too) |
| `QTDMM:ALARm:LIST?` | every alarm with its state: `"Over 5 V",RAIS,"Low",OFF` - `OFF`, `PEND` (the condition holds, not yet for its minimum duration), `RAIS`, `ACKN` |
| `QTDMM:ALARm:ACKnowledge` | acknowledges the alarms, as the banner's button |
| `QTDMM:ALARm:DEFine? ["name"]` | the alarms (or the one) as JSON, the keys of the saved alarms: `name`, `enabled`, `value`, `condition` (`below`, `above`, `outside`, `inside`, `overload`, `no-readings`), `a`, `b`, `seconds`, `hysteresis`, `message`, `color`, `banner`, `tint-display`, `repeat`, `repeat-count`, `popup`, `raise-window`, `recorder` (`none`, `start`, `stop`), `mark-graph`, `mark-table`, `output` (`none`, `on`, `off`), `output-device` (the device's source, `device:<id>`), `output-channel` (0-based, -1 all shown) |
| `QTDMM:ALARm:DEFine {json}` | adds the alarm, or replaces the one of the same name; a key left out takes its default. Sound, program and [scripts](alarms.md) are not set this way: an alarm keeps its own, a new one beeps. The output switching only changes for a client that may switch outputs, otherwise error -203. A quote inside a string is written `\u0022` |
| `QTDMM:ALARm:DELete "name"`, `QTDMM:ALARm:DELete:ALL` | deletes the alarm, or every alarm of the device |
| `QTDMM:LIMit:VERDict?` | the PASS/FAIL test's verdict on the last reading of its value: `PASS`, `HI`, `LO`, `NONE` (off, not connected, no number) |
| `QTDMM:LIMit:COUNt?` | the verdicts counted since the last reset: `<pass>,<high>,<low>` |
| `QTDMM:MARK "title"[,"text"]` | a note at the newest reading: in the graph with its title on the flag and the text on a click, and a mark in the readings table (`SCPI` without title) |
| `QTDMM:PHOTo:LAST?` | the newest photo of the setup in the open project (*Photo of the setup*, see [Project](project-basket.md#photos-of-the-setup)): its path and when it was taken, `"C:\Users\me\Documents\QtDMM\Ripple\photos\photo_2026-11-22_14-03-12.jpg","2026-11-22T14:03:12"`; `"",""` without one |
| `QTDMM:WEB:URL?` | the link of the [web view](web-view.md) with its secret, `"http://192.168.1.20:8088/3f9c…e1/"`; `""` while it is off |
| `QTDMM:PHOTo:DATA?` | that photo itself, the file as it is (JPEG, PNG ...), in an IEEE 488.2 block; error -230 without one |
| `QTDMM:NODE:RESet` | sets an integral (or another calculated value with a state) to 0; error -241 for a device |
| `QTDMM:KEY "hold"`, `QTDMM:KEY:CATalog?` | presses a key of the meter (UNI-T UT60BT, UT61B+/D+/E+, UT161, UT202BT, the iENV meters UT333BT, UT353BT, UT363BT, UT383BT, the ZOTEK and OWON Bluetooth meters), lists the keys it has: `"SELECT1","RANGE","AUTO","HOLD",...`; a meter without keys gives error -241, a key not sent (the meter not connected) -240 |
| `QTDMM:CHANnel:CATalog?` | the channels of `READ? (@n)`: number, what it measures and unit - `1,"carbon_dioxide","ppm",2,"temperature","C"`; empty strings before a channel's first reading |
| `QTDMM:FUNCtion:CATalog?` | the functions of a device with several in one case (the OWON SPM: a power supply and a multimeter): key, name and its channels, the main one first - `"psu","Power supply","1,2,3","dmm","Multimeter","4"`; empty for a device with one |
| `QTDMM:DEVice:CATalog?` | the entries of *My devices*: id, name, and 1 when this QtDMM has it open - `"ab12cd34","UT61E bench",1,"9f3e01aa","SmartShunt",0` |
| `QTDMM:DEVice:OPEN "<id>"`, `QTDMM:DEVice:CLOSe "<id>"` | connects an entry of *My devices* in this QtDMM, as *Connect* in the sidebar, or closes it again; `INSTrument` then reaches it. Error -224 for an unknown id, -221 for one connected already or for closing one whose recording is not saved, whose output is on (switch it off first: closed, nothing would switch it off when the client leaves) or whose output was switched off and has not confirmed it yet (`*OPC?` waits for that), -240 when it does not connect. It records with the others: its recording starts and stops with theirs, on the same time base and sample time, also when it is connected while they record. Save it with `QTDMM:RECord:SAVE`: the next start overwrites one not saved (the status bar says so) |

```
$ lxi scpi -a localhost -p 5025 -r "QTDMM:REC?;:CALC:AVER:MIN?;MAX?"
LIVE,61.500,246,"V";+1.318300E+00;+5.000000E+00
$ lxi scpi -a localhost -p 5025 'QTDMM:MARK "load on"'
```

The commands that change something - `INPut`, `INITiate`, `ABORt`,
`CALCulate:AVERage:CLEar`, `CALCulate:LIMit`, `QTDMM:ALARm:ACKnowledge`, `:DEFine`, `:DELete`, `QTDMM:MARK`,
`QTDMM:KEY`, `QTDMM:NODE:RESet`, `QTDMM:DEVice:OPEN`/`CLOSe`, `QTDMM:RECord:SAVE` - work for every client that reaches the port. With *This
computer only* that is a program on this computer; open the port to the
network only where everyone on it may do so.

## Power supplies

A power supply QtDMM operates - a real one (OWON SPM/SPE, Korad, SCPI
bench supplies) or a simulated one - takes the commands of a bench
supply. Choose it with `INSTrument:SELect`, then:

| Command | What it does |
|---|---|
| `[SOURce[n]:]VOLTage[:LEVel][:IMMediate][:AMPLitude] <V>\|MIN\|MAX` | sets the voltage of channel n (1 without n): `VOLT 5`, `SOUR2:VOLT 12` |
| `[SOURce[n]:]CURRent[...] <A>\|MIN\|MAX` | sets the current limit |
| `VOLTage?`, `CURRent?` | the setpoint as the device read it back (the one sent while it has not) |
| `OUTPut[n][:STATe] ON\|OFF`, `OUTPut[n]?` | switches the output, `1` / `0` as the device reports it |
| `*OPC?` | answers `1` once the setpoints of a device just connected are read (9 s at most) and every setpoint and output sent since the last `*OPC?` is confirmed by the device; when one failed or got no answer (after the device's confirm timeout) error -240 says which channel |
| `QTDMM:OUTPut:ALL:OFF` | the emergency off: every output of every open device, as *E-Stop* in the status line; the scripts QtDMM runs are stopped, but for the one that sends it; `*OPC?` after it waits until all have confirmed it, 2.5 s at most, then error -240 names each that has not |
| `QTDMM:REMote:HOLD ON\|OFF`, `QTDMM:REMote:HOLD?` | keeps what this connection switched on when it closes (off by default) |
| `QTDMM:REMote:TOKen "<token>"` | sent by a script QtDMM runs (the package does it, from `QTDMM_TOKEN`; without it the scripts' own connection takes no command): whether it may switch outputs is then decided per script, not by the setting below |

```
$ lxi scpi -a localhost -p 5025 'INST:SEL "SPM6103";:VOLT 3.3;CURR 0.1;:OUTP ON;*OPC?'
1
```

Within one line a command after `;` continues at the level of the one
before it (`INST:SEL ...;VOLT 3` would be `INST:VOLT`); a leading `:`
starts at the top again.

Setting and switching on need **Settings → SCPI server → Remote control
may switch outputs**, off by default; without it they are refused with
error -203. `OUTPut OFF` and `QTDMM:OUTPut:ALL:OFF` always work. A value
beyond the device's limit or the limit set for the channel in its
settings is refused (-222), not clamped. A channel hidden in the
settings, one set by a logic node or a device not connected takes no
command (-240). For a real supply the setting replaces the question the
front asks before an output goes on.

**Read before on:** a device just connected, or back after it did not
answer for a while, may have other setpoints than QtDMM knows - a supply
switched off and on starts with its own. QtDMM reads its output, voltage and
current (a load's mode and setpoint, a generator's shape, frequency,
amplitude and offset) first and refuses `OUTPut ON` until then (-240 *the
setpoints are not read yet*). `*OPC?` waits for it, 9 s in one line at most, so a script sends it
once before it switches on: `INST:SEL "SPM6103";*OPC?;:OUTP ON;*OPC?`. Several
outputs switched on behind it in the line are all waited for. The
Python package does so by itself. A device that does not tell its setpoints
is switched on only on its front in QtDMM. `OUTPut OFF` always works.

After **E-Stop** in the status line or **Ctrl+Pause** in QtDMM the clients are locked: the
same commands and `QTDMM:SCRipt:RUN` answer -203 until *Automatic control
locked* in the status line is clicked. `QTDMM:OUTPut:ALL:OFF` sent by a
client does not lock.

An output an **alarm** switched off (*Output switching*) stays off for the
clients and scripts: `OUTPut ON`, `INPut ON` and `ROUTe:CLOSe` answer -203
with the alarm's name until it was switched on in QtDMM.

**When a script goes:** the outputs a connection switched on go off again
when it closes or drops (raw socket, HiSLIP session, VXI-11 link) - a
script that crashes does not leave the bench on. An output switched off
meanwhile and on again by you or an alarm is not the script's any more and
stays on. Send
`QTDMM:REMote:HOLD ON` on the connection to keep them on (a long test
that runs on after the script, `QTDMM:REMote:HOLD?` asks). While
connections control outputs, the status bar says *Remote control: n
script(s)*, and when one went and switched something off, how many.

Lines sent after `*OPC?` on the same connection wait until it has
answered, the emergency off too (a few seconds at most); on a second
connection it works at once.

## Function generators

A function generator QtDMM operates - the Rigol DG, the Siglent SDG, the Juntek JDS6600,
one from a device description, the generator of the OWON SDS215S, or the simulated one -
takes the commands of a bench generator, under the same setting as a power supply:

| Command | What it does |
|---|---|
| `[SOURce[n]:]FUNCtion[:SHAPe] SINusoid\|SQUare\|RAMP\|PULSe\|"<name>"` | the shape; `<name>` one of the device's other shapes. `FUNCtion?` answers `SIN`, `SQU`, `RAMP`, `PULS` or the name in quotes |
| `[SOURce[n]:]FREQuency[:CW\|:FIXed] <Hz>\|MIN\|MAX` | the frequency: `FREQ 1000`, `FREQ 1 kHz`, `FREQ 2.5MHZ` |
| `[SOURce[n]:]VOLTage[:LEVel][:IMMediate][:AMPLitude] <Vpp>\|MIN\|MAX` | the amplitude, peak to peak |
| `[SOURce[n]:]VOLTage[:LEVel][:IMMediate]:OFFSet <V>\|MIN\|MAX` | the offset |
| `OUTPut[n][:STATe] ON\|OFF`, `OUTPut[n]?` | the output |

The queries answer what the device read back; `*OPC?` waits for it as
for a supply. The limits are those of the shape (a square goes less high
than a sine) and of the channel's settings; the offset leaves room for
the amplitude. Beyond them a value is refused (-222).

```
$ lxi scpi -a localhost -p 5025 'INST:SEL "DG812";:FUNC SIN;:FREQ 10 kHz;:VOLT 1;:OUTP ON;*OPC?'
1
```

## Electronic loads

An electronic load QtDMM operates - the simulated one, a Siglent SDL1000X,
a Rigol DL3000 or one from a device description - takes the commands of a bench load, under the
same setting as a power supply:

| Command | What it does |
|---|---|
| `[SOURce[n]:]FUNCtion CURRent\|VOLTage\|RESistance\|POWer` | the mode: CC, CV, CR or CP. `FUNCtion?` answers `CURR`, `VOLT`, `RES` or `POW`; -230 and no answer while the load is in a mode QtDMM does not know (LED) |
| `[SOURce[n]:]CURRent[:LEVel][:IMMediate] <A>\|MIN\|MAX` | the setpoint of CC: `CURR 2`, `CURR 2A`, `CURR 500mA` |
| `[SOURce[n]:]VOLTage[...] <V>\|MIN\|MAX` | the setpoint of CV |
| `[SOURce[n]:]RESistance[...] <Ω>\|MIN\|MAX` | the setpoint of CR: `RES 47`, `RES 47OHM`, `RES 4.7kOhm` (`MOHM` is mega) |
| `[SOURce[n]:]POWer[...] <W>\|MIN\|MAX` | the setpoint of CP |
| `SOURce[n]:INPut[:STATe] ON\|OFF`, `OUTPut[n] ON\|OFF` | the input; `SOURce:INPut?`, `OUTPut?` |

Each mode keeps its setpoint: setting another mode's changes nothing it
draws until that mode is chosen. A real load whose input is on changes
its mode only after the input is off (-221 otherwise); its front panel
asks instead. `INPut` alone, without `SOURce`, still
connects the meter. The queries answer what the device read back;
`*OPC?` waits for it; beyond the ratings a value is refused (-222). The
emergency off and a client that goes switch the input off as an output.

```
$ lxi scpi -a localhost -p 5025 'INST:SEL "Bench load";:FUNC CURR;:CURR 2;:SOUR:INP ON;*OPC?'
1
```

`Bench load` stands for the name your load has in *My devices*.

## Relays

A relay card takes the commands of a switch unit, under the same setting as a
power supply. Closed means the relay is on (its coil drawn):

| Command | What it does |
|---|---|
| `ROUTe:CLOSe (@<list>)` | switches relays on: `ROUT:CLOS (@1)`, `(@1,3)`, `(@1:4)` |
| `ROUTe:OPEN (@<list>)`, `ROUTe:OPEN:ALL` | switches them off; always allowed |
| `ROUTe:CLOSe? (@<list>)`, `ROUTe:OPEN? (@<list>)` | `1` or `0` for each, separated by commas |
| `OUTPut[n] ON\|OFF`, `OUTPut[n]?` | one relay, as an output |

`*OPC?` waits until the card gives back what was asked. The emergency off
(`QTDMM:OUTPut:ALL:OFF`) switches every relay off, also those exempted from
the card's *All off*.

## Results

A script that measures a characteristic (a diode's U/I curve, a
filter's response) sends its results back to QtDMM: they show in the
window **Results** as a table and an XY graph while the script runs.
The first column goes across, every other one is a curve: those in the
unit of the first curve on the left axis, the others (dB beside V) on the
right one. The script or the right click switches either axis to
logarithmic; **Data** there saves the table and the graph into the open
project, exports the table (CSV, Excel, OpenDocument) and clears it.

| Command | What it does |
|---|---|
| `QTDMM:RESult:COLumns "U[V],I[A]"` | starts a table with these columns; the unit in brackets is optional. `"U[V]","I[A]"` works as well. `COLumns?` answers them. The name and logarithmic axes of the last table go |
| `QTDMM:RESult:ROW <x>,<y>,...` | adds a row, one number per column (-109 too few, -108 too many, -104 not a number) |
| `QTDMM:RESult:CLEar` | empties the table, the columns stay |
| `QTDMM:RESult:NAME "<name>"`, `NAME?` | the table's name: the graph's title and the file's |
| `QTDMM:RESult:COUNt?` | the rows so far |
| `QTDMM:RESult:AXIS:X:LOG ON\|OFF`, `AXIS:Y:LOG`, `?` | the graph's X or Y axes logarithmic (after `COLumns`) |

There is one table; the window opens when a script starts it. A table
that goes - a new `COLumns`, `CLEar`, QtDMM closing - is kept in the
open project's folder for analysis as `<name>.csv` (a number added when
the name is taken).

```
$ lxi scpi -a localhost -p 5025 'QTDMM:RES:COL "U[V],I[A]";:QTDMM:RES:NAME "1N4148"'
$ lxi scpi -a localhost -p 5025 'QTDMM:RES:ROW 0.6,0.0012'
```

## Another QtDMM as a device

One QtDMM can read another one: add the device *QtDMM Remote instance*
with the address `TCPIP host:port` of the other QtDMM's SCPI server
(another profile on this computer, or a QtDMM next to the meter on a
Raspberry Pi). The search for devices finds the QtDMMs in the network that
announce themselves (*Announce by mDNS*) and leaves out its own.

It reads all values of the other QtDMM's meter, with their units and what
they measure. The keys of that meter, when it has some, are under the display
here too and press the key there; QtDMM changes nothing else. Every value comes once in a round
(`READ? (@1:n)`), the list of values now and then
(`QTDMM:CHANnel:CATalog?`): a value the other meter gets later comes
along by itself.

## VISA (HiSLIP)

VISA libraries address a LAN instrument by a resource string. With
**Also HiSLIP** switched on, QtDMM is

```
TCPIP::bench.local::hislip0::INSTR          (port 4880)
TCPIP::bench.local::hislip0,4881::INSTR     (another port: a second QtDMM)
```

The settings page shows the address for this computer. It works with
NI-VISA (LabVIEW, NI MAX: *Add network device*, *Manual entry*, HiSLIP),
the Keysight IO Libraries and [PyVISA-py](https://pyvisa.readthedocs.io/projects/pyvisa-py/) 0.6
or newer. Older PyVISA-py, as some distributions still package it (Ubuntu
24.04: 0.5.1), knows no HiSLIP and tries VXI-11 on port 111 instead:
"Connection refused". Install a current one with
`python3 -m venv ~/visa && ~/visa/bin/pip install pyvisa pyvisa-py`.
lxi-tools speaks VXI-11 and raw sockets only, not HiSLIP; `lxi discover`
finds QtDMM with `-m` (mDNS), without it only when VXI-11 is on (see
below).

```python
import pyvisa
dmm = pyvisa.ResourceManager("@py").open_resource("TCPIP::bench.local::hislip0::INSTR")
print(dmm.query("*IDN?"))
print(float(dmm.query("READ?")))
```

HiSLIP needs no extra rights and no other service. QtDMM speaks HiSLIP 1.0
in synchronized mode; it grants no locks (`viLock` fails), and a message
may be 1 MB at most. It serves 16 sessions at a time; a connection that has
not opened both channels of its session within 5 seconds is closed. The raw socket is a VISA resource too, with `\n` as
read termination:

```
TCPIP::bench.local::5025::SOCKET
```

The raw socket, HiSLIP and VXI-11 share one instrument state, but each
client has its own error queue: `SYST:ERR?` and `*STB?` give the errors of
the client asking, and a client's queue goes when it disconnects. Unknown headers answer nothing and leave `-113,"Undefined header"`
in the queue; a query that could not be answered is skipped in the `;`
list. The complete list of accepted forms, answers and error codes is the
[SCPI command reference](../dev/scpi-commands.md).

## VXI-11

VXI-11 is the LAN protocol VISA used before HiSLIP. Older VISA versions,
old PyVISA-py and lxi-tools (`lxi scpi -a host` without `-p`, `lxi discover`
without `-m`) speak it. With **Also VXI-11** switched on, QtDMM is

```
TCPIP::bench.local::INSTR
```

```
$ lxi discover
Searching for LXI devices - please wait...
  Found "QtDMM,Uni-Trend UT61E,0,26.3" on address 192.168.1.20
$ lxi scpi -a bench.local "READ?"
+1.234500E+00
```

`lxi screenshot` (and the screenshot page of lxi-gui) fetches a picture of
the QtDMM window over VXI-11. lxi picks its plugin by the `*IDN?` answer
and knows no QtDMM, so name the plugin: QtDMM answers the commands of
Keysight's Truevolt multimeters.

```
$ lxi screenshot -a bench.local -p keysight-dmm
```

In lxi-gui choose the plugin *keysight-dmm* instead of *auto*.

**Prefer HiSLIP** where the client has it: VXI-11 needs a portmapper on
port 111, which clients ask for the VXI-11 ports. A computer has one
portmapper, so **only one program per computer** can offer VXI-11: a
second QtDMM with VXI-11 shows *failed* and says which port
serves it already. HiSLIP and the raw socket keep running in either case.

QtDMM never raises its own rights. The portmapper comes from one of two
places (setting *Portmapper*, or `--vxi11-rpc auto|system|own` for one
run):

| Portmapper | How | What it needs |
|---|---|---|
| System rpcbind | QtDMM registers with the rpcbind of the system, over its Unix socket `/run/rpcbind.sock` | rpcbind running: Debian/Ubuntu `sudo apt install rpcbind`, then `sudo systemctl enable --now rpcbind.socket`; Fedora the same with `dnf`. No root for QtDMM |
| Own, on port 111 | QtDMM answers on 111 itself (TCP and UDP, also the broadcasts of `lxi discover`) | Windows and macOS (10.14 and newer): nothing. Linux: port 111 is privileged - either `sudo setcap cap_net_bind_service=+ep /usr/bin/qtdmm` (applies to the whole program, not possible for the AppImage) or `sudo sysctl net.ipv4.ip_unprivileged_port_start=111` (applies to the whole system). FreeBSD: root, or `sysctl net.inet.ip.portrange.reservedhigh=0` |

*Automatic* takes the system rpcbind when one runs and an own portmapper
otherwise. A system rpcbind opens port 111 to the network: mind the
firewall. With *This computer only* QtDMM's own portmapper and the VXI-11
channels listen on `localhost` only; then `lxi discover` (a broadcast to
the network) does not find it, `lxi scpi -a localhost` does.

QtDMM serves 16 links at a time; a message may be 1 MB at most. A lock
(`viLock`) is held until the client unlocks, closes the link or its
connection goes away. There is no interrupt channel (no service
requests).

## Scripts

The Python scripts of QtDMM's Scripts menu can be started over SCPI as well:
a test system that only speaks SCPI runs a prepared measurement.

| Command | What it does |
|---|---|
| `QTDMM:SCRipt:CATalog?` | the scripts: `"<name>","project\|own\|example",...` |
| `QTDMM:SCRipt:RUN "<name>"[,"<arguments>"]` | starts it; without arguments with the last ones (those of its form). `"project/<name>"`, `"own/<name>"`, `"example/<name>"` when a name is there twice. Quotes in the arguments are doubled: `"--name ""run 1"""` |
| `QTDMM:SCRipt:STOP ["<name>"]` | stops it, or every script, as the Stop button (Ctrl+C for the script) |
| `QTDMM:SCRipt:STATe? "<name>"` | `RUN`, `IDLE,<exit code>` after a run (-1 stopped or crashed), `IDLE` before one; without a name `IDLE,-1` |
| `QTDMM:SCRipt:OUTPut? "<name>"` | the last 4 KB it printed, line breaks as `\n` |

Starting needs **Settings → SCPI server → Remote control may start
scripts**, off by default (else -203). And only a script that was run once
from the Scripts menu here: there it was approved - a project's script
trusted as it is now, the question about outputs answered - and that
approval holds. Others are refused (-221), as is a second start while it
runs. A script QtDMM runs may not start scripts itself (-203). What a
script started so prints shows in the window Script output as well.

```
$ lxi scpi -a localhost -p 5025 'QTDMM:SCR:RUN "diode_curve"'
$ lxi scpi -a localhost -p 5025 'QTDMM:SCR:STAT? "diode_curve"'
RUN
```

## Python

The package `qtdmm` wraps these commands for scripts: devices, setpoints,
readings, results, recording. See [Python scripts](python.md).

## Notes

- Values are in base units: a meter showing `12.34 mV` answers
  `+1.234000E-02`, `UNIT?` says `"V"`.
- Units are plain ASCII with one spelling each, whatever the meter's
  protocol writes: `"C"` for °C, `"F"` for °F, `"K"`, `"Ohm"` for Ω - in
  `UNIT?`, `CONFigure?`, `QTDMM:CHANnel:CATalog?`, and `QTDMM:RECord?`
  alike, so a script can compare against them. (`"F"` is
  also farad: `CONFigure?` says `TEMP` or `CAP`.)
- The reading is the last one the meter sent; `READ?` does not trigger a
  measurement. Meters deliver two to four readings a second, so polling
  faster than that repeats values.
- Every QtDMM (`--config-id`) has its own server; with the
  same port configured they line up on 5025, 5026, ... and for HiSLIP on
  4880, 4881, ... VXI-11 only one of them can offer (see above).
- sigrok's `scpi-dmm` driver identifies instruments by `*IDN?` and does not
  know QtDMM, so it will not talk to this server. lxi-tools, PyVISA and
  plain sockets work; the PyVISA resource string is

  ```
  TCPIP::bench.local::5025::SOCKET
  ```
