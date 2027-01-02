# Changelog

## Unreleased — 27.2 (not released yet)

### GUI

- **Alarms switch outputs** — new action *Output switching*: when an alarm raises it switches an output of an open supply or generator on or off, one channel or all shown ones, also one of another device than the meter watched. It is not switched back when the alarm clears: a supply cut off for safety stays off, also for scripts and SCPI clients, until you switch it on. After *E-Stop* alarms and their scripts switch nothing on until *Automatic control locked* in the status line is clicked; what an alarm switched on goes off when QtDMM quits. Over SCPI only a client allowed to switch outputs sets it; an alarm from someone else's workspace keeps *switch off* but never switches on.
- **Python script as a calculated value** — *Add device → Calculated → Python script*: a script of your own computes the values, for what a formula cannot (conditions, a switch with hysteresis, counting, states from one reading to the next). `import qtdmm.node`, a function `@node.step` gets the inputs as `v.v1`, `v.v1_2` ... and returns the outputs; QtDMM calls it at every reading of the leading input or on a clock. *New...* makes one from a template (two-point control, counter, dew point, moving average, charge and discharge phase of a battery) and opens it in the script editor; see *Calculated values → Python script* in the manual. Also built with blocks, without Python: the start block *logic node* in the category *Node* of the script editor (its values, what is done at the start and at each reading, the inputs, the time); saving the blocks writes the script, offered as *name (blocks)*. Too slow (time limit, 0.2 s by default) is a gap, an error is shown on the node, *Restart* on its panel; its prints go to the script output, a restart in the same tab. A project's script runs only once trusted, and switches outputs only when allowed.
- **QtDMM Automation Editor** (preview) — a program of its own, `qtdmm-automation-editor`, with its own menu entry: Python scripts for QtDMM built from blocks, the code next to them as you build. Blocks for logic, loops, math, text, lists, variables and functions, and for QtDMM: connect, devices and channels, readings, results table, sweeps, supply and generator outputs, alarms; *script with form* asks for the script's arguments in QtDMM's start dialog. Saves `.blocks.json`, exports `.py`; several scripts open side by side in tabs. QtDMM's script editor opens `.blocks.json` too, and *New script...* offers blocks or Python; F5 runs blocks (their Python, written next to them, is the script for the Scripts menu, the toolbar and alarms). There the names of devices and alarms in blocks are offered from the open devices, and a traceback line leads to its block. Scripts of blocks are in the Scripts menu (and on the toolbar, with a key) before they ever ran. Round buttons above the trash zoom the blocks in and out and back to 100 %. A new script is written with blocks or in Python; *Edit as Python* (above the generated code) continues a script of blocks in Python, one way; Python is edited with the text of QtDMM's script editor (line numbers, indenting, Ctrl+/), find and replace, go to line. In German, Spanish, French and Polish, the blocks too; the Python stays English. The start block *when an alarm raises* (or *clears*) makes a script for an alarm's *Script when raised*, with the alarm's value, unit and device as blocks.
- **SCPI terminal** — *Menu → SCPI terminal...* talks SCPI with an instrument by hand, in a window of its own: its address (TCPIP, VXI-11, HiSLIP, USB-TMC, a VISA name), the lines sent with their history (Up/Down, kept across restarts), the log with answers and their time, `SYST:ERR?` after each line if wanted, *Save log...*. A line that may switch an output on asks first. *SCPI terminal...* in the menu of a connected SCPI device in the sidebar talks through its connection, between QtDMM's own questions (a command followed by `*OPC?`). Before the line a list of the commands the instrument's model knows (by `*IDN?`; OWON SPM, Rigol DP700/DP800 and the common ones shipped, own ones in `scpi-commands.json`), under it the usage of the command being typed.
- **Export in the background** — a large recording took seconds to write (a spreadsheet much longer), and meanwhile the window stood still: no readings, no alarms, no emergency off by mouse. Now all of that goes on; the status line shows how far it is and can cancel it, and quitting waits until the file is whole.
- **Load in the background** — the same for loading a large recording: the graph stays as it is until all of it is read, the status line shows how far it is and can cancel it.
- **SCPI: save in the background** — `QTDMM:RECord:SAVE` of a large recording no longer stops the window and the other clients. Nothing changes for a script: its next command runs when the file is written, also when another client saves a longer one meanwhile.
- **Emergency off always in view** — a long message in the status line (the path of an export) pushed it out of a narrow window; the message is cut now, its tooltip has all of it.
- **SCPI key on the front panel** — a device that speaks SCPI has a key with a terminal (`>_`) at the left of the row under its display, also on power supplies and generators: its SCPI terminal. Where it is the only key the row starts folded away; what was chosen with the handle is kept with the bench.
- **Rigol DL3000 electronic loads** (`*`, untried) — DL3021 and DL3031, also A, over USB-TMC or the network: as the Siglent loads, with all four modes (CC, CV, CR, CP), the reason when the load refuses a value, and what made it switch its input off (OVP, OCP, OPP, OTP).
- **Siglent SDL1000X electronic loads** (`*`, untried) — SDL1020X and SDL1030X, also -E, over USB-TMC or the network: voltage, current and power, CC and CV with their setpoints and the input on the front panel, with ARM, ALL OFF, SCPI control and the setpoint node as for the supplies. CR and CP are shown, not set. A file in `scpi-devices` can describe another load (`load` instead of `values`).
- **Siglent SDG function generators** (`*`, untried) — SDG1000X, SDG1000X Plus, SDG2000X and SDG6000X over USB-TMC or the network: shape, frequency, amplitude, offset, duty cycle, symmetry and output of both channels on the front panel. The highest amplitude follows the frequency and the load set on the generator, as the data sheets have it. Their data sheets' ranges and accuracies are in the device's info, tab *Data*.
- **Juntek JDS6600: set** (`*`, untried) — it was only read; now shape, frequency, amplitude, offset, duty cycle and the output of both channels are on the front panel, with ALL OFF and SCPI control as for the other generators.
- **Function generators from device descriptions** — a file in `scpi-devices` can describe a generator (`generator` instead of `values`): channels with their shapes and limits, the commands; with the front panel, ALL OFF and SCPI control of the Rigol DG. Without limits or a way to switch it off it is only read. Example: Agilent 33250A (untried).
- **Generators say why they refuse** — where the device knows `SYST:ERR?` its reason is shown as ERR on the generator's front.
- **Power supply: E-Stop** — the English label of the red key on a supply with one channel, shorter than *EMERGENCY STOP*.
- **Function keys for SCPI bench multimeters** (`*`, untried) — OWON XDM, HP 34401A, Agilent, Keysight, Siglent and *Generic SCPI multimeter* have DCV, ACV, DCA, ACA, Ω, CONT, Diode, CAP, Hz and TEMP under the display, as each model has them; the key of the function measured lights. Also for `QTDMM:KEY`.
- **Another QtDMM as a device: the keys of its meter** — they are under the display here and press the key there; when the other QtDMM does not take one, the status bar says why.
- **SCPI devices say why they refuse** — after a setpoint, an output or a function key QtDMM asks `SYST:ERR?` and shows the device's reason in the status bar and the log, a setpoint's also as ERR on the supply's display, until it is set anew. Keysight, Agilent, HP and Rohde & Schwarz supplies, the `CONF?`/`READ?` multimeters, another QtDMM; not polled, so other programs keep their errors.
- **Alientek DM40A, DM40B, DM40C with the free firmware opendm40** (`*`, untried) — over USB-TMC on Linux, macOS and FreeBSD: voltage and current (DC, AC, AC+DC and the automatic coupling), resistance, continuity, diode, capacitance, frequency, temperature and real power, with unit and digits as on the meter and a key per function. The maker's own firmware cannot be read.
- **Capture of an unknown SCPI instrument** — protocol *Unknown SCPI instrument: questions and answers, for a capture*: the capture window asks (a typed question, standard questions plus own ones, in a guided step `CONF?`/`FUNC?`/`READ?`) and keeps each answer with its question (`query:` in the export).
- **VXI-11 instruments** — *Add device → Network* connects instruments over VXI-11 (`TCPIP::host::inst0::INSTR`) besides raw SCPI, with *Test*, and finds those announced as `_vxi-11._tcp`. Compared on the wire with lxi-tools and PyVISA-py; not tried with a real instrument yet.
- **HiSLIP instruments** — the same for HiSLIP 1.0 (`TCPIP::host::hislip0::INSTR`, announced as `_hislip._tcp`), synchronized mode, device clear after a question without answer. Not tried with a real instrument yet.
- **Homebrew on macOS** — `brew install --cask qtdmm/tap/qtdmm` installs QtDMM. A copy from Homebrew knows it: the notice of a new version shows the `brew upgrade` command instead of *Install*.

### Fixes

- **SCPI: the emergency off and running scripts** — `QTDMM:OUTPut:ALL:OFF` left scripts running, and one in a loop switched its output on again at once; they are stopped now as with *E-Stop*, but for the script that sends it.
- **SCPI: `QTDMM:DEVice:CLOSe` with an output of a simulated device on** — it is refused with -221 as for a real one (since 27.1); the simulated supply, generator, load or relay card was closed.
- **A device closed over SCPI while its note or export dialog is open** — QtDMM crashed when the dialog was confirmed; now there is no note, and the export writes what is still open or says that nothing is recorded.
- **Limits for what comes over the network** — the photo page takes only pictures as phones make them (JPEG, PNG, WebP, HEIC, AVIF), the download of an update stops as soon as it is longer than the release says, and a VXI-11 client that sends on while its command runs no longer fills the memory.
- **SCPI instruments on the network: the connection closed by the instrument** — between two questions it was noticed only at the next one, and a late answer held back came as a new reading after it, which could still raise an alarm or switch a node; it is noticed at once now.
- **UNI-T UT171: its keys** — HOLD, RANGE, AUTO, REL, MIN/MAX, PEAK and Hz/% were known, but the row under the display was missing.
- **An output goes on only when its setpoints are read** — a supply switched off and on behind an open port (an RS-232 adapter, a serial server) starts with its own setpoints, and QtDMM still showed the old ones: 3.3 V shown, 12 V on the output. After connecting and after each pause QtDMM reads output, voltage and current first (loads, generators and relay cards alike), shows dashes until then and switches nothing on, neither by mouse nor for an alarm, a script or SCPI. For **scripts over SCPI**: `OUTPut ON` right after connecting is refused (-240) now, `*OPC?` before it waits; the Python package does that by itself. *Off* and the emergency off go at once as before. A device that does not tell its setpoints can be switched on only on its front.
- **Slow instruments on the network or USB-TMC** — an instrument that takes nearly a second for each answer could get all its values shifted by one question, the current limit shown as the voltage. The answer to a question given up is dropped now. The same could happen when an output was switched in the middle of a question.
- **Supplies, generators and loads that answer slowly: *no data*** — after a pause only the next reading ended it, and an output could not be switched on for up to ten seconds and more although the device answered all along; any answer ends it now, for a Korad its status. After connecting QtDMM still waits for a reading.
- **SCPI devices that were away now and then** — a question without an answer three times, only because the device was away just then, got a fifth of a second from then on. A slower device's answer came behind it and was taken for the next question's: the voltage shown as the current, and so on until the next pause. Such misses hardly count now.
- **A script that ends while its `*OPC?` waits** — what stood behind it on the same line was still carried out, an output went on, and nobody switched it off; now nothing goes on for a client that is gone, unless it holds its outputs (`QTDMM:REMote:HOLD ON`).
- **SCPI devices that answer slowly** — a setpoint read back later than half a second was asked twice, and the second answer was taken for the next value's: all values one off until the next pause.
- **Emergency off: a device that answers slowly** — a SCPI supply, load or generator on USB-TMC or the network that takes about 0.3 s or longer to answer could stay *NOT CONFIRMED OFF* although it was off and said so: each repetition of the off cut the answer short. A repetition now lets it come first, on a device with several outputs those of all of them.
- **Korad supplies behind a slow connection** — an answer later than 0.2 s was taken for the next question's: a voltage read as the status showed the output as off while it was on. Such an answer is dropped now, and QtDMM waits longer for it.
- **Korad supplies: an off that never arrived** — with the cable loose or the supply not answering, a single byte of noise could pass for its status and confirm an emergency off although the output was on. The status counts only right behind a voltage or current that came; an off is confirmed about 0.1 s later for it, on a slow connection up to half a second.
- **Korad supplies: the first reading after a silence** — it could still have the current from before, enough for an alarm; the values of one reading are all new now.
- **SCPI terminal through a Keysight U12xx** — an answer that is no number (`*IDN?`) was taken for none.
- **Power supply: what was not set** — the front showed ERR and the reason for a refused voltage only; now for the current limit, OVP and OCP as well, and the LCD's tooltip keeps the reasons of all channels (on the generator's front too).
- **Switching an output off while a node sets it or the device is away** — OUT on the front and `OUTPut OFF` over SCPI were refused while a setpoint node held the generator channel (EXT) or while the device was not connected; only *E-Stop* and *All off* worked. An off is always taken now (sent when the device is back; until then the OUT/IN key's LED is amber and its tooltip says so); only the on stays locked.
- **A SCPI client that disconnects** — QtDMM said at once that the outputs it had switched on were off, before the device had confirmed it; now it says so when they are, and names a device that does not answer in red.
- **An output switched on again by hand** — when a SCPI client or script had switched it on before, it went off with that client's connection; now it stays on, also when an alarm switched it on again.
- **An output an alarm switches on right after it was switched off** — while the off was not confirmed yet, QtDMM took the output for on already and left it on when it quit; now it goes off as the handbook says. An output an alarm holds off is released when somebody switches it on at the device itself.
- **SCPI: line breaks in names** — a name with a line break, such as an alarm's from `QTDMM:ALARm:DEFine`, split an answer in two lines; it is a space now.
- **A hidden output that is on** — *E-Stop*, *All off* and the other offs passed over it, and QtDMM said all outputs were off; it is switched off with the others now, and a relay that is on cannot be hidden from its tile.
- **Power supply: the current knob** — a measurement coming in while it was turned put it back to the old value; it is locked while the channel is set by a logic node or not connected, and *E-Stop* drops a current not sent yet.

### Meters

- **Your own SCPI instruments** — a JSON file in the folder `scpi-devices` of the config directory says what to ask and what the answers mean; the model is in the list after the next start. It can also give the device keys: the known ones (DCV, Ω, HOLD ...) and some with a text of their own, commands to start with (`init`, none that resets or switches an output), and *Add device → Network* finds the model by its `*IDN?` answer. A bench supply is described with its channels, limits and commands (`supply`) and gets the front panel of the supplies QtDMM knows; without limits or a way to switch it off it is only measured. Example files are in `assets/scpi-devices`; `tools/testcontroller2qtdmm.py` makes drafts from TestController's device files, power supplies with their limits where the file states them.
- **SCPI bench multimeters without sigrok-cli** (`*`, untried) — HP 34401A, Agilent 34405A/34410A/34460A, Keysight 34465A, Siglent SDM3055 and *Generic SCPI multimeter* are read by QtDMM itself (`CONF?`, `READ?`) over USB-TMC, LAN or RS-232. The *(sigrok)* entries stay as a fallback for now.
- **More models from libsigrok's tables** (`*`, untried) — Metex M-3860M and ME-31, PeakTech 3410, 4370 and 4390A, Voltcraft M-3650CR (Metex14), UNI-T UT60G and Tenma 72-7750 (ES51986), Iso-Tech IDM 103N (ES51962); the supplies Agilent N5763A/N5767A and HP 661xC, 663xB, 66312A, 66332A with the commands of the Keysight E36300.
- **dmm-tools sync (22.12.)** — what dmm-tools learned up to 22.12.: a user's Brymen BM788BT went through 52 of its 53 steps, so it is listed without `*`; its 52 frames and 23 of a real OWON CM2100B are test vectors now, QtDMM already read them all as the meter showed. *Find device* says how the manuals switch the interface on: on a UT171 *Usb* in the setup (hold Hz%), on a Voltcraft VC-880 or VC-890 REL/PC held for 2 seconds.
- **dmm-tools sync (30.12.)** — what dmm-tools learned since: on a UNI-T UT171 MAX and AVG were swapped; a UT181A that records gave no readings; on a 121GW the current beside VA is in A on the upper two ranges and in mA beside µVA (all three from the software of the makers, not tried on a meter). 38 frames of a real UT60BT and 4 of an OWON CMS101 are test vectors now, QtDMM read them all right.
- **dmm-tools sync (31.12.)** — on the OWON CMS101 and CMS061 clamps (UNI-T UT217B and UT217A) the second value now says what it is: *Reference* under REL, *Max* or *Min* under MIN/MAX. 7 more frames of a real CMS101 are test vectors, QtDMM read them all right.

## v27.1 — From Bench to Lab (2027-01-01)

Changes after rc1; the release candidate below lists everything new before.

### Bug fixes

- **SCPI: `QTDMM:DEVice:CLOSe` with an output on** — it closed the device and left the output on, and the client's leaving no longer switched it off; it is refused with -221 until the output is off.
- **Rigol DG: the amplitude** — with Vrms or dBm chosen on the generator QtDMM sent its Vpp as a bare number: 5 Vpp became 5 Vrms, about 14 Vpp for a sine, above the highest amplitude allowed too. Vpp is now set before every amplitude, and a value in another unit is not shown as Vpp. Found in the code, not tried with a real generator.
- **USB-HID cables: pulling the cable of a polled meter** (UT61E+, UT161 and others on a CP2110) — the poll could still write to the cable while it was being closed and crash QtDMM; only the reading thread talks to the cable now.
- **macOS: updating from inside QtDMM** — it takes `QtDMM.app` from the disk image by its name, so that a disk image with a second program does not put that one in QtDMM's place.

## v27.1-rc1 — From Bench to Lab (2026-12-14)

### GUI

- **Python scripts** — the toolbar button *Scripts* runs measurements written in Python: the scripts of the project (its folder `scripts`), your own and four examples (U/I curve of a diode, Bode plot, AC bandwidth of a multimeter, battery discharge). A script drives the devices open in QtDMM through the small package `qtdmm`, which QtDMM brings along; only Python 3 is needed. One that reads its arguments with `argparse` gets a form, with the connected devices to choose from and the values of the last run. Scripts can have a button on the toolbar and a key; *Script output* shows what they print and has *Stop*. QtDMM asks once per script whether it may switch outputs, and one that came with somebody else's project runs only after a question; the outputs a script switched on go off when it ends.
- **Script editor** — a window of its own with a tab per file: Python highlighted, line numbers, find and replace, matching brackets, a status line with the cursor, insert or overwrite, line ends and zoom. F5 saves and runs, the output stands below the text and the lines of a traceback lead to the place. *Settings → Scripts* has the font, the look and the Python interpreter (such as a venv with numpy).
- **Results window** — a script's table (`qd.results(...)`, or `QTDMM:RESult` over SCPI) grows row by row in the window *Results*, with an XY graph beside it, a right axis for another unit and logarithmic axes; the right click exports it (CSV, Excel, OpenDocument).
- **SCPI: set supplies and generators** — `VOLTage`, `CURRent`, `FREQuency`, `FUNCtion` and `OUTPut` set the power supplies and generators open in QtDMM, `*OPC?` waits until the device confirmed; only with *Settings → SCPI server → Remote control may switch outputs* (off by default). When the connection closes, the outputs it switched on go off (`QTDMM:REMote:HOLD ON` keeps them), `QTDMM:OUTPut:ALL:OFF` is the emergency off. `QTDMM:SCRipt` starts and stops scripts already allowed in QtDMM, with a setting of its own (off). The package `qtdmm` also works from outside QtDMM, and the MCP server sets outputs with `--allow-outputs`.
- **SCPI instruments on the network** — *Add device → Network* lists instruments that announce themselves over mDNS (`_scpi-raw._tcp`, `_lxi._tcp`); any other is typed as `TCPIP host:port` or its VISA name (`TCPIP0::host::5025::SOCKET`), and *Test* asks it `*IDN?`. The address is entered as fields - connection (SCPI socket, qtdmm-bridge, RFC 2217; VXI-11 and HiSLIP shown, not yet available), address, port with its standard - in *Add device* and in the device settings; a VISA name or host:port pasted into the address fills them. *Next* chooses the model the `*IDN?` answer names, and the device page offers only SCPI models, without serial settings. Every SCPI model (OWON SDS/SPM/SPE, Rigol DP/DG, SCPI supplies, OpenOSC) works over raw SCPI on the network as over USB-TMC; a USB-TMC instrument behind a USB-to-LAN bridge too. VISA names work for USB as well (`USB0::0x5345::0x1235::INSTR`). VXI-11 and HiSLIP will follow.
- **Simulated function generator** — *Add device*, *Simulated*, *Function generator*: one or two channels operated on a front panel of their own: keys for sine, square, ramp and pulse (other shapes in a menu), knobs for frequency (1-2-5 steps, "2.5k" typed), amplitude, offset, duty cycle or symmetry, OUT, and an LCD with frequency, amplitude, offset and shape. It gives what a meter at its output reads - RMS, peak to peak, frequency, mean, and up to 0.5 Hz the voltage itself as a curve - at most four values, chosen in its settings. Ideal at first; frequency and amplitude error, a cutoff and noise make it a worse one. The same front will serve the generator of the OWON SDS215S.
- **Emergency off** — while a power supply (or later a generator) is open, a red **ALL OFF** at the right end of the status line switches every output of every such device off at once, also those set by a logic node; **Ctrl+Pause** does the same from every window. Off works even where control would not be allowed.
- **Recording: seen and found** — above each graph a red dot starts a recording and a red square stops it, the state stands in bold while it records; beside *Stopped* the button *Live* goes back (also *Back to live* in the right-click menu). A recording begins with the next reading, no longer with the one shown before, which stood as a spike at 0. The dialog *Start recording* proposes *Until Stop* at first, and *Settings → Recording* calls the grid of the export by its name.
- **Export: every reading** — *Save (with picture)* and the export dialog write every reading at its own time now, as the graph shows it, in every format; before it was the mean over each second unless *CSV, every reading* was chosen. *Rows* in the dialog has the grid with the means as the other choice, kept for whoever exported a CSV on the grid before. `QTDMM:RECord:SAVE` writes the grid as before, with `RAW` every reading.
- **Smaller things, seen as a new user** — the crosshair shows two more digits; *Back* in *Add device* stays in its place on the last page; XY diagram and heatmap ask for a second value instead of drawing one against itself; the readings table keeps at least four rows in sight; the main menu has the *XY diagram*; the question about updates comes at once, not over the start page a few seconds later; a message in the status line goes after 30 seconds; the preview of the script editor follows a dark design.
- **Graph menus: View and Data** — every graph's right-click menu has *View* with *Hold*, *Copy*, *Save* (the picture into the open project without asking, named by the kind of graph and the time), *Save as...* and *Print...*, so histogram, heatmap, XY diagram, Poincaré plot and results print too and save JPEG. *Data* in the main graph and in *Results* has *Save (with picture)* (was *Into the project*; new for the results), *Export...* and what deletes the data. *Reset* is no longer among the picture's entries. The readings table's *Into the project* is called *Save* too.
- **Photo of the setup** — the camera button of the project window opens *Photo of the setup*: a picture from a file, or dropped onto the dialog, goes into the project's folder `photos`, named by its time and kept as it came (shown upright as the camera took it), and sets a note *Photo* in the graph at that time; a click on its flag shows the photo. Recordings keep the photo's path with the note. From the phone without an app: the dialog shows a QR code, the page it opens takes photos with the phone's camera and sends each one to QtDMM at once. QtDMM waits for the phone only while the dialog shows it, on the address chosen (LAN/WLAN first), with a new random key in the link each time; only pictures up to 25 MB are taken. A webcam of the computer works too (*Webcam* tab, live picture and *Take photo*, on only while the tab shows; Qt Multimedia, no Qt Multimedia Widgets needed); the macOS bundle carries the camera permission text. The newest photo of the project is there for programs too: `QTDMM:PHOTo:LAST?` (path and time) and `QTDMM:PHOTo:DATA?` (the file in a block) over SCPI, and the qtdmm-mcp tool `last_photo`.
- **Simulated power supply** — *Add device → Simulated → Power supply*: a power supply with one to four channels (0 to 30 V), operated on a front panel of its own: an LCD with a block per channel (its name on its colour, `OUT`, `CV`, `EXT`, `SET`, the voltage; side by side or 2×2), below it per channel a knob (wheel, drag or arrow keys in steps, with Shift fine steps, a double click to type the voltage) and `OUT` with its LED, and `ALL OUT`. While the knob turns the LCD shows the setpoint with `SET` blinking. Each channel's voltage is an ordinary value (`CH1 U` ...); the limit test's verdict shows in its block. Its settings: channels shown (a channel not shown is neither shown nor recorded nor ever switched), colour, lowest and highest voltage, the knob's steps, and a worse supply than an ideal one - rise and fall time, overshoot, ripple as a band, noise, drift. The setpoints are kept with the entry; the outputs always start off. The front panel works on an interface for real supplies as well, which will follow (OWON SPM6103, SCPI supplies).
- **Web view** — *Settings → Web view* shows the windows of QtDMM in a browser, only to look at: the picture of the window area (devices, graphs, plots, nodes; no sidebar or toolbar), new every second (0.2 to 10 s), made only while a browser asks and once for all of them. The page has a line with the computer, the project, the picture's time (red when no new one comes) and a raised alarm, and a *Full screen* button. Port 8088 (the next free one when taken), localhost or all networks. The link carries a secret that stays the same across restarts (a bookmark, a kiosk screen) until *New link* makes a new one and ends all links given out. The sidebar lists it under *Services*: double click opens it, the menu has *Show QR code...* and *Copy link*; over SCPI `QTDMM:WEB:URL?` gives the link, for a computer without a screen. On all networks it is announced over mDNS as `_http._tcp` (without the secret: the address alone opens a page that says where the link is).
- **Update notice and news** — QtDMM asks once whether it may look for new versions and news at start; then, once a day, it fetches the list of releases from qtdmm.github.io and the news feed of qtdmm.de (nothing else is sent). A news entry not shown yet appears in the banner with *Read* (and *All news* when there are more); a release's entry comes with its update offer, whose *What's new* opens it. The banner offers a newer version with *Download*, *What's new* and *Skip this version*. *Check for updates...* in the menu looks at once. A release candidate is offered the next candidates until its release; others can ask for them in *Settings → General → Updates*. Packages of distributions (Copr, Arch, Nix: CMake `QTDMM_UPDATE_CHECK=OFF`) have no check. A build from the sources after a release or `-dev` tag (master or a branch) learns of master's newer commits: the banner says how many and *Changes* opens GitHub's list of them. Where its sources and build directory are still there (not on Windows), *Update and build* does it: `git pull --ff-only` (it stops when the sources have changes not committed), the build in the build directory with its configuration, then the program replaced the way it got there — run from the build directory, copied to `bin/` as `compile.sh` does, `cmake --install` again or, when it was installed as a `.deb`, a new package made with cpack and installed with apt (both through pkexec, which asks for the password; without pkexec the dialog says the command) — and *Restart now* starts it. On Windows, *Install* downloads the installer into QtDMM's cache folder, checks its size and SHA256 against the release, and *Install now* closes QtDMM (asking for unsaved data as at Quit), installs silently into the same folder and starts QtDMM again. The AppImage updates itself the same way: *Install* downloads and checks the new one and puts it in place of the running file (same name, executable as before), *Restart now* starts it; the AppImage also carries update information, so AppImageUpdate, Gear Lever and the like find new releases (each release has a `.zsync` for them). The Flatpak is updated by Flatpak itself: *Install* has its portal pull the new version from our repository, *Restart now* starts it. On macOS, *Install* downloads and checks the disk image, puts the new QtDMM.app in place of the running one (the old one is removed at the next start) and *Restart now* starts it; where QtDMM may not write (an *Applications* folder of another user), the disk image opens in the Finder instead.
- **The graph on QCustomPlot** — the graph is drawn with QCustomPlot now; the graph on Qt Charts is gone. It costs far less CPU with long recordings and several curves (three meters at 4 Hz, ten minutes live: about 10 % instead of more than one core). It draws values of any open devices as lines with gaps (*Sources...* in its menu) on up to three axes, one per unit - the left one and two on the right, by itself or as chosen under *Axis*, where *Range [unit]* fixes an axis' range - with a legend, hold and a crosshair, in the graph's colour variants (scope, phosphor, chart recorder, colour-blind safe, high contrast, custom; *Colour variant* in its menu or the settings) with the settings' line, points and width and *Patterned lines*; to read it, the crosshair sits on the reading under the mouse, a click sets the time cursor A and Shift+click B (their lines can be dragged), and the statistics column (Σ) shows the values at the cursors, from A to B and over the time shown; a reference line on the left value (*Reference line* in its menu: at 0, the mean, minimum or maximum of the time shown, an alarm threshold, or dragged to a value) and up to four lines more, with marks and a count where the curve crosses them, the band of the PASS/FAIL test and the line of the start threshold, which can be dragged; the marks of the recordings shown (alarms, triggers, notes) as dashed lines with flags in the row of the time labels, the cursors' letters among them, and notes one sets with N, the pencil button or the menu, edits with a double click on the flag and drags along the time; the overview strip below the plot in place of the scrollbar, the strip of the meter's states (HOLD, MIN/MAX, REL, overload, gaps by cause) at the bottom of the plot, the min/max band behind the curve, and a curve too dense for a line drawn as a band from its lowest to its highest value. Outliers can be hidden from the drawing and the statistics (*Outliers* in its menu: more than n σ from their neighbours, spikes, outside limits); the recording keeps them. Its menu has start and stop recording, the time cursors where it was opened, a note's *Edit* and *Remove* on its flag, *Configure...*, *Copy image*, *Export image...* (SVG and PDF as vectors, PNG, JPEG: the legend, the plot and the states' strip), *Print*, *Export...*, *Into the project* and *Live in LabPlot*; a value dragged from the sidebar onto it is added as a curve. Time buttons (*All*, 1, 5, 30 min), the overview and the keys look back while it records or runs live, zoom with the wheel or a frame drawn with Shift (Escape takes it back), *Load recording...* in its menu shows a file; *Import* in the toolbar loads into the graph used last. Benches and window layouts keep their graphs (`graph-N-...`). **Gone with the old graph:** the integration curve (an integral will come as a calculated value; the statistics give the integral of a current or a power between the cursors in Ah or Wh) and the *Y axis* section of *Settings → Graph* (each graph fixes the range of an axis under *Axis → Range*).
- **XY diagram, histogram, heatmap on QCustomPlot** — the three side plots draw with QCustomPlot (Wireshark's fork, bundled), made for live data; a common base gives them the same title, empty and HOLD notes, colours and hold. OpenGL drawing can be switched on in Settings, Graph (experimental, off by default). QtDMM now builds as C++20.
- **Export: the values of one graph** — the export dialog asks for the recording's *Values*: *All devices* (as before, the default) or *The values of this graph*, the curves of the graph used last; the main value stays as the time base. Kept with the dialog's other choices.
- **Graph: hide outliers** — *View → Outliers* leaves single wrong readings out of the drawing and the statistics: more than n σ from the mean of their 25 neighbours on each side, spikes larger than an amount (away from the readings before and after, the same way; a step stays), or outside limits. The recording, export and readings table keep them. The plot and the statistics say how many are hidden; kept per graph with the window layout.
- **Graph: more reference lines, crossings marked** — *Reference line → Add a line at ...* adds up to four more lines at fixed values, dashed, dragged like the first one and removed in the same menu. Where the curve of the left axis crosses a line in the window, a hollow triangle points the way it went, and the line's label counts the crossings (`1.2 V · 8×`); not on the window's mean, minimum or maximum. *View → Crossings* switches the marks; both kept per graph with the window layout.
- **Graph: right axes with a prefix** — the right and the third axis take the prefix of the range they show, as the left one: 12 kHz reads 12 under [kHz], no longer 1.2e+04 under [Hz]. Fixed ranges stay in the base unit.
- **Graph: a dense curve is a band** — zoomed far out, the curve of another value of the meter or of another device used to be a zigzag that filled up in its colour and lost its dashes. With more readings than pixel columns it is now a band from the lowest to the highest reading of each column: a faint fill, the outline in the curve's dashes or pattern, every peak still visible; zoomed in it is a line again.
- **Graph: colours for colour weakness and high contrast, patterned lines** — two more graph colours: *Colour-blind safe* (white, the Okabe-Ito colours, apart with red-green or blue-yellow weakness) and *High contrast* (black, white and bright colours, thicker curves). *View → Patterned lines* in the graph's menu gives each curve of another device a dash pattern of its own, also in the legend; kept per graph with the window layout.
- **Histogram** — show the distribution of one measured value in a live histogram. Add several histograms from the toolbar and assign each one its source in *Sources...*; source and visibility are kept with the workspace, while each plot summarizes the latest readings.
- **XY diagram** — an XY diagram plots two values from open meters against each other. Add several diagrams from the toolbar; assign each X and Y source in its *Sources...* dialog. The diagrams follow the selected window design and identify their sources above the plot.
- **Graph: gaps by their cause** — the strip of meter states has a lane for the gaps: *no value* (the meter fell silent), *connection lost* (the port went away), *paused* (the port given to an alarm's program on purpose), *no number* and *fault*, each with a hatching of its own and its word in the bar; the line under the mouse says it too. QtDMM now keeps why a gap is one; recording files have it as `LOST` and `PAUSE` in the column `flags`.
- **Recording files keep the meter's states** — CSV, Excel and OpenDocument exports and QtDMM recordings get a column `flags` (per value, after `limit`) with what the meter reported with a reading: `HOLD`, `MIN`, `MAX`, `PEAK`, `AVG`, `REL`. A file loaded shows them again in the graph's strip of meter states; a recording without any state has no such column, older files read as before.
- **Graph: the meter's states as a strip** — a strip at the bottom of the plot shows, for the value on the left axis, when the meter reported HOLD (a frozen display instead of a flat curve), MIN / MAX / PEAK (a stored extreme), REL (a difference) or OL (overload): a lane per state with its colour and its name in the bar, only while such a state is in the window. The line under the mouse names the state of the reading. *View → Meter states* in the graph's menu switches it off, per graph.
- **Graph: statistics for other devices' curves, hover time as the axis** — the statistics column lists the curves of other devices in the graph too (cursor values, A to B, window shown), under the device's name; it had only the values of the graph's own device. The line under the mouse gives the time as the axis counts it, like the cursors; the clock time is in the tooltip.
- **Graph legend: shorter names in a narrow graph** — when the names do not fit the plot's width, the legend first leaves out the vendor of another device (*AIRCO2NTROL Coach · Carbon dioxide (ppm)*), then the device (*Carbon dioxide (ppm)*), at last all but the unit (*ppm*); the full names come back with the room.
- **Graph statistics: hidden at first, on the left, aligned numbers** — the statistics column is off until *Σ* shows it and stands left of the graph by default (a setting already saved stays). The numbers of a value share one prefix and one number of decimals and stand below each other; a unit never breaks off its number, long names are cut, and the column is as wide as its rows need. A cursor's time is given as the time axis counts it, the clock times are in the column's tooltip. The line above the plot under the mouse gives the value on the left axis as the graph shows it (it gave the device's main value even when that was off), and moves into the plot when the buttons leave no room; in a narrow graph the longest time buttons give way instead of covering the axis' unit.
- **More than one graph** — *New...* at the arrow of the Graph button (or *New graph* in a value's menu in the sidebar, or a value dropped on the free area) opens another graph on the same readings. All graphs are alike; each has its own curves, axes, time window and zoom, fixed ranges, cursors, statistics, reference line, overview, buttons and colours, and prints and exports its own picture. The recording stays one for the bench: Record, Live and Clear act on all. With several graphs a value's *Graph* entry in the sidebar has a submenu per graph; print, export and the zoom and note keys work on the graph used last. *Close window* removes an added graph; layout and benches keep them. In a layout you arranged, a new graph goes below the last one. *Settings → Graph → Time axis* is the window of the graph used last.
- **Graph: buttons for its switches, View in the menu** — beside the time buttons: overview, min/max band, reference line (with its menu), remove the time cursors, note now; they show the graph's state. The right-click menu gathers statistics, overview, band, reference line and *Buttons* (hides them, kept with the graph) under *View*. *Settings → Graph → Statistics* puts the statistics left or right of every graph.
- **Graph: statistics beside the plot** — the floating box of the time cursors is gone; a column at the right of each graph shows the values at cursor A and B, from A to B (Δt, and per value Δ, mean, σ, min, max, readings, ∫ for A/W/VA) and over the window shown (mean, σ, min, max, peak-peak, readings), updated a few times a second. On at first; *Σ* beside the time buttons or *Statistics* in the menu hides it, kept with the graph. Mean and σ are weighted by time.
- **Graph: fixed range for a right axis** — a right click on the right or third axis (or *Right axis [unit]* in the graph's menu) chooses *Automatic* or *Fixed range...* (minimum and maximum, e.g. 49.5 to 50.5 Hz while the left axis scales itself). The axis covers at least that range on the left axis' grid lines, in steps of 1, 1.5, 2, 3, 4, 5, 6 or 8 times a power of ten (0 to 100 % over 8 divisions: 0 to 120 in 15); kept per unit with the window layout and the bench. A right click on the left axis opens the graph's settings.
- **Symbols: System + plain / System + coloured** — *System* is two entries now: the desktop's icon theme filled up with the plain or with the coloured set (QtDMM's own symbols and what the theme lacks). A coloured desktop theme (Oxygen, Papirus, Humanity ...) looked odd with the plain ones; the old *System* takes the one that suits the desktop's theme. The project's list shows folders and file types (image, CSV, spreadsheet, PDF, LabPlot project, bench, text) with the symbols of the set chosen; the dark folder Qt found on a dark window was hard to see.
- **Graph: zoom on a frame, cursors from the menu** — Shift + drag a frame over the graph zooms on its time and height (all y axes); *Reset zoom* in the right-click menu gives back the window and axes of before, Esc while dragging cancels. The menu has *Cursor A here* / *Cursor B here* at the time clicked, and opens from the keyboard too (Shift+F10, menu key).
- **Sample rate in the device's Info** — *Info and settings...* of a connected device shows *Sample rate: 2.0 Hz* below its values: the frames the meter sent in the last 10 s, counted only while the dialog is open.
- **Notes: drag and CSV** — a note's flag can be dragged along the time axis (Esc puts it back; alarm and trigger marks stay put), its mark in the readings table moves along. CSV, Excel and OpenDocument exports end each row with `mark;note`: the marks nearest to the row, several joined by ` | `, quoted where they hold `;`, quotes or line breaks; *Import* reads them back as notes. The CSV inside a `.qtdmm-rec` stays without them (meta.json keeps them exactly).
- **Notes in the graph** — *Note here...* in the graph's context menu and *Note now...* (N in the graph, Ctrl+Shift+N) set a note: a title on a flag under the graph, beside the alarm marks, and an optional text. A click on a flag shows title, time and text, a double click edits them (an alarm's or the trigger's mark can get a text too), its context menu removes the mark. The marks are numbered by time; a note marks the nearest reading in the readings table; a QtDMM recording keeps kind and text (`meta.json`, older files read as before). `QTDMM:MARK "title","text"` sets a note over SCPI.
- **Capture polish** — *QtDMM reads* and the proposal show the reading as a display does (`0.270 nF AUTO`, `V Diode`), without the decoders' codes (CA, OH, DI ...) and surplus leading zeros; the YAML keeps the decoder's fields. *Pause* says *Continue* while pressed. The guided step's box keeps its height, so the buttons below no longer jump. *Capture...* is in the context menu of My devices too (a device not connected is connected first).
- **Capture of a meter QtDMM does not know** — protocol *Unknown meter: bytes only, for a capture* (model *Manual*, serial or USB-HID): QtDMM reads no value, cuts the bytes into frames at a pause of 50 ms and the capture window keeps them with what the display showed, guided by the multimeter steps but without proposals; the status bar and its front panel say *Capture only*, *Capture...* is bold in the device's menu. Bluetooth LE later.
- **Capture: guided steps** — for a multimeter, clamp meter, thermometer, luxmeter or sound level meter the capture window walks through the meter's functions (DC V, negative, AC V, Ω, OL, diode, continuity, capacitance, Hz, mA, HOLD, REL, MIN/MAX, manual range; shorter lists for the other kinds). Once the meter shows something new for a second, QtDMM proposes what it read as *The meter shows*; Enter keeps the frame and goes on. A hint says when QtDMM reads something else than the step wants; *Skip*, *Back*, and *Send HOLD* etc. for keys QtDMM can press. The export names the step above each frame and lists those skipped.
- **Capture of a meter's frames** — *Capture...* in the context menu of a device in the sidebar lists its last 500 frames with their bytes and what QtDMM read (or *not understood*). *The meter shows* and *Keep* keep a frame with what its display showed; *Export...* writes them as a `.yaml` in the form of the spec test vectors (vendor, model, protocol, kind of connection; no port, address or key), to attach to a report of a meter read wrongly. The folder chosen is remembered; *Export also all frames of the list* adds the whole list.
- **Project: folders by kind** — files sort themselves into `benches`, `recordings`, `images`, `analysis` and `documents`, each made with its first file; names on disk always English, `project.qtdmm` keeps them in each language and the window shows yours. *Into the project* drops the type word (`recordings/2026-11-08 0714 UT61E.csv`, the picture in `images`), save dialogs start in the folder of the kind, added and dropped files go into theirs. A folder is named in `project.qtdmm` only once a file is in it: a save dialog cancelled, or saved elsewhere, leaves the project as it was. *Settings → General → Files into folders by type* (on) switches it off; nothing already there is moved.
- **Folders in the project** — the project's list opens its folders in place; *New folder* in its context menu makes one where you clicked (and names it at once), files dropped onto a folder go into it, and dragging inside the list moves files and folders into another folder.
- **Project and bench without a device** — while My devices is empty, the project button with its arrow, Load/Save bench, Recent benches, *Put the bench into a new project...* and the project and benches in the sidebar are off: neither makes sense without a device.
- **Project window beside the start page** — with devices but none connected, the start page covered the project's window (the button looked pressed, nothing showed, even right after *New project*); the window now stands at the right beside it.
- **Project polish** — the title shows only the project while the open bench lies outside its folder; *New project* asks for a folder (no "All files (*)"); "Bench loaded" comes first in the status bar, the path in its tooltip; a message of the project before goes when another opens; Recent benches name their project.
- **The project's window** — making, opening (also from the last ones) or importing a project shows its window; arranged for the first time it goes to the right like the readings table, not below the graph. Its list leaves out `project.qtdmm`, and a project with nothing else in it says it is empty.
- **Put the bench into a new project...** — in Arrange, at Recent benches and at the project button's arrow: makes a new project, opens it and saves the bench into it, the way from a single bench to a project.
- **Sidebar: the project's benches** — while a project is open, "Project: name" at the top lists its benches (the one in use in bold, a double click loads one) and "+ New bench..." saves the set-up as a new bench of the project.
- **Project button: the project's window** — a click shows or hides the project's window (pressed while it shows); without a project it makes a new one. The arrow stays: new, open, the last ones, close. *Close project* also hides the window, as does a bench outside every project.
- **Window title: project and bench** — "Ripple › Bench 1 – QtDMM" while a project and a bench are open, either alone without the other; with neither the device names as before.
- **Loading a bench opens its project** — a bench belongs to the project in whose folder it lies (subfolders too); loading it opens that project, a bench outside every project closes the open one, the status bar says so. Before, the open project stayed and saving proposed its folder for a bench of another.
- **Project and bench: two words** — the project basket is called project now (German: Projekt instead of Projektmappe), in menus, dialogs, messages and the help; a bench stays a bench (Messplatz).
- **Project button in the toolbar** — the second button opens a project basket; its arrow makes a new one, has the ten opened last (the open one ticked) and closes the open one.
- **A bench's meter not plugged in waits for it** — at the start and when a bench is loaded, a meter that does not connect gets its front panel as saved, showing *No connection*, and connects once it is there (tried every 5 s); before, QtDMM left it out and showed *Add device* when it was the only one.
- **Live in LabPlot** — while it records, *Live in LabPlot* in the graph's context menu starts LabPlot with a project whose live data source follows a CSV QtDMM writes row by row: LabPlot's plots (one per unit) grow with the recording. The CSV and the project go into the project basket or *Documents/QtDMM*.
- **One Export** — the graph's context menu has only *Export...* (the export dialog) now, *Export data...* is gone; Ctrl+E opens the export dialog (was Ctrl+Shift+E), the quick CSV export without it is gone, every format is in the dialog.
- **LabPlot project** — the export dialog writes a LabPlot project (`.lml`): the numbers in a spreadsheet and a graph with a plot per unit, scaled and with a legend; it opens in LabPlot without the import dialog, and *Then open in LabPlot* now takes it (the CSV for LabPlot stays as a format). `QTDMM:RECord:SAVE` writes it too.
- **Save dialogs start in the open project basket** — graph export and image, readings table, Poincaré picture, the export dialog's file, application log, printing into a PDF and Save bench (also for a bench loaded from elsewhere) propose the basket's folder while one is open.
- **Import project** — *Import project...* at the project basket unpacks a project ZIP (*Export project*) into a new basket and opens it; files missing or changed since the export (size, SHA-256) or a path out of the folder stop it before anything is written.
- **QtDMM recording: the meters in meta.json** — each meter that recorded with its name, model, protocol, values (unit, quantity), alarms and limit test, and start, end and sample time; a recording loaded and saved again keeps it.
- **Open in LabPlot** — the export dialog writes a CSV for LabPlot (`.labplot.csv`: numbers only, a column per value with its unit, `time[s];Sim A: value [V]`) and with *Then open in LabPlot* starts LabPlot with it (found in the PATH, as Flatpak or set under Settings → General).
- **Export project** — *Export project...* at the project basket's name packs the basket into one file `<name>.qtdmm-project` (a ZIP), with a `project.qtdmm` that lists every file with size and SHA-256.
- **QtDMM recording** (`.qtdmm-rec`) — a format of its own for Export and the export dialog: the recording's CSV and a `meta.json` with the marks in a ZIP; *Import* and a double click in the project basket bring the marks back.
- **Export dialog** — *Export...* (Ctrl+Shift+E, in the context menus of graph and table) asks what (recording, readings table, picture of the graph), the format (CSV on the grid or every reading, xlsx, ods; PNG, SVG, PDF, JPEG) and where to (a file or the open project basket), and keeps the last choice. *Export* (Ctrl+E) stays the quick way.
- **The open project basket is remembered** — it was kept only until the settings were saved for another reason.
- **Project basket** — optional: a folder with the files of a project, its benches, recordings, pictures, PDFs, LabPlot projects, as a window (Ctrl+6). Made or opened in the window, new ones in the folder set under Settings → General. Files dropped in are copied; *Into the project basket* in the graph and the table writes the recording, a picture of the graph or the readings; a double click loads a bench or a recording, anything else opens in its program. *Description...* at the basket's name describes the project (in `project.qtdmm`), shown under its name.
- **The repository page links qtdmm.de.**
- **A file loaded is always shown** — *Import* turns the graph on also with a meter connected, before only the status bar changed.
- **The statistics line of the readings table follows four times a second** — not at each reading: it goes over all rows, about half the time of a reading in a full table.
- **Overview strip: the last digit around 0 stays small** — an open input between 0.000 and 0.001 no longer fills the strip as a square wave.
- **Data tab follows the reading** — with the device connected, the Data tab of its info marks the table and range of the reading on the display and scrolls there. A note on one range ("600Ω: accuracy + test-lead resistance") now stands below that range. New data sheets for the UNI-T UT353BT and UT333BT.
- **Open QtDMM's files by a double click** — the file manager opens recordings (`.qtdmm-rec`), benches (`.qtdmm-workspace`) and projects (`project.qtdmm`, `.qtdmm-project`) with QtDMM: packages register the file types (shared-mime-info, AppStream `mediatype`), and for the AppImage *Settings → General → Set up desktop integration* puts QtDMM into the menu and registers them for the user. `qtdmm <file>` opens one from the command line; when QtDMM runs already, the file goes to the running one.

### Fixes

- **Marks and notes in the export** — *Every reading* (the choice at first) left them out, in the QtDMM recording too.
- **Recordings read back** — wind in km/h, mph and knots lost the first letter of its unit (km/h as m/h), a recording over the end of summer time laid one hour over the other, and one with `;` or `"` in a unit could not be loaded.
- **Wind in km/h, mph, knots and ft/min** — is a wind speed now, "Unknown" before; a change of the unit while recording ends the recording, as with other quantities, instead of mixing the units.
- **Bench of another computer** — formulas and alarms follow a device that is yours already; they read one that does not exist.
- **Full disk** — a recording, bench, project export, script or spreadsheet that did not fit replaced the old file with a cut one, mostly without a message; the old file stays now and QtDMM says so.
- **Ctrl+Pause with a dialog open** — the emergency off works there too.
- **Export of several devices** — *Every reading* begins with the first reading of any of them; what the others measured before the leading device's first reading was left out. The export on the grid begins at the same moment now, and shows no value before the device's first reading.
- **Crashes** — when a SCPI client closed a device while QtDMM asked *Switch the output on?* or said *Missing Permission*, and when VXI-11 was switched off while a client waited with `*OPC?`.
- **HiSLIP: messages behind `*OPC?`** — run also when the client disconnects at once.
- **Outputs off before closing** — a new bench, another project and another bench switch the outputs of the devices they close off and wait until that is confirmed; before, the connection of a real supply was closed before the command had gone. Quitting QtDMM switches off what scripts and SCPI clients switched on, as the help says, and so does a client that goes right after `OUTP ON`.
- **Removing a supply or generator that is on** — *Remove from bench* left its output on without a word; it asks now: switch off, leave on or cancel. *Remove from My devices* takes a device off the bench first, with the same questions; before, it stayed connected without its entry.
- **Large recordings load and save faster** — a recording of a million rows loads in 4 s instead of 21 s; CSV export takes 1.6 s instead of 8.6 s, `.qtdmm-rec` 3 s instead of 11 s, Excel 10 s instead of 18 s (measured: 4 values per row). The window used to freeze that long. The local time is now worked out once a minute instead of for every row, numbers are checked without a regular expression, and the ZIP inside `.qtdmm-rec`, `.xlsx` and `.ods` is packed a little faster (the files grow by up to about 1 %). The new start option `--load <file>` shows a recording at the start and says how long loading took.
- **Metex ME-21** — read at 2400 baud, as libsigrok has it, not 600.
- **Example script `diode_curve.py`** — stopped with a supply that shows no current, such as the simulated one, also with `--vmeter` and `--resistor`, where it needs none.
- **Translations reviewed** — German, Spanish, French and Polish: typing errors and texts left in English, one word for one thing, one form of address. In Spanish and French the load current of a Victron device was called charge current.
- **Emergency off: sure and honest** — the command to a real supply or generator waited behind other settings and could get lost while the device paused, yet *All outputs off* was shown. It goes before everything now, is repeated until the device confirms it, also after a lost connection, and only then *All outputs off* appears; a device that does not confirm it is named in red in the status line. It also stops scripts that run. A setting or an *on* that waited when the connection was lost is not sent any more when it is back. After it SCPI clients can neither switch outputs on nor start scripts until *Remote control locked* in the status line is clicked. A device closed, or connected anew with changed settings, waits for an output just switched off; over SCPI `QTDMM:DEVice:CLOSe` is refused until then. `*OPC?` after `QTDMM:OUTPut:ALL:OFF` waits for the confirmation too, and a supply connected anew with changed settings gets an "off" it had not confirmed again.
- **SCPI server: closed to web pages** — a page open in a browser on this computer could post commands to the SCPI server, also with *This computer only*. A connection that starts as an HTTP request is closed now before any of it is read as a command; the same in qtdmm-bridge.
- **SCPI server: limits** — at most 32 clients on the socket and 32 connections for VXI-11, questions wait while a client does not fetch its answers, and one message's answers stop at 16 MB; before, a single client could use up the memory or hold the window for many seconds. A channel named twice in a list, `(@1,1)`, is refused.
- **Import of a project** — unpacks one file after the other instead of the whole archive in memory, and refuses one that would unpack to far more than its size.
- **Project: opening a file** — a document opens as before; any other file, which may be a program, asks first.
- **CSV: names and notes are no formulas** — a name or note that begins with `=`, `+`, `-` or `@` gets an apostrophe before it in a CSV, as spreadsheets take it for a formula; QtDMM takes it away when it reads the file.
- **SCPI `QTDMM:DEVice:CLOSe`** — is refused while the device has a recording that is not saved, instead of throwing it away.
- **Files from others** — names and descriptions from a project, a bench or a script are shown as they are, never read as HTML; a bench brings no alarm sounds from files, only the built-in ones.
- **SCPI: an error queue per client** — one client's mistake no longer shows up at another's `SYST:ERR?`; a script measuring over SCPI stopped on an error another client had caused. `*STB?` follows the client's own queue.
- **SCPI `*IDN?` names QtDMM** — QtDMM's SCPI server answers `QtDMM,QtDMM,0,<version>`; it named the meter of the window before (`QtDMM,UNI-T UT61E,0,...`). The devices are listed by `INSTrument:CATalog?`. Another QtDMM read as a device (*QtDMM (remote)*) is recognised by the vendor field as before.
- **Reset in a graph's menu** — with two graphs showing different devices, Reset in the second one emptied the first; it now clears the readings of the devices that graph shows (a file it shows closes; a running recording still goes as a whole).
- **Needle meter: the scale fits the value** — a Victron's 13.23 V stood beyond a 0–10 V scale, a generator's scale jumped between 6 and 60 with its decimals; devices without ranges (generators, formulas, Victron, microcontroller boards) now get a scale that follows their values in 1-2-5 steps, and any meter whose value goes beyond its display count too. An end label that does not fit on the dial is left out instead of lying on the red zone.
- **Graph: values without a unit are drawn** — a value with readings but no unit (a microcontroller's numbers) got no axis and stayed invisible, only the overview strip showed it; such values now share an axis of their own.
- **Side plots and graph axes** — the heatmap counts each sample in the cell it is drawn in (it could be half a cell off) and its cells fill the axes; XY, histogram and heatmap keep their points when a reading without a number and unit comes; the histogram's crosshair gives the height of the bar under the mouse; the heatmap's colour scheme is saved in the workspace; a right axis on a narrow fixed range labels every tick (230.04 was left out); no light line at 0 in the XY diagram and histogram on dark designs (review R19-01, -02, -06, -08, -09, -11)
- **Project files** — a project ZIP can no longer write outside the new project folder (an entry like `Bench//home/…` passed the path check); a `project.qtdmm` broken by hand is left as it is instead of being overwritten with the description alone; CSV and QtDMM recording exports report a full disk instead of "written"; *Live in LabPlot* follows a recording beyond 2 million readings and says when its file cannot be written (review R19-03, -05, -07, -10)
- **Fixed layout: a window shown again gets a place** — a window hidden before a new one was added, or shown again after all windows had gone and a new one came, could end up without a cell, over another window, until the mode was changed (review R19-04)
- **Workspace: front panel size kept** — loading a workspace in the *Free* layout while its meters were connected put the front panels back to the automatic layout; their saved size and position are used now

### Meters

- **OWON VDS1022 PC oscilloscope** — through the SCPI server of OWON's PC software (port `TCPIP 127.0.0.1:5188`): peak to peak, frequency (the hardware counter), RMS, maximum, minimum and average of both channels. Tested with a VDS1022I, firmware V5.0.1. QtDMM starts OWON's software itself: from the device's menu in the sidebar, or on connecting when the software does not answer yet (*Start when connecting* in its settings); the command comes from the software's desktop entry or is typed there.
- **SCPI bench supplies over USB** — Rigol DP711/712, DP821A/831A/832(A), Keysight E36311A/12A/13A, Rohde & Schwarz HMC8041/42/43, NGE102B/103B, HMP2020/2030/4030/4040 over USBTMC: voltage, current and power of every output channel (up to 12 values on the HMP4040). Nothing is set and no SYST:REM sent, the keys stay usable. Their front panel sets voltage and current limit per channel, switches each output (ON with confirmation or ARM, in ALL OFF / Ctrl+Pause), the OVP threshold (Rigol: OCP too) and shows CV/CC (Rigol); every setting is read back. *Add device* puts the maker's models first for a USB-TMC instrument (by its USB vendor id) and the one its product name mentions on top. From libsigrok's scpi-pps, not tried on a device yet (*); protocol `ScpiPsu`.
- **Victron: all values, always** — a SmartShunt / BMV gives all seven of its values, a SmartSolar / BlueSolar MPPT six, a Phoenix Inverter four, to the graph, the recorder and the table; the settings choose only the main and the second value (the third and fourth choice is gone). New for the MPPT: the charging power (battery voltage × charging current). The PV voltage is not in Victron's Bluetooth broadcast. **Choose again:** a graph curve, panel, alarm or trigger on the third or fourth value of before (26.3 to 26.4.1) now shows another field; so does one on the values after the second when the second value is switched on or off. Assign such values again.
- **Up to 16 values per device** — the limit of four (main value and three more) is now 16; the Motech LPS-304/305 and GW Instek GPD give the power of each channel, the UNI-T UT325F the ambient temperature as fifth value; formula and generator nodes take up to 16 too.
- **PeakTech 2025 A** — support for the 6000-count handheld multimeter over its CP2102 USB serial cable (9600 8N1), with a dedicated `PeakTech2025A` protocol for the decimal field. Tested with the real meter on Windows; current ranges, DC millivolts and duty cycle have not yet been verified.
- **BTHome v2 over Bluetooth LE** — boards and sensors that broadcast BTHome (an ESP32 with ArduinoBLE and BtHomeV2Device, ESPHome, Shelly BLE sensors): *Add device* finds them under *Bluetooth* with what they send; their values in the order sent, up to four (temperature, humidity, pressure, illuminance, voltage, current, power, energy, CO2, VOC, PM, battery, counts, on/off states ...), no connection and no key. Encrypted advertisements are not read yet. The Bluetooth page of the handbook has a sketch for an ESP32. Model *BTHome v2 sensor*, protocol `BTHome`; tried with an ESP32.
- **USB-TMC instruments without sigrok-cli (Linux)** — new port type `USBTMC` for oscilloscopes, bench meters and generators that speak SCPI over USB: the kernel's `usbtmc` driver, one question at a time, the answer read within a second; *Add device* lists them under *Cable* with the maker and product, and says how to get access when the udev rule is missing. QtDMM's udev rule now also opens `/dev/usbtmc*` for the logged-in user. The protocol stays the model's (OWON SPM, OpenOSC; next the OWON SDS215S). macOS, Windows and FreeBSD: still through sigrok-cli.
- **OWON SPM series** — the power supply with a multimeter (SPM3051, SPM6053, SPM3103, SPM6103) over USB (SCPI): the output's voltage, current and power and the multimeter's reading (DC/AC volts and amps, resistance, continuity, diode, capacitance) as one device with four values; a tripped protection (OVP, OCP, over-temperature) in the status line. Read only, nothing is set. New kind of device *Power supply* with its own symbol. Made from OWON's programming manual, not tried on a device yet; protocol `OwonSPM`.
- **ZOYI ZT-703S with the OpenOSC firmware** — read over USB (the meter's CDC serial port, SCPI `SYST:DMM:RES?`): DC and AC volts, millivolts, amps and milliamps, resistance, continuity, diode, capacitance and type K temperature, with the digits of the meter's range, overload, "no number", HOLD and REL; protocol `OpenOSC`. Thanks to the issue's author for the captures (#603).
- **Graph menu shorter** — the right-click menu of a graph starts with what the click point means (note, cursors), then recording and picture; the switches and looks are under *Display*, pictures and files under *Output*; *Note now* is gone from the menu (N stays).
- **Graph in a narrow window** — the legend wraps into more lines instead of covering the time buttons, and the graph keeps a minimum width for its row of buttons: the automatic arrangement makes the instruments or the table narrower instead.
- **Battery on the display** — the LCD shows the meter's battery as a symbol with one bar (low), two (half full) or three (full); meters that only report a low battery (about 90 models, now also the UT61E and the UT60BT/UT61+/UT161 family) show it with one bar when low. UT381A, UT382A and UT325F send their level (0–5). The sidebar's tooltip names the level.
- **Microcontroller: only the values it sends** — the sidebar and the display show the values the board's lines bring, not always four; a label that is the unit (`A:`) names the value by what it measures (*Current (A)* instead of *A (A)*).
- **Microcontroller: a unit per value** — the device's settings list the values (with the names the board sent) and offer *Automatic*, a unit (V, A, Ω, °C, …) or *No unit* for each; a chosen unit takes the number as sent.
- **Microcontroller: the graph shows all its values** — an empty graph takes every value of a connected microcontroller, not only the main one, as the Arduino IDE's plotter does.
- **Microcontroller: a name that is a unit is the unit** — `V:3.31,A:0.12` from a sketch is now a voltage and a current (V, mA, kOhm, °C, %RH, … with SI prefixes; a single letter like `C` stays a name).
- **Microcontroller: the baud rate is yours** — the device's settings show the baud rate for this model, saved with the device (115200 by default; the list now goes up to 2000000); the other port settings stay fixed.
- **Find device knows microcontroller boards** — a board with its own USB (Arduino, Raspberry Pi Pico, ESP32 S2/S3/C3/C6, Adafruit, Teensy, Seeed, SparkFun, STM32) is listed as *Microcontroller board* with the microcontroller device first; at a CH340, CP210x or FTDI adapter the hint says it may be a meter's cable or a board.
- **Microcontroller (text lines)** — an Arduino, ESP32 or Pico sending its values over USB serial in the Arduino Serial Plotter's or Teleplot's format, told apart line by line; each name becomes a value, up to four; Teleplot units (`§V`), `|xy` as two values for the XY diagram. A new device kind *Microcontroller* with its own symbol, and a help page *Your own board* with example sketches.
- **UNI-T UT219PV clamp meter for photovoltaics over Bluetooth LE** (`*`, untried) — polled; main and second display as two values (V/A with Hz, DC V with DC A, inrush with peak current, °C with °F, …), OL, HOLD, ZERO. Keys SET, HOLD, MIN/MAX, LPF, ZERO and two new keys **INRUSH** and **A-HOLD** (auto hold); a save key pressed on the meter is answered as UNI-T's app does. From the notes decompiled from UNI-T's multimeter app; its stored readings are left out.
- **UNI-T UT117C multimeter over Bluetooth LE** (`*`, untried) — polled; AC/DC V and mV, Ω, continuity, diode, capacitance, LoZ, Hz, NCV (HI/LO), A and the clamp input; OL, HOLD, REL, low battery. Keys SELECT, RANGE/AUTO, REL, MIN/MAX, HOLD, LIGHT and a new key **LPF** (low-pass filter), greyed out in the functions where the meter ignores them. From the notes decompiled from UNI-T's multimeter app and libreble.
- **BSIDE ZT-5B, ZT-5BQ, ZT-300AB and BABATools AD900** (`*`, untried) — more brands of the ZOTEK Bluetooth LE family. The AD900's packet layout is unknown; QtDMM reads all four, so it does not suggest another model for it.
- **UNI-T UT325F four-channel thermocouple thermometer over Bluetooth LE** (`*`, untried) — T1 to T4 as four values named with their thermocouple type ("T1 (K)"), in °C, °F or K as the meter shows; OL, -OL, a missing probe without a value, MAX/MIN/AVG and HOLD; keys HOLD, MIN/MAX and UNIT. QtDMM switches the meter's live output on in its panel settings, keeping the rest. From the notes decompiled from UNI-T's iENV app; its 80000 stored readings, thermocouple setup and clock are left out.
- **UNI-T UT320i pipe clamp thermometer over Bluetooth LE** (`*`, untried) — both probes T1 and T2 as two values, in °C, °F or K as the meter shows; over and under range, a missing probe without a value. From the notes decompiled from UNI-T's iENV app; its 10000 stored readings, clock and settings are left out.
- **UNI-T UT382A luxmeter over Bluetooth LE** (`*`, untried) — lx or fc as the meter shows, MAX/MIN/AVG, the difference to a start value, the integral with the light exposure in lx·h as a second value, and the luminous intensity in cd once the meter reports the distance; overload, error and HOLD, with a HOLD key. New quantities *Light exposure* and *Luminous intensity*. From the notes decompiled from UNI-T's iENV app; zero calibration, timers, stored readings and the settings are left out. Not the UT382 with its cable.
- **UNI-T UT372D tachometer over Bluetooth LE** (`*`, untried) — RPM, Hz and revolutions (REV), with a measuring wheel its speed (m/min, in/min, ft/min) and length (m, in, ft); its four displays NOW, MAX, MIN and AVG as four values, HOLD and battery low; keys HOLD and unit. A new device kind *Tachometer* with its own symbol and capture steps, and the quantities *Linear speed* and *Length*. From the notes decompiled from UNI-T's iENV app.
- **UNI-T UT381A luxmeter over Bluetooth LE** (`*`, untried) — lx or fc as the meter shows, MAX/MIN/AVG, overload and HOLD, with a HOLD key; from the notes decompiled from UNI-T's iENV app. Colour correction, zero calibration and its 99 stored readings are left out.
- **UT61+: modes 0x16 and 0x17 as UNI-T's own software reads them** — frequency (Hz to MHz) and duty in %, not a clamp's AC A and DC A. No meter has sent either yet; a UT161D sends LoZ's Hz and duty as the usual Hz and duty modes.
- **UT171A/B/C read anew** — after dmm-tools re-read UNI-T's UT171C software from its frame handler (the earlier reading came from its database engine): the unit is the frame's own unit code (kΩ, µF, kHz ... as sent, no scaling by the range), the decimals and OL, -OL, dashes, LEAD, DISC, Lo and Hi come from byte 13, the flags from bytes 5 and 6 (HOLD, REL, Peak, AUTO, MAX/AVG/MIN), capacitance is mode 0x0B and the diode 0x0D, the aux display's value comes with its own unit, the square wave output shows frequency and duty. Keys as the software sends them: HOLD, RANGE, AUTO, REL (with the reading shown), MAX/MIN, Peak, Hz%. No UT171 has been read here or there yet.
- **dmm-tools sync (09.11.)** — what dmm-tools learned since 06.11.: the UT803 shows low battery and MAX/MIN, and hFE without a unit (was mA); the UT8802 reads its flags from frame byte 6 (as every uci.dll build does) and OL only from the status bit; the UT8803's lowest inductance range is µH (was mH); ZOTEK meters show OL only for the meter's 0L, other text as it is; a UT181A NaN without an overload bit is no reading (`?`); a UT61+ on a mode the table lacks shows its digits instead of looking dead; no PEAK key on the UT61B+ and UT161B, whose manual has none.
- **Damaged frames of meters without a checksum are no reading** — ES51922, ES51962, ES51986 and VC940: a function or range byte they do not know gave a valid 0, now the reading is a gap.
- **ES51962: the 4000 V range** — it was missing, its readings showed as overload.
- **ES51962: overload compared the wrong bytes** — digits from the first byte on, not the second.
- **dmm-tools sync (18.11.)** — what dmm-tools learned up to 17.11.: the UT61B+/D+/E+ and UT161 grey out HOLD in NCV, REL in continuity, diode, Hz, duty and NCV, and MIN/MAX there and in capacitance, where the meter ignores the key; a ZOTEK meter that sends another model's data says in the status bar which model to choose; the UT217A's AC A beside Hz in Hz/A is confirmed on a real meter with a clamped conductor (two more test frames); the OWON CMS061/UT217A and CMS101/UT217B show their manual's specifications in the *Data* tab.
- **dmm-tools sync (05.12.)** — what dmm-tools learned up to 04.12.: a UT161D on the UT-D09 cable went through every mode with dmm-tools, so it is listed without `*`; the UT61+ family greys out REL in °C, °F and LoZ V, where the meter ignores it (HOLD and MIN/MAX stay).
- **dmm-tools sync (21.11.)** — the UNI-T UT71A, UT71B and UT71C/D/E and the Voltcraft VC 920/940/960 show their manual's specifications in the *Data* tab; the other data sheets take dmm-tools' new wording. 23 frames captured on a real UT71D (over CH9325) are test vectors now: QtDMM already read them all as the meter showed, also the one frame that keeps the AC bit when the dial turns from AC mA to the 4–20 mA %.

### Platforms and build

- **Bluetooth LE on macOS** — the macOS build has it now; a device is known by the UUID macOS gives it, not by its address. All but the Brymen BM78xBT, whose login needs the address. Not tried with a real meter yet.
- **Qt Charts is no longer needed** — the graph draws with QCustomPlot (bundled) now, so building and packaging need one Qt module less (CMake, Arch PKGBUILD, RPM spec, Nix flake, INSTALL, the CI).
- **miniz from the system** — CMake option `QTDMM_SYSTEM_MINIZ=ON` builds with the distribution's miniz (Debian `libminiz-dev`) instead of the bundled copy, for packages that do not want bundled libraries. Off by default. `QTDMM_SYSTEM_QRCODEGEN=ON` does the same for qrcodegen (Debian `libqrcodegencpp-dev`).
- **Software centres know QtDMM's cables** — the AppStream metadata lists the USB cables and sensors of the udev rule as `modalias`, so GNOME Software, Discover and the like can suggest QtDMM when one is plugged in.

## v26.4.1 — Licences in Order (2026-11-23)

No new features and no changes to the program; 26.4 with the formal groundwork for distribution packages (Debian).

### Licensing

- **Every file states its copyright and licence** — QtDMM follows the [REUSE](https://reuse.software) specification: a SPDX header in each source file, `REUSE.toml` for data, images and the bundled libraries, the licence texts in `LICENSES/`, and a CI check (`reuse lint`) that keeps it that way.
- **Copyright holders named** — code that goes back to Matthias Toussaint's original keeps him as holder; the Brymen decoders ported from libsigrok name the libsigrok authors.
- **AUTHORS up to date** — it says who "The QtDMM developers" in the copyright notices are, and that parts of the code since 2025 are written with AI assistance.
- **Source tarball without the manufacturers' datasheets** — the PDFs in `docs/protocols/sources/` stay in the repository but are no longer in the release tarball, which is now free of documents without a free licence.
- **AppStream** — the project licence lists all licences of the code (GPL-3.0-or-later, LGPL-3.0-or-later, MIT, Unlicense).

## v26.4 — Many Meters, One Bench (2026-11-22)

Changes after rc1; the release candidate below lists everything new before.

### Bug fixes

- **Windows in Fixed mode come back to their place** — windows that left the arrangement one after the other came back swapped, because each place only knew its neighbour, which could be gone too. The arrangement is now kept as a whole until it is changed.
- **A bench from before 26.4 keeps its values** — a view of an older file showed the main value of a meter connected again instead of the value chosen there.
- **The Flatpak reads and writes in your home folder** — files saved without a dialog (`QTDMM:RECord:SAVE` into Documents/QtDMM), benches and recent files by their path stayed inside the sandbox and were lost.

## v26.4-rc1 — Many Meters, One Bench (2026-11-08)

### Multi-meter core

- **Readings take their time from when their bytes came in** — not from when they were decoded, so frames read together share one time and meters read side by side drift less against each other.
- **sigrok meters start and stop without holding up the program** — and when sigrok-cli fails to start or exits, the status bar says why (its own message) and QtDMM connects again, instead of a timeout without reason.
- **More meters in one QtDMM** — entries of My devices connect in the same QtDMM: `--connect <id>` at start (repeatable; `--also <id>` still works), or over SCPI `QTDMM:DEVice:OPEN "<id>"`, `QTDMM:DEVice:CLOSe` and `QTDMM:DEVice:CATalog?`.
- **SCPI chooses the meter with `INSTrument`** — `INSTrument:CATalog?` names the meters of the program (the My devices name in upper case), `INSTrument <name>` or `INSTrument:NSELect <n>` chooses one, and `READ?`, `CALC`, `QTDMM:` and the other commands go to it. The first meter is chosen at start, so existing clients see no change. The network services run once per program.
- **They record together** — one recording (Record, trigger, start time or SCPI) records all meters connected on the same time base and stops them together; `INITiate`/`ABORt` on one of them starts and stops them all. `QTDMM:RECord:SAVE "<file>"[,RAW]` saves the chosen meter's recording into `Documents/QtDMM` (file name only, never overwrites).
- **Calculated values read the meters of the program** — by their My devices name (`UT61E Bench` is `ut61e_bench`). A formula without variables (the Simulated meter, a formula of `t`) needs no other meter.
- **The recording trigger can watch another value** — on the Recording page, a meter with more than one value chooses which value the rising/falling threshold watches, e.g. record the voltage when the current crosses 5 A.
- **Connect instead of instances** — *Use* in the context menu of My devices, **Connect** in a device's info or on the last page of Add device, or dragging it onto **Bench** connects a device in the same QtDMM; the sidebar node **Bench** lists them with their readings and closes them. One QtDMM no longer starts others: the node **Instances**, *In a new window*, renaming and deleting instances, *All instances* for Record and the shared memory between QtDMMs are gone. A calculated value reads the open devices only.
- **Views show values of every meter connected** — a value of a meter in the window layout (the graph's values, `Windows/meter-value=0@device:<id>` and the like) now shows that meter's readings: the display, the needle meter and the Poincaré plot follow it, the graph draws it from that meter's recording as a curve of its own, on the left axis in its unit or on the right one while that is free, the meter's name in the legend. While that meter is not connected the view shows no value and keeps the choice.
- **A front panel for each device** — every meter connected gets its own front panel (LCD and keys) as a window next to the needle meter, all alike; **LCD** (Ctrl+1) shows and hides all of them, the X of one only hides it, the meter stays connected. In **Bench** a double click or *Show front panel* brings a panel back, *Connect*/*Disconnect* switches one. The window layout remembers the meters connected and connects them again at the next start. The needle meter takes the scale of the meter whose value it shows.
- **Values of every open device in every view** — the sidebar lists the values of each open device (a device with one value has the menu in its row, *Value*); the value menu puts any of them on its device's front panel, in the graph on the left or right axis, on the needle meter, the Poincaré plot or in the readings table. **Sources...** in the context menus of the graph, the table, the needle meter and the Poincaré plot ticks the values a view shows (with more than one device open). The readings table lists several devices' readings in time order with a *Device* column, also when copied or exported. A newly opened device changes no view by itself. The active device now changes only with a click on a front panel.
- **Alarms and PASS/FAIL test for every open device** — they belong to the device now and are kept with its entry in My devices (also when set over SCPI), not with the window; the window's alarms from before move into the entry of its device at the first start. Every front panel takes its own device's alarm and PASS/FAIL colours; *PASS/FAIL test*, *Limits...* and *Alarms...* are in the context menu of each front panel and of each row under **Bench**, *New alarm...* and *Limits...* in the value menu. **Settings → Alarms** chooses the device at the top. One banner shows the alarms of all devices with the device's name in front, and *Acknowledge* acknowledges them all; each alarm keeps its own sound.
- **Record and export with every open device** — *Record* records all open devices on one time base; *Start recording* in the graph's context menu only the devices whose values the graph shows. *Export* names every column after its device, the graph's first device too (`Sim A: value;Sim A: unit;Sim A: status`, then `Sim B: value` ..., `Sim B: limit`), on the same grid or with every reading; *Import* shows the other devices as curves of their own and still reads files without the names. `QTDMM:RECord:SAVE` at the meter that led the recording writes the devices that recorded with it too.
- **The min/max band moves with the curve** — it lagged behind the curve and flickered while Live ran on between the readings, and stood still after *Disconnect*; its columns now count from the start, so moving on does not cut them anew.
- **The graph's left axis can belong to another device** — with none of the graph's device's values on the left axis, the first value of another device there takes over the overview strip, the reference line, the cursor levels, the window statistics and its device's PASS/FAIL band. The graph still draws at most two units, one per axis.
- **Workspaces keep the whole set-up** — a bench now has a name, a description and a picture of the windows, and keeps the devices connected (with a copy of their entries in My devices, alarms and PASS/FAIL test) besides the layout and the values of the views. Loading one switches to its devices and closes the others; a device missing in My devices is added back from the file. The name of the bench in use stands at the right of the sidebar's **Saved benches** node, the list shows the names, the tooltip description and picture. The file is JSON now (version 2); benches saved before are still read.
- **Sidebar: "My devices" folded at the start** — the devices in use are under **Bench**; unfold My devices to take out another.
- **One QtDMM per settings file** — a second start with the same `--config-id` says that one runs already (process number) and stops; another `--config-id` runs on its own, without a link.
- **A meter no longer stays faded between its readings** — after a burst of held-up readings the display of a slow meter blinked for good, and a meter slower than one reading in 3 s never learned its rhythm. Two long gaps in a row now count as the rhythm.

### Devices

- **VC-880, VC650BT: the setup screen is no reading** — a number in the menu counted as a measurement in the function's unit, and an OL there as an overload.
- **UT363BT is an anemometer** — it was listed as an air quality meter.
- **UT363BT, UT383BT: data sheets** — ranges, resolution and accuracy from their manuals in the Data tab.
- **TFA AIRCO2NTROL: humidity in %RH** — like the hygrometers; it showed a plain %.
- **Brymen BM78xBT: OL by its text code is an overload** — it was a gap, without the overload alarm.
- **Damaged frames no longer read 0** — on protocols without a checksum a disturbed digit gave a valid 0 in the graph and the recording; it is a gap now.
- **UNI-T UT171: small and large values no longer read OL** — 4.7 nF or 12.345 MHz came with an exponent, and its letter counted as overload.
- **UT71, UT804, VC 920/940/960, Tenma 72-7732: overload no longer reads 0** — OL, HI and LO came out as a valid 0 with odd characters on the LCD, in the graph and in exports. Now OL and HI are overloads, LO of the 4-20 mA loop is no reading. Four digit ranges lost their value the same way.
- **UNI-T UT363BT and UT383BT, TFA AIRCO2NTROL Mini confirmed** — tried on the meters, no longer marked with `*`.
- **AOPUTTRIVER AP-570C-APP no longer marked as untried** — it is the HoldPeak HP-570C-APP under another name, which a user confirmed in 26.3.
- **USB-HID cables keep their udev link** — Add device's search and the saving of a device now take the link in `/dev/qtdmm/` (UT-D04 and similar cables, the TFA CO2 monitor) instead of `/dev/hidrawN`, which changes with every plug; a serial adapter found is saved under `/dev/serial/by-id/` as before. An entry saved with `/dev/hidrawN` gets the link when Add device finds it again.
- **UNI-T UT61E+ and UT161E: AC readings show as AC** — they showed as DC (V AC, mV AC, µA/mA/A AC, LoZ, LPF): the function says AC or DC, not the flag QtDMM read, which real meters set only in the alternating AC+DC position. Found with frames of a real UT61E+ and UT161E (captured for dmm-tools), now test vectors. The UT161 series also on the UT-D09 USB cable; UT61E+ and UT161E on the cable without `*`. An NCV bar or other text is no reading, not 0.
- **Brymen BM525s and BM827s confirmed, also as Minipa ET-2615A and ET-2517A** — frames of real meters (captured for dmm-tools by a user, issues #35 and #36) are now test vectors. With them: AC+DC readings show as AC+DC (they showed DC), °F temperatures in °F, and a display of dashes (no thermocouple, during a range or function change), a lone point or "Auto" (AutoCheck waiting) shows as no reading instead of being dropped.
- **UNI-T UT217A (OWON CMS061) confirmed** — 20 frames of a real meter whose readings its display confirmed (captured for dmm-tools by a user, issue #45) are now test vectors. With them: the NCV field strength (EF, one to four dashes) shows as such; the meter sends it with one decimal and it showed as 0.4.
- **Brymen BM788BT and BM787BT** — over their built-in Bluetooth LE: QtDMM logs in with the default password 0000, as Brymen's protocol asks, and reads the main value with AUTO, HOLD, REL, MIN/MAX/AVG and CREST, the meter's texts (EF level, InEr, Auto) and OL. No remote keys; low battery not read. After dmm-tools' protocol work (A. Cellerier, GPL-3.0-or-later) from Brymen's published protocol; not tried here (*).
- **EEVblog 121GW** — over its built-in Bluetooth LE (hold 1ms PEAK until BT shows): the main reading with AUTO, HOLD, REL, MIN/MAX/AVG, 1 ms peak, the 1 kHz filter and low battery, and the secondary display (frequency, internal temperature, battery, burden voltage, dBm; in the VA modes voltage and current each as their own value); keys RANGE, HOLD, REL, 1ms PEAK, MODE, MIN/MAX and light. Bluetooth meters whose characteristic only indicates are now subscribed with indications. After dmm-tools' protocol work (A. Cellerier, GPL-3.0-or-later) from EEVblog's packet documents and apps, checked against two packets of real meters; not tried here (*).
- **UNI-T UT8802/UT8802N and UT8803/UT8803E/UT8803N bench meters** — over their built-in USB port (CP2110), streamed without a command: the main reading with HOLD, REL, MIN/MAX and manual range; the UT8803 also inductance, Q, ESR and D. Find device lists them with the UT-D09 cable's chip. After dmm-tools' protocol work (A. Cellerier, GPL-3.0-or-later) from UNI-T's UCI SDK; no meter read there or here yet (*).
- **UNI-T UT171A, UT171B and UT171C** — over the UT-D09 USB cable (CP2110 or CH9329), the UT171B/C also over the UT-D07B Bluetooth adapter: QtDMM starts the meter's stream (SETUP > Communication must be ON) and reads the main value with HOLD, manual range and low battery, beside V AC the frequency; NCV as a level. No remote keys. After dmm-tools' protocol work (A. Cellerier, GPL-3.0-or-later) from UNI-T's software; no meter read there or here yet (*).
- **Voltcraft VC-880, VC650BT and VC-890** — over their CP2110 USB cable (press the meter's PC key): the main reading with HOLD, REL, MIN/MAX/AVG and manual range, and the keys RANGE, AUTO, REL, MAX/MIN/AVG, HOLD, light and SHIFT/SETUP; the VC-890 is polled. Find device lists them with the cable. After dmm-tools' protocol work (A. Cellerier, GPL-3.0-or-later) from Voltcraft's software; not tried on a meter (*).
- **UNI-T UT181A** — over the UT-D09 USB cable (CP2110 or CH9329) or the UT-D07B Bluetooth adapter: QtDMM switches the meter's stream on (SETUP > Communication must be ON) and reads the main value, both sub-displays (Hz and period, the AC and DC parts of AC+DC, the second thermocouple, dBm's voltage), REL with reference and absolute value, MIN/MAX with maximum, minimum and average, and PEAK; keys HOLD, REL, MAX/MIN and AUTO. After dmm-tools' protocol work (A. Cellerier, GPL-3.0-or-later) and its frames from two meters; not tried here (*).
- **OWON's 15-byte Bluetooth meters** — OWON CMS101 and CMS061 clamps (UNI-T UT217B/A), OW65B, OW67B and OW69B, Voltcraft VC871, VC891, VC915 and VC925 PV, with the sub-display as second value, power, energy, 4-20 mA, AC+DC, motor, solar and high-voltage functions, and the keys of OWON's app; Add device tells them by their model code. Also the OWON B33. After dmm-tools' protocol work (A. Cellerier, GPL-3.0-or-later); not tried on a meter yet (*).
- **OWON meters over Bluetooth LE** — tried on the CM2100B clamp (all keys and ranges); the B33T+, B35T+, B41T+, OW16B, OW18B and OW18E are built much the same but not tried yet. All of them with OL, NCV, HOLD, REL, MIN/MAX and low battery, and the keys of OWON's app under the display. Add device asks the meter which model it is.

### GUI

- **A file loaded without a device is shown** — the start page covered the graph and the view buttons were grey.
- **`--debug` with several devices** — each frame line now says when and from which device, and `--debug-device <id>` prints the frames of that device only.
- **Drag values onto the views** — a value dragged out of the sidebar becomes the value of the needle meter or Poincaré plot it is dropped on, a curve of the graph, a column of the readings table, or the big line of its own device's front panel; on the free area it offers a new needle meter, a new Poincaré plot or the graph. An entry of My devices dragged onto the windows connects it.
- **More than one Poincaré plot** — **Add Poincaré plot** in the menu (or a plot's right-click menu, or *New Poincaré plot* in the value menu of the sidebar) opens another one with its own value, in the column next to the graph; closing an added one removes it, the window layout keeps them (`Windows/poincares`, `poincare-<n>-value`).
- **Bench: where each value is shown** — at the end of a value's row in the sidebar, marks show where it is: a stroke in its curve's colour (instead of a dot like the states), the symbols of its front panel, of the needle meters and the Poincaré plots with it; a click frames those windows for a moment. The rows name the values as the graph's legend (*Voltage DC*, the number in the tooltip), the readings have a column of fixed width with tabular digits so the names stay put, a device's own row shows its reading only while its values are folded, and temperatures read °C as on the displays. *Info and settings...* is in the context menu of a device under Bench too.
- **Terms: Bench and needle meter** — the sidebar node *Connected devices* and the workspaces are now the **Bench** (*Save bench...*, *Load bench...*, *Recent benches*, the node **Saved benches**); the analog meter is the **needle meter**. Bench files keep their suffix `.qtdmm-workspace`, settings and window layouts stay as they are.
- **Limits & alarms in one submenu** — the front panel's right-click menu has *PASS/FAIL test*, *Limits...* and *Alarms...* under **Limits & alarms**.
- **Name plates like on an instrument** — the frame of a front panel and a needle meter shows the manufacturer bold on the left and the model on the right, in capitals; a name given in My devices stays whole. Too narrow for both, the manufacturer goes first; the lettering grows with the panel up to the size of the sidebar's text.
- **A new needle meter or Poincaré plot asks for its value** — *Add needle meter* and *Add Poincaré plot* in the menu open **Sources...** first; *Cancel* adds none instead of a half empty meter.
- **Simulated meter: every chosen value on the display** — with two or more values (*Values* on its page) the front panel took only the first: the others could not become its big line (sidebar *LCD ▸ Main value*, dragging) and stayed off the small line. The display now has the values chosen, as do SCPI and the value menus.
- **The needle meter and the Poincaré plot choose their value themselves** — **Sources...** in their right-click menu, now also with one device connected. The value menu of the sidebar no longer has *Needle meter* and *Poincaré plot*; it opens a **New needle meter** for the value instead. The main menu has *Arrange* only while the toolbar (with its own Arrange button) is hidden, and no longer the graph's zoom and copy entries (they stay on the graph and keep their keys).
- **Every view says where its value comes from** — the front panel and the needle meter have the device's name on their frame like the model name on an instrument, the Poincaré plot names it above the plot; a device renamed in My devices takes the new name there and under Bench. Until a value comes in, the views say why instead of showing empty digits (*Connecting ...*, *No data*, *Not connected*), and a connected device without readings gets a grey dot and the same in short in the sidebar.
- **More than one needle meter** — **Add needle meter** in the menu (or in a needle meter's right-click menu) opens another needle meter window, each with its own value of any connected device and its own style; the value menu then has **Needle meter ▸** with one entry per window. Closing an added one removes it; the window layout keeps them. *Meter style* in the right-click menu now applies to that meter only, the *Appearance* page sets it for all.
- **A third axis in the graph** — a third unit gets an axis of its own outside the right one (a voltage left, a temperature right, a frequency on the third), automatically or chosen in the value menu (**Graph ▸ Third axis**); the right axes' titles are in the colour of their curves. A value pushed off the right axis moves to the third one when it is free.
- **OWON, EEVblog, Minipa and AOPUTTRIVER meters get their own colours in the device pictures** — they showed the grey generic symbol.
- **New designs: Light Metal and Dark Metal** — the digital display, the needle meter and the table stand on brushed metal, light or dark; the sidebar is light grey or near black, everything else (bench, graph, Poincaré plot) is as in Light or Dark. In the Design menu and on the Appearance page of the Preferences.
- **The window has no device of its own** — My devices is the cupboard, *Use* takes a device out (its dot shows it), *Remove from bench* or dragging it back puts it away; every device connected is alike, with its front panel, recording, alarms and SCPI name. Without a device the window shows **Add device** and **Connect a device from My devices**. The device settings are in each device's info (Shift+F8: the one chosen in the sidebar); the window's settings no longer hold a meter.
- **Views go by their values** — the graph draws from the store of the device of its first value (without any an empty one); the readings table lists the devices it is given, all connected when none is chosen; an empty view takes the device connected. The window keeps the graph's and the table's choice with the devices (`Windows/graph-values`, `Windows/table-devices`), the needle meter's and the Poincaré plot's value with its device; the keys from before are still read.
- **The recording belongs to all connected devices** — *Record*, the graph's menu, an alarm's program and SCPI `INIT` start one recording of the session; the device of the value the start threshold watches leads it (threshold, clock time, length), the others start and stop with it on one time base. The threshold can now watch a value of any connected device (Recording page). A recording keeps its lead until it ends; closing that device ends it for all.
- **Bench: the curve colour of a device with one value** — its row shows the colour of its curve after the green dot while the graph draws it, as the rows of the values of a device with several do.
- **Export writes the whole recording** — *Export* (Ctrl+E) of a recording writes every device that recorded with all its values, as `QTDMM:RECord:SAVE` does, not only the values the graph shows; while live or for a file viewed it writes what the graph has.
- **LCD colours per display** — the colours of all digital displays are now chosen on the Appearance page (*LCD colours*, with the tint for *Custom* below); a display's right-click menu gives that display colours of its own, until *As in the settings* or until its device is closed. The bench keeps them (`Windows/panel-<id>-lcd`). Changing the tint no longer switches the colours to *Custom* by itself.
- **Add device: Connect or Save only** — the last page asks whether to connect the device at once or only keep it in My devices, instead of "in this window" or "beside it"; it is there for an empty window too.
- **Bench: a disconnected one says so** — grey, with "disconnected" instead of its last reading.
- **My devices: a click no longer switches** — a click on a device in the sidebar does nothing; *Use* in its context menu (formerly *Open beside*), greyed while it is on the bench, or the new button **Connect** at the bottom left of its info (double click) connects it.
- **Dark Metal is the default design** — for a new installation; a design chosen before stays.
- **Recent benches** — the benches loaded or saved last, in **Arrange** > **Recent benches** and in the node **Saved benches** at the top of the sidebar (folded at the start, hidden while empty; a double click loads one). Shared by all windows; how many is set on the Appearance page (10 by default).
- **Alarm sounds** — instead of the Beep box an alarm chooses its sound: none, the system's beep, Warning, High, Low, Critical, OK or a WAV file of your own, with a button to try it. It plays once, while the alarm is raised, or a number of times while it is raised, a second apart; Acknowledge ends it. Optionally "OK" sounds when the alarm clears. Alarms with Beep keep the system's beep.
- **PASS/FAIL limit test** — in the display's right-click menu: nominal ± percent, nominal ± amount, or lower and upper limit (**= reading** takes the value shown as the nominal). The display grows a column with PASS or FAIL, HI or LO and the deviation in percent, and turns green or red; optionally a sound for HI, for LO and for PASS, each repeated while the verdict stays if wanted. The verdict is recorded: a column *Limit* in the readings table and `limit` in the CSV and spreadsheet exports. The graph draws the limits as green lines with a faint band between, the needle meter a light green band on its arc in place of the red zone, and the status line counts PASS and FAIL (reset with min/max). Over SCPI as on Keysight's bench meters: `CALCulate:LIMit[:STATe]`, `:LOWer`, `:UPPer`, `:CLEar` (also `CALCulate:FUNCtion LIMit` + `CALCulate:STATe`), FAIL LO/HI in bits 11/12 of `STATus:QUEStionable?`, and `QTDMM:LIMit:VERDict?` / `:COUNt?`. qtdmm-mcp: `limit_test`, and with `--allow-control` `set_limit_test` and `clear_limit_count`.
- **Silver is now called Light** — and the designs are named Light, Dark, Light Metal and Dark Metal in every language; the saved choice stays.
- **First steps** — the first start opens an 800×600 window (at most 84 % of the screen) that the views fill; without a device the status line is empty, a device connected says how (`UT61E: connected (USB)`, the port in the tooltip), and the tooltip of the time (`0:26 / 8:20 - Live`) says what the numbers are. Showing or hiding the sidebar widens or narrows the window by its width, so the views keep their arrangement (maximized they share the room). The graph's automatic axis now fits the data closely for a new installation (**Include zero line** in Settings → Graph brings zero back; a setting saved before stays). Add device shows the picture of a meter it recognises at a port, and the link in the warning about unconfirmed settings takes the design's link colour.
- **The LCD after the kind of meter** — a front panel shows only the annunciators the meter's own display has (a thermometer HOLD, MAX and MIN, a Victron device none) and the bar graph only for multimeters and clamp meters; their room stays, so the panels line up. An annunciator a reading lights shows anyway.
- **Graph: no leftovers after an axis change** — switching a value to another axis or off left old labels at the time axis and beside the right axes, and a piece of curve between them, until the next full repaint. The sidebar's reading column is a little wider, so "387.58 mA DC" is no longer cut.
- **Needle meter: MIN and MAX always with their unit** — the unit stood there only for a value from another range, so 0.4148 on a mV scale could be read as volts.
- **Toolbar: calmer view buttons** — without a device they are greyed out and no longer look switched on, the arrow looks the same whether the view is shown or not. The menu lists the views in the toolbar's order; the shortcuts stay.
- **A log for reports** — **Log...** in the menu opens a window beside the others with what QtDMM did: errors, connection states and the program's messages, with time, scope, level and message. The levels to show, a search with previous and next, and **Export...** as `qtdmm-<date>.log` to attach to a report. It keeps the last 10 000 lines.
- **Add device: the first line of a find in bold** — it reads better.
- **Values... at the front panel** — the context menu of a device's front panel chooses which of its values the LCD shows big and on the small line, all places at once; a value chosen for a second place swaps with the one there.
- **A shorter toolbar** — eleven buttons instead of seventeen: Add device, Devices, Connect, Reset, the views, Arrange and the menu. Record, Live, Clear, Export, Import and Print moved to the graph's right-click menu and keep their keys; Record is in the menu too, as it records the whole bench. A view's button shows or hides all views of its kind (with no value chosen it asks for one first), the arrow beside it lists the windows to tick, the front panels by device, and *New...* opens another needle meter or Poincaré plot, instead of the entries *Add needle meter* and *Add Poincaré plot* in the menu.
- **No active device any more** — **Connect** (F3) and **Reset** (F4) in the toolbar act on the whole bench: Connect stays pressed while one device is connected and then disconnects them all; one device alone connects or disconnects by its context menu. No device is bold on the bench, the status line has no "Active: …" and no PASS/FAIL count (the front panel's tooltip has it). Shift+F8 opens the settings of the device chosen in the sidebar. On the empty start, **Connect a device from My devices** lists the entries and connects the one chosen. In My devices a device on the bench stays bold while it is disconnected.
- **A calmer sidebar** — **Bench** shows no readings and no states any more (they flickered and ran long; the front panels have them), only each device's dot and a row for each value, also for a single one: its name with the unit and the marks of where it is shown, one symbol per kind of view, the tooltip naming the windows; its rows sit one step in from their device. A double click on a value row shows the front panel. **My devices** shows each device's picture without a dot, bold while it is on the bench. **Saved benches** is now **Recent benches**: a star makes one a favourite (first, never dropped, not counted), and the node's own menu loads or saves a bench; the bench in use is named after **Bench** (*Bench · Lab*). *Show front panel* comes first in a device's menu, and a view's menu says **Hide view** instead of *Hide window*. Context menus stand out from the sidebar and the windows in every design: a background a step lighter (dark designs) or darker (light ones) and a frame.
- **Adding or closing a device no longer freezes the program** — with many readings the table was filled again row by row, and the program stood still for up to half a minute, a gap in all recordings. Now it takes a fraction of a second.
- **Needle meter for sound levels and humidity** — sound levels scaled to 1000 dB and the needle stayed at the left, they now end at 130 dB; %RH is always 0 to 100.
- **Fixed arrangement keeps its layout** — closing a device or changing its settings threw the whole layout away, and a device added again landed below everything. A window that returns now gets its place back, and a new one stands beside its kind.
- **Benches saved before 26.4** — loading one with a meter connected left the graph empty; it now shows that meter.
- **Clearer names** — in My devices **Use** instead of Connect, on the bench **Remove from bench** instead of Close, and **LCD** instead of Display in the toolbar and the menu.
- **A calmer overview strip** — the last digit of a steady value no longer fills the strip below the graph as a square wave: its scale spans at least 2 % of the value. It also moves in small steps instead of with every reading, so the strip stands still in between.

### Please note when updating from 26.3

- **The window's meter becomes one of My devices.** The device a window used is connected at the first start like the others, with the alarms set up for the window; a meter set up in the window alone (*Manual* settings, no entry) becomes an entry named after its model (*Meter* for Manual), or takes the entry at its place with its model. The window's settings keep no meter keys any more. The big display is gone: each device has its front panel.
- **Instances are gone, and they are not taken over.** The settings files of other instances (`QtDMM_<id>.conf`) stay where they are and are not read. Add their devices again with *Add device* (their alarms and PASS/FAIL test do not come along) and connect them; *Save bench* keeps such a set-up. `--config-id <id>` still starts an old instance as a QtDMM of its own, without a link to the others. A Victron with more than four values at once took two instances; four are the most now.
- **SCPI:** `QTDMM:INSTances?` is gone (error -113), and with it the qtdmm-mcp tool `instances`; `INSTrument:CATalog?` names the meters of the program.

### Platforms and build

- **The Linux AppImage brings Qt 6.8.3** — instead of Ubuntu's Qt 6.4.2. It is built on Ubuntu 26.04 now and needs glibc 2.43 or newer; on older systems take the Flatpak.
- **`compile.sh` builds with another Qt** — `QTDMM_QT_DIR=<Qt directory> ./compile.sh`; CMake prints the Qt version it found.
- **Qt Multimedia for sound and video** — built in when found (`QTDMM_WITH_MULTIMEDIA`, for the alarm sounds; without it every sound is the system's beep); the Flatpak may play sound.

## v26.3 — Design and Victron Fixes (2026-10-28)

Changes after rc1; the release candidate below lists everything new before.

### Devices

- **HoldPeak HP-570C-APP confirmed** — tried by a user: it is found, connects and shows readings; no longer marked as untried (the AOPUTTRIVER AP-570C-APP twin still is).

### Bug fixes

- **A design chosen in the menu stays** — OK in the Preferences afterwards, for whatever else, set the design shown there before again. Quitting did the same.
- **System after another design** — the device sidebar now and then kept the last design's colours, and its grey entries (services, stopped instances) kept them until they changed.
- **A Victron device chosen in the sidebar shows its own values** — taken over straight after another Victron model (SmartShunt, then SmartSolar MPPT), it showed the values of the one before mapped onto its own (the voltage twice, an empty third value) until another kind of meter was chosen in between.
- **The window dividers no longer react through a dialog** — over the Preferences (or another dialog of a window) lying on top of a divider, the mouse showed the split cursor and could drag the divider; Ctrl+drag in such a dialog moved the window below it.
- **Silver: the keys under the display stand on its background** — the gradient covered only the digits, the key bar below showed the plain window colour.

## v26.3-rc1 — Multi-Value Meters, Time Cursors and Flatpak (2026-10-25)

Keys of your own, a hideable toolbar, alarm colours on the displays, time cursors and an overview in the graph, meters with up to four values (a sidebar row for each), and a much larger SCPI server (channels, VXI-11). New Bluetooth meters from UNI-T, APPA, ZOTEK and HoldPeak; a Flatpak joins the release files.

### Devices

- **UNI-T UT202BT clamp meter over Bluetooth LE** — with its V~, A~ (held: inrush), Ω and NCV/PEAK keys under the display; `QTDMM:KEY` knows these function keys as well.
- **UNI-T iENV meters over Bluetooth LE** — UT333BT (humidity + temperature, tried), UT353BT (sound level, tried), UT363BT (wind speed + temperature) and UT383BT (light); the models not tried yet are marked with `*`. Their keys under the display: HOLD, MAX and MIN (UT363BT: AVG), the unit of the main value, °C/°F, FAST/SLOW, as each meter has them. The meter sends its value in °C, m/s and lx, QtDMM shows it in the unit set on the meter.
- **APPA meters over Bluetooth LE (not tried with a real meter yet)** — the S0–S3, 155B–158B, the 170B clamps, A17N, sFlex, 208B and 506B, and the BENNING, KPS, MEGGER, METRAVI, RS PRO and Sefram meters built on them; found by the name they advertise, as their Bluetooth service is a common one.
- **ZOTEK Bluetooth meters (not tried with a real meter yet)** — ZT-5B, ZT-5BQ, ZT-300AB and ZT-5566SE, sold also as ZOYI, BSIDE and ANENG (V05B, ST207, AN9002, AN999S), with the keys of ZOTEK's app. They all advertise as "Bluetooth DMM": Add device listens to the meter found and chooses the model its first reading names.
- **HoldPeak HP-570C-APP clamp over Bluetooth LE** — also sold as AOPUTTRIVER AP-570C-APP; the FS9721 frame of the HP-90EPC, found by its service 0xFFB0, by its manufacturer data (company 0xFFAC) and by its name "FS9721-LP3". From the maker's app, not tried on a meter yet. The FS9721 meters (VC 820, UT60E, HP-90EPC, ...) show REL and the low battery symbol.
- **New units: m/s (wind speed), %RH (relative humidity), dBA and dBC (sound level)** — no longer read as milli-"/s" or unknown.
- **Meters that show dashes or a fault word instead of a number** — "----" (APPA), "--" (Victron's time to go while charging) and ZOTEK's NCV dashes are no value: a gap, not an overload, in the CSV `none`. "FUSE", "Er", "PROBE", "BATT" (APPA) are a fault: the display shows the word, the status line says it, a red mark where it began, in the CSV `fault`. APPA's dashes and fault words gave no reading at all before.
- **Benetech GM1020 shows its temperature as second value** — it came along, but only SCPI had it.
- **Tenma 72-1016 has no second value any more** — it was the copy of the main value the meter sends with every reading.

### Display and windows

- **Keys of your own** — the new settings page Keyboard lists the commands of the main window with their key and the default; a key can be changed, taken away or set back, a key in use is taken from the other command after a question. One set for all instances (`shortcuts.conf`), a running instance takes a change over at once.
- **Hide toolbar (Ctrl+M)** — in the menu and the right-click menu of the windows: the toolbar goes away for more room, the same key brings it back (a note says so, until "Do not show this again"); the workspace keeps it. The menu moves from Ctrl+M to F7. The toolbar also comes back with the small arrow at the right end of the status line, always there.
- **Alarms colour the displays** — while an alarm is raised, the display and the analog meter take its colour (the LCD's face, light or dark digits for contrast; a third of it in the meter's dial), also after Acknowledge until the reading is back; with several alarms the one raised last. A switch per alarm (on by default), and "Coloured displays blink" on the Alarms page (off by default).
- **MAX, MIN and AVG light on the display** — when the meter shows its own maximum, minimum or average (UNI-T iENV, APPA); a "P" before MAX and MIN for the peak values (UT202BT); the AVG of APPA meters was lost on the way to the keys and the display.
- **Window menus tidied** — "Title bar" and "Hide toolbar" are gone from the window menus (the title bars stay in Arrange, F10); the graph and the readings table have "Hide window" first in their menus as the other windows.
- **Status line without a readings dot** — the dot of the device in My devices blinks with the readings instead. Readings table: "Clear table" instead of "Clear" (it looked like it deleted a row).
- **Design Silver: the area behind the windows is a plain grey** — its gradient showed as stripes across it.
- **Dark design** — empty check boxes have a light edge, in menus too; links in a light blue (the help, the device info).
- **Analog meter: MIN/MAX of the value the needle shows** — on another value than the display's it showed "—".
- **Axis, table and statistics write the units as the display does** — °C instead of C, kΩ instead of kOhm (the Brymen BM869s with two temperatures showed "[C]").
- **Units of their own take no SI prefix** — the graph's axis, the reference line, the cursors, the Poincaré plot, the readings table, the sidebar and the export write 1500 ppm, not 1.5 kppm (also %RH, m/s, dBA, cosφ).

### Multi-value meters

- **Up to four values per meter** — the main one and three more; the display's small line shows two, any of them can be the big one. The Metex M-3850D and its relatives keep all four lines they send; the views' value menus, the alarms and SCPI (`@4`) offer the fourth. A meter set up by hand shows as many values as it sends, not only as many as its lines per reading.
- **Victron: a third and a fourth value** — besides the main and the second one (device settings, none at first), on the display's small line, in the graph and the export.
- **Simulated meter with up to four values** — Device settings, "Values"; the further ones each with unit, coupling and a formula that may use the values before it (`v1 * v2`). sigrok: a meter's channels P2 to P4 are its second to fourth value; they went into the main value by turns.
- **Primary value** — the display's right-click menu chooses the value shown big (the min/max memory follows it); the analog meter and the Poincaré plot choose theirs under Value; kept with the window layout. The recording stays the main value's.
- **A sidebar row for each value** — below this window's instance, with its reading and a dot in its curve's colour while the graph shows it. Its right-click menu says which window shows the value: the LCD (main value, or left or right on the small line), the analog meter, the graph — off or on the left or right axis, where the same unit joins and another one takes the axis over — and the Poincaré plot. The value menus of the windows are gone.
- **Names the meter gives its values** — Victron: "Battery voltage", "State of charge" — in the sidebar, the value menu, the alarm's choice of value and the graph legend; without one the sidebar row shows unit and coupling ("A DC"), the tooltip the full name.
- **Alarms can watch another value** — Settings, Alarms, Value; its thresholds in that value's unit. The graph draws the thresholds of the main value's alarms.
- **Readings table** — a column No. for a meter with more values; the third and fourth value are marked 3rd and 4th in the Mode column, not 2nd like the second one (the humidity of an AirCO2ntrol was "2nd"); Mode is the function alone ("DC", not "2nd DC"; the export stays as it was). "Readings table" in the value menu of the sidebar leaves a value out of the table and of copying.

### Graph

- **Time cursors** — click sets A, Shift+click B, both can be dragged, Esc removes them. Time and value at each, with both the span, the change, the mean and the integral (Ah for a current, Wh for a power); a dashed line across the graph at the value under each cursor, the names A and B as flags under the graph. The cursors show a line of statistics for every value drawn (Δ, mean, the integral for A, W and VA); a voltage no longer gets an integral in V·s, unless it is the value of the integration curve.
- **Reference line at 0** — whenever 0 is in the scale, its value at the right end; phosphor draws it with its fine scale. It can be dragged and snaps to 0, the mean, minimum and maximum shown and the alarm thresholds (also in the right-click menu, Reference line, which can also switch it off); kept with the window layout and in workspaces.
- **Overview below the graph** — shows all it holds, the window between two brackets; each pixel the lowest to the highest reading (a spike stays visible), overloads, gaps and alarm marks. Drag it to move, drag a bracket to zoom; moved back while live the graph pauses there until the right end, a time button or Live. Can be switched off in the right-click menu (the scroll bar is back); kept with the window layout. With the main value switched off it shows the value on the left axis, in its colour.
- **Min/max band behind the curve** — right-click menu, off at first: the lowest to the highest the curve reaches within four pixels either side, so the scatter around it shows at any window; kept with the window layout.
- **A meter's second display is recorded and drawn as another curve** — in a colour of its own, with a legend; a value in another unit than the main one gets an axis on the right. A second display that changes what it shows (Hz to %) begins a new curve without stopping the recording. They are off at first and switched on in the right-click menu, Values (recorded either way), where the main value can be switched off too: the left axis then takes the unit of the next value shown. At most two units at a time, an axis each; a value in a third unit waits until another goes off. The time cursors show them. The integration curve can integrate value 2 instead of the main value (Settings, Graph, Integration curve, Apply to).
- **Flags for alarm marks** — under the graph with their number and, as room allows, the alarm's name; phosphor draws a vertical line on the trigger of a pre-triggered recording. The mark at a change of function reads "Function changed", not "Alarm Function changed".
- **Phosphor: no cross in the middle any more** — it said nothing; the fine scale sits on the reference line and the trigger line, else on the bottom and left edge.
- **Smaller points on the curves** — 5 px, large 8 px instead of 7 and 11.
- **The time axis runs on smoothly with the clock** — live (and recording, with its end in view), about 30 times a second, instead of jumping with each reading (a Victron sends one a second); one drawing clock for the graph and the Poincaré plot, slower by itself when drawing takes too long (`Graph/frame-rate`, 0 = as before). Each curve's newest value is drawn on to now, faint, so the curves run on with it too; All stretches its axis to now until the window is full, the curves reach the right edge.
- **A line style for each value** — value 2 dashed, 3 dotted, 4 dash-dot, a little thinner than the main value and drawn on top of it: curves on top of each other are all seen. The legend shows each curve's line instead of a coloured square; Scope blue has a solid, fainter grid.
- **Poincaré plot: the y axis title stands at its labels in a wide window** — not at the left edge of the window.
- **With the main value hidden, graph helpers follow the left axis** — the reference line, the min/max band and the cursors' level lines follow the value on the left axis instead of going away.

### Export

- **The other values the graph shows go into the file too** — three columns each (value 2, unit 2, status 2), on the grid or at every reading; Import reads them back as curves.
- **Every value has a status column** — `ok`, `OL`, `-OL` or `gap` (the value still `nan`), so an overload and a gap are told apart. Older files without it are read as before.

### SCPI server

- **VXI-11** — the older LAN protocol of VISA (`TCPIP::host::INSTR`), for VISA libraries without HiSLIP and for lxi-tools (`lxi discover`, `lxi screenshot` with `-p keysight-dmm`). Off by default, switched on in Settings, SCPI server. It needs a portmapper on port 111: the system's rpcbind, or an own one where QtDMM may open that port (QtDMM never asks for extra rights; the handbook says how); `--vxi11-rpc` picks it for one run, `--vxi11-portmapper-port` puts an own one on another port (for tests). Sidebar Services row VXI-11, mDNS `_vxi-11._tcp`. Only one program per computer can offer VXI-11.
- **New commands** — `CALCulate:AVERage:MINimum?`/`MAXimum?`/`AVERage?`/`COUNt?` read the min/max memory, `CLEar` resets it; `QTDMM:RECord?` (live, recording, view, with seconds, readings and unit), `QTDMM:RECord:DATA?` (the last readings as CSV, at most 10000), `QTDMM:ALARm?`/`:LIST?`/`:ACKnowledge`, `QTDMM:MARK "text"`, `QTDMM:KEY "hold"` and `:CATalog?` (the UNI-T Bluetooth meters' keys), `QTDMM:INSTances?`; `STATus:OPERation?` bit 9 while an alarm is raised.
- **The meter's values as channels** — `READ? (@2)`, `FETCh? (@1:3)`, `(@1,3)` and the like for `READ?`, `FETCh?`, `MEASure?`, `DATA?`, `VALue?`, `UNIT?` and `CONFigure?`, several answered in one line; `READ3?` alike. `QTDMM:CHANnel:CATalog?` lists them. qtdmm-mcp: `reading` and `watch` take a channel, the tool `channels` lists them; `reading2` is gone.
- **Min/max memory and recorded readings per value** — of each value of a meter, not only of the display's or the main one: `CALCulate:AVERage:MAXimum? (@2)` (or `CALCulate2:...`) and its `CLEar`, `QTDMM:RECord:DATA? 500,(@2)`; several channels at once. qtdmm-mcp: `min_max` and `recording_data` take a channel.
- **Units in one ASCII spelling each** — "C", "F", "Ohm"; the UNI-T iENV meters answered "°C", meters with °F "dF" or "°F".
- **VXI-11 on Windows** — the own portmapper on a free port could fail to start ("The address is protected") when Windows kept the ports in a row for itself; it now takes a port Windows allows for UDP first.

### Devices and connections

- **My devices: Info and settings** — a double click on a device, or "Info and settings..." in its menu, opens its info — the picture and data as on the assistant's last page, where it is in use, connected or not, the last reading, a low battery, its values, a link to the maker's website and to the supported devices — next to its settings. A click switches after the double-click time, so a double click does not switch first; the tooltip says whether it is in use here.
- **Add device, last page** — the TFA sensor's connection reads "USB-HID /dev/hidraw3", without serial parameters.
- **Device settings: "Lines per reading"** — the box "Number of values" of the manual settings is called "Lines per reading", what it always counted (a Metex M-3850D sends four lines, one per value). How many values a model from the table has is told by the table apart from that; a meter with both values in one frame no longer counts its frames.
- **Every model has a kind** — handheld or bench multimeter, thermometer, luxmeter, air quality meter, battery monitor, solar charge controller, inverter, ... (by its protocol, a few models named one by one). The model list of Add device and the device settings shows it as a tooltip, the list of supported devices in a column of its own. The last page of Add device ("Where should it go?") shows a picture of the kind with the name, model, type, protocol and connection of the device.
- **Device pictures in the makers' colours** — a red UNI-T, a yellow Fluke ... — on the last page of Add device and, small and without outline, before each entry of My devices in the sidebar; with a light outline in a dark design.
- **Specifications in a Data tab** — My devices, Info and settings shows the manual's ranges, resolution, accuracy, input impedance and overload protection of the UT803, UT804, UT61B+/D+/E+, UT161B/D/E and ZT-5B / V05B (transcribed by dmm-tools; `tools/update_device_specs.py` takes them over), of the HP-570C-APP from its manual and of the CMT 3503 from its data sheet.

### Bluetooth

- **Seldom advertising meters are found** — Add device searches 20 s (was 7), the settings' Scan 15 s (was 6), the connect waits up to 30 s for the meter (was 8; BlueZ connects only to a device it has just seen, so a meter not seen in time was not connected and not found again after a loss). With `QT_LOGGING_RULES="qtdmm.ble.debug=true"` the search logs each Bluetooth device it sees.
- **Without an adapter, with Bluetooth switched off or in a build without it** — the Bluetooth tile of Add device and the Scan button of the settings are off, their tooltip says why; a search that fails says so with the reason (and in the log, also when the connect searches for the meter) instead of finding nothing.
- **Linux, workaround for the HP-570C-APP** — Add device's search, the settings' Scan and the connect run `bluetoothctl scan le` beside Qt's search (when installed); a user's meter was found only so.
- **UNI-T Bluetooth meters: a key takes effect sooner** — no poll for 0.6 s after it (a poll before the meter's acknowledgement went unanswered).

### Platforms and packaging

- **Flatpak** — each release carries `QtDMM-<version>-x86_64.flatpak` (KDE runtime 6.11, hidapi inside): serial, USB/HID and Bluetooth meters, the SCPI server and several instances. HID meters still need the udev rule on the computer.
- **Building needs CMake 3.19** now.

### Bug fixes

- **A long recording no longer slows down with every reading** — at 2000 readings the graph took ~7 ms for each one (a whole curve built anew every few readings, and the hidden points and integral kept up to date); now ~0.5 ms, ~1.6 ms with points shown. The chart gets only the points around the window, so a reading costs the same at 20000 readings as at 2000 (it grew to ~8 ms at 40000). With points or the integral's points shown it grew much faster, to ~50 ms at 6000; they now take the same way.
- **A meter chosen on the Device page no longer keeps the values of the one before** — SCPI still listed and answered its channels (`UNIT? (@4)` after a four-value meter), and its units stayed until the first reading; choosing a meter in the sidebar did this right already.
- **Switching to another device starts with an empty graph** — before, the last reading of the device before stayed in it with its second display: the axis kept that scale and prefix (k%RH after a CO2 meter), the right axis and the legend kept its temperature. The Poincaré plot starts anew too; the axis title comes with the first reading, also when the new device measures in the same unit.
- **The LCD fills both places on its small line** — a choice of secondary values made with a meter of two values left the third value of the next meter (TFA AIRCO2NTROL: CO2, °C, %RH) off the display until it was put there by hand.
- **A CSV file with a tiny value loads again** — an average around 0 was written as 5.55e-17, and QtDMM refused its own file as "not a valid file".
- **ppm, min and m/s from sigrok, calculated values and the Simulated meter are no longer scaled** — 415 ppm was read as 415 p·pm (4.15e-10) in the graph, min/max, alarms and SCPI; the display was right.
- **Min/max survive "----" and "Er" in continuity** — such a word has no unit, and the memory started afresh.
- **Alarm thresholds carry the unit of the reading** — the settings page labels them with A, Ohm, ppm ...; it always said V. It follows another device also while the settings are open, and before the first reading the thresholds go without a unit.
- **Victron: the time to go shows in minutes below an hour and in hours with a decimal above** — 1.5 h, not 90 min, and "--" while charging instead of nothing (as VictronConnect has it); the graph keeps minutes.
- **The meter's keys under the LCD no longer lie over each other after choosing another meter** — they were placed anew only when the window was resized.
- **Dark design: the sidebar's background stayed unpainted** — after the desktop switches between light and dark, the design is applied anew.
- **Readings table statistics** — the statistics line is of one value: it counted the readings of all values, and says which.

## v26.2 — Nix Flake (2026-10-18)

Changes after rc1; the release candidate below lists everything new before.

### Packaging

- **Nix flake in the repository** — `nix run github:qtdmm/QtDMM` starts QtDMM, `nix develop` gives a shell to build it; on NixOS the udev rule comes with `services.udev.packages` (see INSTALL).

## v26.2-rc1 — New Main Window, Workspaces, My Devices and Add Device (2026-10-12)

First release candidate for 26.2. The main window arranges display, analog meter, graph and readings table as windows in one area; devices are kept in a sidebar and added with an assistant; the graph gets Live, Record and View, a Poincaré plot joins, and the recorder keeps every reading. Many new meters: APPA, Agilent/Keysight, Brymen, luxmeters and thermometers; the SCPI server speaks HiSLIP.

### Devices

- **APPA 501/502/503/505/506/506B/507/208/208B and relatives** — BENNING MM 12, Sefram 7351/7352B, KPS DMM9000BT, Voltcraft VC-930/VC-950, ISO-TECH IDM503/505, CMT 3503, all `*`, over the optical cable: new protocols AppaDmm and Appa500 after libsigrok's appa-dmm, main and sub display; the overload words OL/OLA/OLV/OLVA are an overload.
- **Luxmeters UNI-T UT382 and Benetech GM1020** — both `*`: new unit lx (and fc, foot-candle) and quantity illuminance; the GM1020 also gives its temperature as second value. Protocols after github.com/parametrek/gm1020.
- **Agilent/Keysight U1231A to U1282A handheld meters** — 21 models, `*`, over the IR-USB cable U1173A/B: new protocol KeysightU12xx, polled with `CONF?` and `FETC?` as libsigrok's agilent-dmm does.
- **Thermometers: UNI-T UT325 and MASTECH MS6514** — the UT325 (UT321, UT322, Tenma 72-7712/72-7715 `*`) over the HE2325U USB cable, which now also sends (the UT325 needs a start byte), and the MS6514 `*` with its second display. Temperatures in kelvin as the meters show them. Until QtDMM reads several channels only the large display / main and auxiliary display.
- **19 more meters (all `*`, not tried on hardware)** — Victor 70C/86C, Voltcraft VC 850, EZA EZ-735 (FS9922); Brymen BM255, Greenlee DM-210A (BM25x); Elma BM869s, Greenlee DM-860A, Sanwa PC7000 (BM86x); Brymen BM521s, Elma BM525s (BM52x); Brymen BM821s/822s/827s, Elma BM821s/829s, Greenlee DM-810A/820A/830A (BM82x).
- **Protek 504/505/506 are gone from the model list** — they were listed with the wrong protocol (FS9721 instead of an ASCII line).
- **USB-HID cables are found again after the path changed** — another `/dev/hidraw` number after plugging in again or a restart (on Windows and macOS another path): QtDMM finds the cable again by its USB ids if it is the only one of its kind. The udev rule also makes a stable link per cable and USB port, `/dev/qtdmm/<cable>-<port>`, which the port list shows instead of `/dev/hidrawN`.
- **Meter keys under the display with a fold button** — UNI-T UT60BT, UT61B+/D+/E+ and UT161: SELECT, RANGE, AUTO, HOLD, REL and LIGHT (the UT61x+ also Hz/%, MIN/MAX and PEAK) press the meter's keys; the states light up as the meter reports them, holding MIN/MAX or PEAK leaves it.
- **Bluetooth GATT meters (UT60BT, UT161, UT-D07B) connect again after a restart** — QtDMM looks for the meter before it connects (before, only right after the meter had been found by the assistant).
- **Linux packages install a udev rule for the USB-HID cables and sensors** — `70-qtdmm.rules`.

### Main window and appearance

- **New main window** — display, analog meter, graph and readings table are windows in one area, arranged automatically ("Displays on top", "Displays on the left"), fixed or freely. In the arranged modes the gaps between the windows can be dragged, and Ctrl+drag (or the title bar) swaps two windows; the layout is remembered. In Free mode Ctrl+drag moves a window, also one without title bar.
- **Workspaces** — the window layout can be saved to and loaded from a file (Arrange menu); "Save layout on exit" can be switched off to always start with the same layout.
- **Designs System, Silver and Dark** — the window grows with the content when a view is shown (also for a view shown while it was maximized, when it comes back).
- **Colour variants for the LCD and the graph** — LCD: classic, backlight blue, amber, high contrast, custom; graph: neutral, scope blue, phosphor, chart recorder, custom.
- **Symbols** — coloured (KDE's Oxygen, the default), plain (KDE's Breeze, light and dark) or, on Linux and BSD, the desktop's icon theme; Settings, Appearance, Symbols. They replace the XPM icons.
- **Defaults for a new configuration** — design Dark, LCD backlight blue, analog meter classic ivory, graph scope blue, LCD without min/max. The design can also be chosen in the settings (Appearance).
- **Digital display** — HOLD is an H in a square at the right of the annunciators, MANU is gone (AUTO off is a manual range, as on the meters), a "+" between AC and DC lights for AC+DC.
- **Toolbar in groups** — device (Add device, Devices, Connect, reset Min/Max), windows (display, analog meter, table, Poincaré, graph), recording (Record, Live, Clear), file (Export, Import, Print) — with clearer symbols: Add device with a +, an eraser for Clear (it was a red X, like close), Export and Import of their own. Toolbars are always shown and fixed: the switches for the DMM, graph and file toolbars and the right-click menu that hid them are gone (a toolbar hidden before comes back); "Symbols with text" is on the Appearance page.
- **Shortcuts in function keys** — F3 Connect, F4 reset min/max, F8 settings (Shift+F8 the device, Ctrl+F8 Recording), F10 title bars; Ctrl+C only copies, Ctrl+D, Ctrl+S, Ctrl+X, Ctrl+G, Ctrl+L and Ctrl+R are gone.
- **Status bar** — "Simulated" or "Calculated" instead of the formula, no "Using ..." after a switch.
- **The tip-of-the-day dialog is gone** — and so are the greeting for configurations from before version 0.8.4 and the note on converted `~/.qtdmmrc` files.
- **Analog meter** — the red zone's band on the arc is paler, so the red labels and the min/max marks stand out; the scale arc runs through it and is its outer edge. ppm and % start at zero also with the scale Centre zero. Same bezel thickness for the LCD and the analog meter.
- **LCD and analog meter fade the value when the meter stops sending** — and are back as soon as a value arrives.
- **Temperature: no bar graph** — the analog scale follows the values (1-2-5).
- **Readings table** — columns fit their content, the time without the date; the Mode column names the quantity (Frequency, Duty cycle, ...) where it showed the meter's code (HZ, PC, ...).

### My devices and Add device

- **Add device** — the device symbol in the toolbar: how the meter is connected, then for a cable, Bluetooth or the network a search there — every port found, the recognised meters first: the meter family of a USB cable, the Bluetooth meters and Victron devices, the chip of a USB-serial adapter, the ports of qtdmm-bridge (mDNS; "Find bridges" on the Special ports page is gone); a device QtDMM may not open says why, with the fix —, which meter it is with a name, then this window or a new one; it is kept in My devices, one found there is changed instead of added twice. A window without a meter (the first start) shows only a big Add device button and skips the question where the device goes; the welcome dialog is gone — to try QtDMM without a meter, choose Simulated.
- **My devices** — your meters with their connections, kept for all windows in `devices.conf`, in the sidebar Devices at the left: a click switches (a running recording stops), the one in use shows whether readings come in; Settings, Rename, Open in a new window and Remove in its context menu, drag to reorder. The sidebar opens with the second device and in a window without a meter when there are devices; Devices in the toolbar (F9) shows and hides it. Serial ports are kept under their `/dev/serial/by-id` name. An entry keeps what its way of connecting needs; Find device recognises a saved device by its place (by-id name or ttyUSB, a USB cable plugged in again, a Bluetooth address), connects it without a second entry and says which window uses a port.
- **Instances in the sidebar** — the node Instances lists the instances with their reading and device: a click brings one to the front, a double click starts a stopped one, which can also be renamed — the formulas that use it follow — and deleted. The instances dialog is gone. F2 renames the selected device or stopped instance, as Rename in the context menu.
- **"+ Add device..." at the end of My devices**
- **Settings dialog tidied** — six pages: General, Appearance (now with "Symbols with text"), Graph (colours, line, Y axis, time axis and the integration curve, whose section opens when it is switched on), Recording, Alarms, SCPI server. Section titles without frames, one column, fields that belong to a choice show up with it, the explanations in tool tips, a narrower page list with plain symbols; "Reset page" instead of "Factory defaults". The dialog is as tall as its tallest page (within the screen), so the pages need no scroll bar; it opens on General, not on the page left last time.
- **The pages Multimeter and Special ports are gone** — a meter is set up with Add device and changed with Settings... in the sidebar (Shift+F2 for the one in use). A new first page General holds what happens at program exit (unsaved data, window position and size) and the path of sigrok-cli; the rest stays on Appearance. Ports entered on Special ports before are still offered.
- **Device settings and the assistant: no frames** — the fixed port parameters and protocol of a known model are no longer shown (they were greyed under "Advanced"), manual settings show them at once — also when a model is chosen after manual settings.
- **"QtDMM Virtual meter" is "Simulated meter"** — a new entry; old configurations keep working. SCPI `*IDN?` says "QtDMM Simulated meter".

### Graph and recording

- **Live, Record and View** — the graph runs right after connecting (the last recording length, newest at the right edge); Record (one button, grey dot / red square, Space) clears it and records, "● REC 0:42 / 10:00" top left; a recording that ended or a file imported stands to zoom, save and export. Live, a new recording and an import ask about unsaved readings first; the clock time and the threshold start wait in Live only, the pre-trigger takes its seconds from the live graph. Live starts with "All": the graph fills with what there is instead of a needle at the left of a long window; without a recording length Live keeps an hour at most.
- **Record asks for the length of the recording** — the last one ready: Enter starts it, ∞ records until stopped. The length (Sample time) is no longer on the Recording page. Record asks in a larger window, with "Until Stop" as a choice of its own and a word on a start at a clock time or threshold.
- **Time buttons All / 1 min / 5 min / 30 min** — at the top right of the graph.
- **The recorder keeps every reading with its time** — instead of sampling the last value ten times a second. Short spikes are no longer lost, a slow meter is no longer drawn as steps, and the integral is one over time (unit × s; a scale from before is converted once). The export still uses the sample time as its grid, now the time-weighted mean of each interval; the new file type "CSV, every reading" exports every reading at its time, and the import keeps the times.
- **Max. length is gone** — a recording keeps all its readings from the start, up to two million; one longer than Max. length (1 hour by default) lost its beginning without a word. The time buttons go as far as there is a recording, and while recording the graph follows the newest reading until you scroll back.
- **The pre-trigger works** — it was a setting without function. A recording started by a threshold reaches back by the pre-trigger time, a green mark shows the trigger.
- **Overloads and silent meters are gaps** — an overload (OL) or a meter that stopped sending is a gap in the curve, no longer a 0 or the last value drawn on; the cursor says "OL" or "no value" there. The average of a sample time is taken over the values there were, the integral carries over a gap.
- **Another function stops the recording** — switching the meter to another function (V DC to Ω, DC to AC, °C to °F) stops the recording with a message and a mark in the graph, so one recording never mixes two quantities. A stopped recording keeps its unit, also in the export (it was relabelled with the new unit). A prefix change (mV to V) goes on.
- **Min/max survive a range change** — mV to V, kΩ to MΩ; they start afresh only when the meter switches to another function. Before, every change of unit cleared them.
- **Long recordings drawn with a minimum and a maximum per pixel column** — so a spike stays visible and the drawing stays fast; the grid and labels are there before the first value. The vertical axis is in the unit the meter shows (350 mV, not 0.35 V); the status bar says what the third time is ("1:59:17 left").
- **Export and import of gaps** — a gap is "nan" in CSV (as older versions wrote an overload) and an empty cell in XLSX/ODS; on import "nan" is a gap again instead of a 0. The import counts the recording length in seconds.
- **Poincaré plot (Ctrl+5)** — each reading against the next, so the scatter of a value shows at a glance: noise across the diagonal, drift along it, with SD1 and SD2 and their ellipse. Distance, number of points, hold and image export in its context menu.
- **Alarms: Disconnect first** — the port is closed while the alarm's program runs and opened again after it, so the program can use the meter itself. The settings page External application is gone: an alarm with a condition and a program does what it did (its settings are not taken over).

### SCPI server

- **HiSLIP** — SCPI also over HiSLIP (VISA: NI-VISA, LabVIEW, PyVISA-py), `TCPIP::host::hislip0::INSTR` on port 4880, switched on in Settings, SCPI server. No extra rights needed.
- **Sidebar node Services** — with the SCPI server and HiSLIP (port, off or failed, green dot with a client, double click for the settings, Copy address); the SCPI field in the status bar is gone. `*STB?` reports bit 2 (EAV) while errors are queued.

### Packaging

- **Source release** — releases carry the source as `QtDMM-<version>.tar.gz`, with a fixed checksum for distributions ([#184](https://github.com/qtdmm/QtDMM/issues/184)).
- **AppImage built with linuxdeploy and its Qt plugin** — so it brings Qt, the Qt plugins (platform, SVG symbols, image formats) and a RUNPATH to them along. Before it ran only where a fitting Qt 6 was installed; the libraries copied in were never used. The Linux CI checks the AppImage for that. Qt's own texts (OK / Cancel, Ctrl, file dialogs) are translated too. The AppImage needs glibc 2.38 or newer (Ubuntu 24.04, Debian 13), see Troubleshooting.
- **Licences** — the symbol sets Oxygen and Breeze are LGPL-3.0-or-later. Packages carry their licence texts (Linux `share/licenses/qtdmm`, Windows `licenses\`, macOS inside the bundle), the RPM, PKGBUILD and AppStream name GPL-3.0-or-later AND LGPL-3.0-or-later, and the About box names Oxygen too.
- **Man page** — the example instance name works in formulas (`psu`, not `power-supply`); `devices.conf` under FILES.

### Bug fixes

- **Meter and unit display**
  - The graph's vertical axis takes its prefix from its range, not from the last reading; a meter switching between V and mV turned the whole axis to mV with labels like 1.6e+04.
  - Analog meter: MIN and MAX with no more digits than the display has, and from another range in a prefix of their own with the unit ("10.000 V" in the mV range, not "10000.0000").
  - Virtual meter and calculated values are rounded like an autoranging meter (9.640 V on a 40000 count model, not 9.6402), so the analog meter shows the 40 V range instead of 0..4 with OL.
  - Readings table: min, max, mean and span only over the readings of the current function; after a switch from Ω to mV the old ohms showed as "Max 611 V". The columns are measured again after a design or font change, so no cell is cut off.
- **Poincaré plot** — a meter showing the same value all the time (0.0 mV) got an axis of 1e-12 with endless decimals; the axis now spans ten digits of the display around it.
- **The graph's time begins with the first reading** — the curve starts at 0, also when the meter took a while to connect or after Clear.
- **A gap is no longer bridged by a line** — where the meter fell silent, in a long recording or Live with "All", a pause of minutes was now and then drawn as a straight line, so a part of the curve seemed to come and go; the newest reading was drawn twice when the window grew with it. The gap left by reconnecting after the settings dialog was drawn as a line too.
- **Mouse wheel over a list or number field in Settings scrolls the page** — instead of changing the value (scrolling down Appearance could switch the analog meter to Centre zero).
- **Settings: OK and Apply open the port again only when the meter changed** — before, every OK reconnected (seconds for a Bluetooth meter) and reconnected a meter you had disconnected yourself. Opening the dialog no longer disconnects the meter and no longer stops a recording. Quitting and Apply no longer connect the meter (quitting connected a Bluetooth meter twice).
- **Connecting again no longer clears the recording** — after the settings dialog, or after an alarm program with Disconnect first, the readings were gone without a question; a new start clears it. An alarm program with Disconnect first no longer stops the recording: the time it has the port is a gap.
- **Unsaved readings are asked about first** — switching to another device in the sidebar (or with the assistant, or by changing the one in use), Clear and Clear graph in the graph's menu; Cancel stays with the device.
- **An empty window stays empty after OK in the settings dialog** — it counted as set up and tried to connect without a port, also at every start.
- **Recorder: threshold and pre-trigger** — while waiting for a threshold, another function crosses nothing (0 V, then 1000 Ω over 5), and the pre-trigger keeps no readings of the function before.
- **Recording in all instances** — after a recording that ended without Stop (its length, a switch to another device), the next "All instances" started none, not even the own one — the command was the same as the last one and went unnoticed. Start and stop are new commands each time now.
- **A recording started by an alarm, SCPI `INITiate` or another instance (All instances) no longer clears one that is not saved yet** — and no longer starts one running afresh: the status bar says why, SCPI gets −213.
- **Record works right after a meter is connected** — by Add device, the sidebar or the start; it stayed off until Connect was clicked by hand.
- **My devices: a simulated meter no longer counts as using a port** — entries saved before kept the port of the meter before (the UT61E's), so Open in a new window — from the sidebar or the assistant — took the real meter for "in use" and opened nothing; new entries keep their formula as their device.
- **Instances** — renaming refuses a name that differs from another only in case; the message says the running instances take the new formula after a restart (not after reconnecting), and they no longer write the old one back into My devices. Open in a new window brings the window that already uses the device to the front.
- **Add device: symbol and text of the tiles sit together in the middle** — also of the big Add device button; the target page says "In this window — as the current device".
- **Bluetooth: a meter that stays half connected is tried again after 10 s, not 20 s** — a UT60BT now and then.
- **SCPI** — `CONF?` answers CONT for continuity (it said RES); `READ?` on "-OL" gives −9.9E37. `STAT:QUES?` bit 2 and `INPut?` follow the connection: a meter lost and reconnecting (a Bluetooth meter switched off) is not connected; `INPut OFF` also ends the reconnecting. An old reading no longer sets the overload and hold bits.
- **UNI-T UT71/UT804 (VC940 protocol)** — AC+DC readings are shown as AC+DC (they showed as AC).
- **Voltcraft VC870** — °F on the second display was read as farad.
- **sigrok-cli** — a reading without unit is continuity.
- **Update from 26.1: the window layout starts fresh** — the analog meter is shown and the readings table is hidden, whatever 26.1 had; the new layout is saved from then on.

## v26.1 — First Release since 0.9.8 (2026-10-04)

The first release since 0.9.8; the changes after rc2 are listed here, the two release candidates below list everything new before.

### Display and recording

- **Analog meter** — MIN and MAX readouts (the left one read CURRENT before), no percent arc, the unit on the dial and written as the digital display does (kΩ, °C), long unit labels such as "V DIODE" fit, the bipolar scale is counted from 0, readouts without "-0".
- **Digital display and readings table: leading zeros stay dark** — "0.00", not "000.00", the minus always in front of the digits, as on the meter.
- **Graph** — the background reaches the edges and the scrollbar takes the graph's colours; SVG export fills the requested size; an imported recording shows at once.
- **Record button: a red dot** — instead of the "back to start" arrow.

### Meters

- **Mastech/ELV M9803R, McVoice M-980T** — values in mV, kΩ, nF and other prefixed ranges reach the recorder and the readings table in base units (123.4 mV was recorded as 123.4 V).
- **Brymen BM869s/BM867s/BM525s/BM829s, Voltcraft GDM 703–705, Victron** — the second value (e.g. Hz next to V AC) shows in the display, not only in the readings table; it no longer carries the main value's mode ("2nd PO"); readings table without empty "2nd" rows (also Voltcraft VC870).
- **sigrok-cli meters** — continuity readings are no longer dropped; resistance and temperature units match the other meters (Ω, °C, °F); auto range is recognised wherever sigrok lists it.

### Platforms and packaging

- **macOS disk image (.dmg)** — for Apple Silicon and Intel, macOS 13 or newer; not signed with an Apple certificate, see the handbook (Troubleshooting) for the first start.
- **Desktop file and icons are named after the application id `io.github.qtdmm.qtdmm`** — launchers pinned to the old `qtdmm.desktop` have to be pinned again.
- **API documentation for developers on GitHub Pages** — qtdmm.github.io/QtDMM.
- **Tests** — decoder fixtures for every decoder (from real captures of a UT61E through sigrok-cli, a VC870 and an M9803R, the rest from the protocol documentation); a check for doubled Alt letters in all languages; CI tests stop after 5 minutes instead of hanging.

### Bug fixes

- **Integration curve starts at 0** — it started at the threshold, a vertical line at the left edge.
- **The external program at a threshold runs again** — it did not start since the move to Qt 6.
- **PeakTech 451: readings are decoded correctly** — the frame was read one byte off.
- **Radio Shack 22-812: readings without a prefix (1.234 V, 50.00 Hz) show their unit again** — Voltcraft DO3122: kΩ ranges are recognised.
- **Menus and settings: no Alt letter used twice in one menu or page** — in all languages.

## v26.1-rc2 — Fixes after rc1 (2026-09-29)

Second release candidate for 26.1.

### Packaging

- **App icon as scalable SVG** — installed to `hicolor/scalable` on Linux/BSD; the macOS icon and a new 256 px Windows icon entry are rendered from it.
- **Fedora COPR builds** — thanks to tuxmaster; CMake option `QTDMM_EMBED_TRANSLATIONS=OFF` installs the translations as files for distribution packages.
- **Man page rewritten** — all options, files and examples, version and date from the build.
- **Build** — gcc and clang warnings fixed (thanks to tuxmaster); CI builds treat warnings as errors (CMake option `QTDMM_WERROR`).
- **Security policy (`SECURITY.md`)** — report vulnerabilities privately through GitHub.

### Devices

- **Brymen BM869s confirmed on hardware** — thanks to the tester; saved settings keep the meter.

### Bug fixes

- **AppImage: command-line options reach QtDMM again** — `--version`, `--config-id`, ...
- **The settings dialog fits small screens** — 1080p on Windows: pages scroll, the dialog stays on screen.
- **Recorder: the time window no longer comes out stretched after scrolling** — when the sample time is not 0.1 s.
- **Alarm messages say "Alarm 1: ..."** — instead of "Alarm Alarm 1: ...".
- **A new instance starts with the settings of the current one** — only the meter has to be chosen.
- **No "could not load translation" warning under an English or C locale**
- **Tests: the handbook test no longer depends on the CPU speed** — it failed on RISC-V.

## v26.1-rc1 — Calendar Versioning, Qt Charts, Windows and macOS Builds (2026-09-24)

First release candidate for 26.1; versions are now YY.N, see `docs/dev/releasing.md`.

### Platforms, build and packaging

- **Calendar versioning YY.N** — 26.1, 26.1-rc1, 26.1.1, see calver.org; taken from git tags, no manual version bumps.
- **Qt Charts for the recorder graph** — replaces the own plotting code.
- **Windows build (MSVC, ZIP and Inno Setup installer) and FreeBSD build** — both in CI.
- **Arch/CachyOS fixes ported from duke2421's fork**
- **Unit tests for decoders, IPC and I/O** — decoder fixtures generated from protocol specs.
- **Documentation** — Doxygen developer documentation, handbook built into the app (help browser) and published on qtdmm.de.
- **Translations** — German, Spanish, French, Polish.
- **Project moved to github.com/qtdmm/QtDMM** — AppStream id is now `io.github.qtdmm.qtdmm`.
- **Release builds from version tags** — Linux AppImage, Windows installer and ZIP; DEB and RPM packaging fixed.
- **Known limit: no Bluetooth on macOS yet** — the macOS build leaves it out.

### Devices and connections

- **Device table split into vendor and model** — with chip and connection columns.
- **Fluke 87-IV/89-IV/187/189/287/289 (IR cable) and Fluke 45 bench meter**
- **Brymen meters over the BU-86X USB-HID cable**
- **Keysight, Agilent, HP and Siglent bench meters through sigrok-cli**
- **UNI-T UT-D09 cable in both revisions** — CP2110 and CH9329.
- **UNI-T UT60BT over Bluetooth LE; UT61B+/D+/E+ (UT-D09, UT-D07B) and UT161B/D/E**
- **Victron SmartShunt/BMV, SmartSolar/BlueSolar MPPT and Phoenix inverter** — encrypted Bluetooth LE advertisements.
- **More meters and decoder chips from data sheets and sigrok** — meters that need a hardware modification are marked.
- **qtdmm-bridge** — serve serial and USB-HID meters over the network (RFC 2217, mDNS), found by QtDMM automatically.
- **Connection watchdog with automatic reconnect**
- **Multiple instances with instance manager** — calculated values as a formula over other instances; virtual meter.

### Display and recording

- **New digit display and an analog meter** — both as lockable dock panels.
- **Readings table with every value the meter sent**
- **Alarms** — named conditions with banner, beep, popup, program call and graph marks.
- **Export as CSV, Excel (.xlsx) and OpenDocument (.ods)** — graph as SVG, PDF, PNG or JPEG.
- **CSV import of recordings** — sample time taken from the timestamps.
- **SCPI server** — other programs (lxi-tools, PyVISA, ...) read the meter over the network, announced by mDNS.
- **Keyboard shortcuts everywhere** — settings dialog cleaned up.

## v1.0.0-alpha.1 — Qt 6, CMake and USB-HID (2025-08-06)

Pre-release.

### Platforms and build

- **Switch to Qt6** (redpanther)
- **Switch to the CMake build system**
- **Use C++17**
- **Compile script for easy compiling and rpm/deb creation**
- **pkgconfig for the spec file**
- **Code clean-up and new project structure**
- **macOS support**
- **Test framework to test decoders**

### Devices

- **Basic support for different interfaces** — currently serial, HID and RFC 2217; USB-HID based interfaces; RFC 2217 remote serial port.
- **sigrok as backend** — read and decode DMM data.
- **HoldPeak HP-90EPC** (tstenner)
- **UniTrend UT61B and UT61D, Metex M-3840** — ported from the 0.9.2 original branch.
- **UniTrend UT61E, UT803, UT804, UT70B, UT71B/C/D/E** (redpanther)
- **Voltcraft VC960**
- **PeakTech 3315**
- **Basic support for DTM0660 based DMMs**
- **UniTrend UT30A/E renamed to UT60A/E** — because the UT30 has no data port.

### GUI

- **`--debug` with several devices** — each frame line now says when and from which device, and `--debug-device <id>` prints the frames of that device only.
- **Cleaned-up UI**
- **Support for hold, auto/manual range, continuity test, combined AC+DC and Fahrenheit**
- **Export file in ms precision** — to support more than 1 S/s.

### Bug fixes

- **Mouse wheel zooming in the graph fixed**
- **Manual serial settings load/restore fixed**

## v0.9.7 (2016-10-30)

### Devices

- **Voltcraft VC870** (Florian Evers)

### GUI

- **`--debug` with several devices** — each frame line now says when and from which device, and `--debug-device <id>` prints the frames of that device only.
- **VA symbols to display apparent power**
- **cosφ symbols to display the power factor**

## v0.9.6 (2016-01-28)

### GUI

- **`--debug` with several devices** — each frame line now says when and from which device, and `--debug-device <id>` prints the frames of that device only.
- **Code clean-up**
- **Infinity sign to set an endless recorder**

### Bug fixes

- **Translation loading fixed**
- **Message handler fixed**
- **File export fixed** — leading zero of the time stamp.
- **Console logging on Windows fixed**
- **1/10 s sample rate removed** — it did not work with most devices.
- **Hang of the M-4660A fixed**

## v0.9.5 (2015-07-14)

- **Port to Qt5**
- **Use C++14**
- **Translation support added**

## v0.9.0 (2014-04-27)

- **QtDMM ported to Qt4.x** — still a few minor bugs, but usable.
- **Relicensed from GPL 2.0 to GPL 3**
- **TekPower TP4000ZC / Digitek DT4000ZC added**
- **PeakTech 3430 added**

## v0.8.14 (2009-07-11)

- **Terminal flags**
- **Voltcraft VC 920 added**

## v0.8.13 (2009-07-11)

- **One-hour recording crash bug fixed**
- **Metex M-4650C settings** (Samuel Hildebrandt)
- **Tenma 72-1016 settings** (Simon Morris)
- **Metex M-3870D settings** (Zdeněk Šigut)

## v0.8.12 (2007-12-25)

- **PeakTech 4015A added** (Jochen Puchalla)
- **Tenma 72-7745 added** (Laurent Perez)
- **McVoice M-980T bugfix** (Erik Hobel)
- **Digitech QM1462 added** (Peter Halasz)
- **Digitek INO2513 added**
- **Radio Shack 22-812 added** (Peter Halasz)
- **Typo in dmmgraph corrected** (Erik Hobel)

## v0.8.11 (2007-11-20)

- **GCC 4.3 compilation issues fixed**
- **Compiles on OSX**

## v0.8.10 (2007-09-30)

- **Sinometer MAS-343 added**
- **PeakTech 3330 added** (Jonny Bijlsma)
- **VC820 protocol bugfix**
- **Voltcraft VC940 added**
- **Digitech QM1537 added** (Rob Brown)
- **Uni-Trend UT30A and UT30E added**
- **Digitek DT-9062 added**
- **Voltcraft M-3860 confirmed**
- **PeakTech 4360 added** (Klaus Kaiser)

## v0.8.9 (2007-08-19)

- **Voltcraft M-3610D added**
- **Iso-Tech IDM 73 added** (Paolo Bernardelli)

## v0.8.8 (2006-11-19)

- **Compiles with gcc 4.1**
- **Digitech QM1538 added**
- **MASTECH MAS-345 added**
- **McVoice M-345pro added**
- **Voltcraft M-4650CR added**
- **Context menu for the graph**
- **Import works better** — but not 100 %.

## v0.8.7 (2005-12-20)

- **Support for VC820, VC840, MASTECH M9803R, McVoice M-980T and Radioshack RS22-168A**
- **Manual settings can be saved to a file**
- **GUI configuration**
- **Up to 6 digits in the display**

## v0.8.6 (2005-08-15)

- **Compiler warnings cleaned up**
- **Metex M-3850M and PeakTech-4390 added** (thanks to Hubert Mayer)
- **Digitech QM 1350 added** (James Cameron)
- **Import/export issue fixed** (Hubert Mayer)
- **Configuration problem for large port numbers fixed** (Hubert Mayer)

## v0.8.5 (2005-05-12)

- **Window save behaviour fixed**
- **Sampling counter fixed**
- **ME-42 added**
- **`--console` option** — this might or might not help to identify problems.

## v0.8.4 (2005-04-29)

- **Header file for Debian added**
- **`QtDMM.desktop` added** (Radek Liboska)
- **PNG icon added** (Radek Liboska)
- **Device name and number separated** — this way ttyS0–ttyS99 can be configured without a one-kilometre-long popup menu.

## v0.8.3 (2005-04-24)

- **Finally ported to Qt 3.x**

## v0.8.2 (2002-10-20)

- **Preset for Voltcraft M-3650D**
- **Performance bug in the graph removed** — manual scaling.
- **Improved automatic scaling** — not completed.
- **Mouse panning in the graph**
- **Thresholds can be moved with the mouse**
- **Configuration dialog reworked** — fully non-modal now.

## v0.8.1 (2002-10-15)

- **Include added to fix compilation problems on RedHat based systems**
- **Zoom in/out of the graph with the mouse wheel**

## v0.8 (2002-10-13)

- **Protocol for ELV M9803R added** — thanks to Ralph Fischer for providing a multimeter for testing.
- **Protocol for Voltcraft VC 635 and VC 655 added**
- **Display resides in the toolbar now**
- **Bargraph for the display**
- **More configuration options for the display**
- **Parity setting for the serial port**
- **Setting for display digits** — 3½ = 2000 digits, 3¾ = 4000 digits, 4½ = 20000 digits and 4¾ = 50000 digits.
- **Improved graph scale**
- **Display shows up to four values** — not in the graph yet.
- **Bugfix for continuous polling protocols** — this should fix the problems reported by some users.
- **Display update separated from the graph** — displays as fast as the multimeter provides data.
- **Numerous small bugfixes**
- **"Tip of the day" dialog introduced** — still missing some text.

## v0.7 (2002-03-02)

- **Voltcraft ME-42, M-3860, M-4660A, M-4660M, MXD-4660A added**
- **Protocol for Voltcraft VC 630, VC 650, VC 670 added**
- **Bugfix in the 14 byte polling protocol**
- **Small configuration dialog bug fixed**

## v0.6.2 (2001-12-15)

- **More drawing options and integration curve**

## v0.6.1 (2001-11-25)

- **Online help completed and minor internal clean-up**

## v0.6 (2001-11-24)

- **Chromified display**
- **Lines at triggers in the graph**

## v0.5.1 (2001-10-27)

- **Metex M-3660D added**
- **Some online help chrome**

## v0.5 (2001-09-05)

- **External commands can be started at reached thresholds**

## v0.4.1 (2001-09-04)

- **Improved data import**

## v0.4 (2001-09-01)

- **More DMMs added**
- **Import of data**
- **Configuration dialog is non-modal now**
- **Some GUI chrome**
- **Persistent printer settings**
- **Support for the 22-805 Radioshack DMM** (Roger M.)
- **Support for Metex/Voltcraft ME-11** (Dough LaRue)
- **Support for Voltcraft ME-22T** (Radek Liboska PhD)

## v0.3 (2001-05-09)

- **Support for Voltcraft M-4660** (Michael Petruzelka)

## v0.2 (2001-05-08)

- **Support for PeakTech 451** (Dr. Ralf Wieland)

## v0.1 (2001-04-15)

- **Initial release version 0.1**

---

Original author: Matthias Toussaint <qtdmm@mtoussaint.de>
