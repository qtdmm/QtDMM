# Calculated values

A meter shows what it measures. To see a quantity nobody measures
directly - the power a load draws, the resistance from a voltage and a
current, the dew point from temperature and humidity - let your devices
measure what they can and a *calculated value* compute the rest.
It is a device like any other: display, needle meter, graph, recorder,
export, alarms and SCPI all work on it exactly as on a measured one.

## Setting it up

1. Put the meters into [My devices](my-devices.md).
2. *Add device*, the tile **Calculated**, in its list **Formula** (a
   double click or *Next*). The list says beside it what each kind does;
   the search field above it finds one by its name or text. Its settings
   follow:
    - **Name** - how it is listed in My devices.
    - **Inputs** - tick your devices in the list on the left, also one
      that is not connected yet (grey; the calculated value then waits for
      it). Opened, a device shows its values with their names in the
      formula: `v1` is the device's main value, `v1.2`, `v1.3`, `v1.4` its
      other values (a TFA sensor: temperature, humidity, CO₂). The inputs
      ticked are listed on the right as `v1`, `v2`, ...: drag them or move
      them with the arrows into another order - the formulas follow - and
      mark one with **Leads**: a new reading of it computes a new result.
      A device that would close a loop is greyed out.
    - **Values** - up to four results, each with a name, a formula and a
      unit. A value may use the ones above it as `y1`, `y2`, `y3`. The unit
      is proposed from the inputs (V times A gives W) until you choose one.
      Each value shows its result with the readings of right now; a formula
      that does not parse keeps *Next* off and says where.
    - **Maximum age of an input** - a reading older than this counts as
      none (3 s by default).
3. *Next*: the last page shows it as set up; **Connect** adds it to My
   devices and connects it, **Save only** adds it without connecting.

*Info and settings* in its context menu in the sidebar, or the gear on its
front panel, opens its settings again.

## On the front panel

A calculated, simulated or integral value has a front panel like a meter:
its values on the LCD, and below it, where a meter has its keys:

- the **status LED**: green while it computes, yellow while it waits for
  an input (why in its tooltip) or is held, dark while disconnected;
- its own keys: an integral has **0** and **HOLD**.

The **gear** at the right end of the name above every front panel, of a
meter too, opens *Info and settings*. Connect and disconnect start and
stop a calculated value as they do a meter. The small handle at the lower
edge folds the keys away and back.

Values are combined in their base units (volts, amperes, ohms), whatever
range the meters happen to be in. A result is in the base unit of the
unit you give it, and shown with a fitting prefix: 12 V times 0.5 mA is
`6.00 mW`. A unit with a prefix (`mW`) takes the result as 0.006 W, shown
as 6 mW.

## Formulas

- Operators `+ - * / ^`, parentheses. `^` binds tightest, so `-2^2` is `-4`
  and `v1^2/v2` is what you expect.
- Numbers may have an exponent or an SI suffix: `1e-3`, `1.5k`, `22u`, `4.7n`;
  `pi` is a constant.
- Functions: `sqrt(x)`, `abs(x)`, `log10(x)`, `ln(x)`, `sin(x)`, `cos(x)`, `exp(x)`,
  `floor(x)`, `min(a, b)`, `max(a, b)` and `rand()` (a new value in [0, 1)
  every time).
- Variables: the inputs `v1`, `v1.2` ..., the values above `y1` ..., and `t`,
  the seconds since the calculated value started. A calculated value can
  itself be an input of another one, as long as they do not form a loop.

Examples:

| What | Unit | Formula |
|---|---|---|
| Power | `W` | `v1 * v2` |
| Resistance of a load | `Ohm` | `v1 / v2` |
| Voltage drop across a shunt | `V` | `v1 - v2` |
| Magnitude of two components | `V` | `sqrt(v1^2 + v2^2)` |
| A reading scaled by a probe factor | `V` | `v1 * 10` |
| Dew point (Magnus, above 0 °C) of a TFA sensor | `°C` | `243.12*((17.62*v1.2)/(243.12+v1.2)+ln(v1.3/100))/((17.62*243.12)/(243.12+v1.2)-ln(v1.3/100))` |

## Simulated values

For trying QtDMM without a multimeter, for demonstrations or for feeding a
known signal into a calculation: *Add device*, the tile **Simulated**, in
its list **Test signals**. It has no inputs and makes up to four values on a clock (every 250 ms by
default), each with:

- **Name**, **Unit** and **AC/DC** - what the display and the graph label
  the value with.
- A **shape** - *Constant* (the max value), *Random* (a new value between
  min and max each time), *Sine*, *Triangle*, *Square*, *Sawtooth* (between
  min and max, once per period), *Discharge* (from max towards min with the
  period as time constant, like a battery under load) - with **min**,
  **max**, **period** (s) and **noise** (peak to peak, added on top), or
  *Formula*: one of your own over `t` and the values above it (`y1` ...).

Each value shows where it is right now.

## Simulated power supply

A power supply to try a setup before the real one is there, or to feed a
known voltage into a calculation: *Add device*, the tile **Simulated**, in
its list **Power supply**. It has one to four channels (*Channels*; a dual
supply has two), each 0 to 30 V in steps of 10 mV, and is operated on its
front panel:

- **The LCD** has a block for each channel shown: its name on its colour,
  the annunciators `OUT` (output on), `CV`, `EXT`, `SET`, and the voltage
  measured. With two channels they stand side by side, with three or four
  as 2×2.
- **The knob** of a channel sets its voltage: the mouse wheel, dragging up
  or down or the arrow keys turn it in steps (*Step*), with Shift held in
  fine steps (*Fine step*); a double click opens a field on the knob to
  type the voltage, Enter takes it, Esc leaves it. While it turns the LCD
  shows the setpoint with `SET` blinking, two seconds after the last turn
  the measured voltage again.
- **OUT** switches the channel's output; its LED is green while it is on.
  **All OUT off** (with more than one channel) switches every output of
  this supply off. The outputs are always off when
  the supply is opened; the setpoints stay as they were.
- The handle at the lower edge folds the knobs and keys away and back
  (also **Hide controls** in the right-click menu). In a window too low
  for them they fold away by themselves and come back with room; folded
  with the handle they stay folded. The generator's front does the same.
- **E-Stop**, red at the right end of the status line, is there while a
  device with outputs is open: the emergency off. It switches every output
  of every power supply, generator, load and relay card off at once, also one set by a
  logic node (`EXT`); **Ctrl+Pause** does the same from every window of
  QtDMM, also while a dialog is open (but not in the file dialog of the
  system). A channel hidden in the settings goes off too when it is on. Scripts
  that run are stopped and may switch nothing on any more. *Automatic control
  locked* appears in the status line, and until you click it or restart QtDMM
  alarms switch off only, the scripts they start may switch no outputs, and
  SCPI clients can neither set nor switch on outputs nor start scripts. You
  can switch on by hand. Without a device with outputs open Ctrl+Pause locks
  nothing.
  *All outputs off* appears once the devices have confirmed it. One that has
  not after 2.5 seconds is named in red in the status line (*NOT CONFIRMED
  OFF*): switch it off at the device. QtDMM goes on sending the command, also
  when the device was disconnected and comes back, until it is confirmed or
  you switch the output on again. Supplies QtDMM only reads (Manson, Motech,
  GW Instek ...) it cannot switch off.
- **Closing:** a new empty bench, another project or another bench switch the
  outputs of the devices they close off first and wait for the answer, 2
  seconds at most; a device that does not confirm it is named. *Remove from
  bench* asks first when an output is on (also a hidden one): switch it off
  and remove, or leave it on; it waits the same way for an output just
  switched off. **Quitting**
  switches off what scripts, SCPI clients and alarms switched on, as nothing
  watches over it any more. Outputs you
  switched on yourself stay on when QtDMM quits, and when you disconnect a
  device.

A real power supply (the OWON SPM series) has the same front, with more.
The SPM has a multimeter in the same case: it gets a window of its own,
*OWON SPM6103 · Multimeter*, beside the supply's (*· Power supply*). The
first time the device connects both open; after that the bench keeps
which are open. Both go through the one connection. Under *Bench* in the
sidebar the device has a row for each function with its values below it;
a double click on one shows its window, also one that was closed. What
tripped (OVP ...) shows at the supply's row too. In the graph's legend and
the readings table the values go by *OWON SPM6103 · Multimeter*.


- A second knob sets the **current limit**.
- **OUT** asks first, naming the voltage and the limit the device has
  (*Switch the output on (4.90 V, limit 1.000 A)?*). **ARM**, the toggle
  switch at the lower left, leaves the question out: while it is up, OUT
  switches at once and its key is framed red. ARM is not kept: it is down
  again after disconnecting, after the emergency off and with another bench.
- **OVP/OCP** at the lower left shows the protection thresholds under the
  knobs: above them the device switches the output off by itself. The LCD
  then shows what tripped (`OVP`, `OCP`, `OTP`) until the output is on
  again; **OUT** switches it on again.
- While the supply settles on a new value it does not answer. Turns made
  meanwhile are collected, the last value goes once the device answered
  (`SET` blinks until then); the front stays live.
- After connecting, the LCD shows the device's setpoint once, the value
  turning starts from. With a single channel **E-Stop** switches
  its output off without asking.

Each channel's measured voltage is a value as a meter's, `CH1 U` ... in V:
in the graph, the table, alarms, the limit test (its verdict shows in the
channel's block) and calculated values. An output off gives 0 V.

Its settings (the gear on the front panel, or *Settings...* in the sidebar)
have per channel: **shown** (a channel not shown is neither on the front
panel nor recorded, and QtDMM never switches it), its **colour**, the
**lowest** and **highest** voltage the knob sets, and the knob's **steps**.
All 0 at first, **A worse supply** makes it less than ideal:

- **Rise time** - from 0 V to the setpoint when the output goes on (and per
  step up); **Fall time** to 0 V when it goes off (and per step down).
- **Overshoot** - above the setpoint after a rise, in percent of the step;
  it settles within about one rise time.
- **Ripple** (mV peak to peak) and **Noise** (mV) while the output is on.
  A new value comes every 250 ms, too seldom to show a 100 Hz hum: the
  ripple shows as a band of random values, not as a sine.
- **Drift** - mV per minute away from the setpoint since the output went on.

Current, a current limit with CV/CC, a load and protection (OVP, OCP) will
follow; so will real supplies on the same front panel.

## Simulated function generator

A function generator to try a setup before the real one is there (the
generator of the OWON SDS215S has the same limits): *Add device*, the tile
**Simulated**, in its list **Function generator**. It has one or two
channels and is operated on its front panel:

- **The LCD** has a block for each channel shown: its name, the shape as a
  symbol and a word (`SINE`, `SQUARE`, `RAMP`, `PULSE`, or the name of one
  of the other shapes), `OUT`, `EXT` and `SET`; the frequency big with its
  prefix (Hz, kHz, MHz), amplitude (peak to peak) and offset below it, and
  the duty cycle of a pulse or the symmetry of a ramp in the last row.
- **The shape keys** choose sine, square, ramp or pulse; the key after them
  opens a menu of the other shapes (sinc, gauss, stairs up and down,
  exponential rise, haversine).
- **The knobs** set frequency, amplitude, offset and - for a pulse or a
  ramp - duty cycle or symmetry. The frequency knob steps 1-2-5 (1 kHz,
  2 kHz, 5 kHz, 10 kHz), with Shift by 1 in its third digit; a double click
  opens a field that takes `2.5k` or `1 MHz`. The others turn in steps
  (*Amplitude step*, *Offset step*), with Shift in fine ones. Offset and
  amplitude leave room for each other: the output stays within ±3 V.
- **OUT** switches the output; the outputs are always off when the
  generator is opened. **E-Stop** in the status line (see above) reaches
  it too.

QtDMM reads every 250 ms and cannot show a 1 kHz sine. So the generator
gives what a meter at its output would read, as values like a meter's -
at most four in all, chosen in its settings under **Values**:
`CH1 Vrms` (the AC part's RMS, as a true RMS meter), `CH1 Vpp`, `CH1 f`,
`CH1 Vavg` (the mean, the DC part: the offset, a pulse's mean with its duty cycle)
and `CH1 u`, the voltage at this moment - up to 0.5 Hz only, where the
graph then shows the real curve. With one channel Vrms, f, Vavg and u are
given at first, with two Vrms and f of each. An output off gives 0 V; the
frequency stays.

Its settings (the gear on the front panel, or *Settings...* in the sidebar)
have per channel: **shown**, its **colour**, the **highest amplitude** and
**highest offset** the knobs may set (to protect what is connected) and the
knobs' **steps**; the **Values** each channel gives; and, all 0 at first,
**A worse generator**: a **frequency error** (ppm), an **amplitude error**
(%), a **cutoff** above which the amplitude falls (first order, -3 dB
there) and **noise** on the voltages.

## Simulated electronic load

An electronic load to try a test before the real one is on the bench: *Add
device*, the tile **Simulated**, in its list **Electronic load**. It draws
from a source of its own - a voltage behind an internal resistance, 12 V
and 0.5 Ω at first, set in its settings - so each mode does what a real
load does. It has one channel of 40 A, 150 V and 400 W and is operated on
its front panel:

- **The LCD** has the channel's name, `ON` (the input), the mode `CC` `CV`
  `CR` `CP` (one lit), `EXT` and `SET`; the voltage and the current big, and
  below them the power at the left and the setpoint of the mode at the
  right, in its unit (A, V, Ω, W).
- **The mode keys** CC (constant current), CV (constant voltage), CR
  (constant resistance) and CP (constant power); the mode in use is in the
  channel's colour.
- **The knob** sets the setpoint of the mode, in its unit; for CR it turns
  in decades. Turning shows the setpoint with `SET` blinking.
- **IN** switches the input; it is always off when the load is opened.
  **E-Stop**, on the front and in the status line, switches it off too.

With the source of 12 V behind 0.5 Ω: CC 2 A gives 11 V, CV 10 V draws 4 A,
CR 5.5 Ω draws 2 A; CV above the source's voltage draws nothing, CP takes
at most E² / 4 Ri (72 W). Above 400 W the load switches its input off and
shows `OPP` at the right end of the LCD; IN asks with it and switches the
input on again. Its values are `U`, `I` and `P`, as a meter's.

## Simulated relay card

A relay card to try the alarms and scripts that switch a pump or a lamp
before the card is on the bench: *Add device*, the tile **Simulated**, in
its list **Relay card**. It has 1 to 20 relays (4 at first); they switch at
once, nothing is behind them. The first 16 relays are values too, 1 on and 0
off, named as the relay, for the graph, the table, alarms and other nodes; an
alarm can switch any of them ([Alarms](alarms.md)).

**The LCD is the front:** one tile per relay, with its number and name and
its state - `ON` lit, `OFF` as a ghost. Up to 4 relays stand in one row
(3 and 4 two by two where there is little width), then 2 × 4, 3 × 4 and
4 × 5; from 9 relays a ring, filled when on, shows the state, from 13 the
name only where it fits (else in the tile's tooltip).

- **A click** on a tile switches the relay, as does **Space** on the tile
  with the focus frame (the arrow keys move it, F2 renames). Off never
  asks. On asks first when *Ask before a relay goes on* is ticked in the
  settings, unless **ARM** is on or the relay is left out of the question.
- **All off** switches every relay shown off, but for those exempted - a
  fan that must keep running. **E-Stop**, on the card and in the status line
  (Ctrl+Pause), switches every relay off, the exempted ones too.
- **The status row** above the tiles shows `ARM`, the relays that failed
  (`ERR 1`) and those exempted (`⊘ 2`).
- **A tile's states** are told apart without colour too: `? --` in a
  dashed frame while it is not known (a real card before its first answer),
  blinking while a request waits for the card's answer, `ERR` when it was
  not switched (the reason in the status line and the tooltip), `⊘` before
  the state when *All off* leaves it.
- **The right click** on a tile: *Rename...*, *Exempt from “All off”*, *Ask
  before on* and *Hide*.

Its settings (the gear) have the name, the number of relays, *Ask before a
relay goes on*, and a row per relay: name (empty: R1, R2 ...), shown,
exempted from *All off*, asked before on. Every relay is off when the card is
opened.

## Integral

The energy a load took, the charge into a battery, the light a plant got:
*Add device*, the tile **Calculated**, in its list **Integral**, or
*Integrate...* in the menu of a value (a right click on it in the sidebar
or a view: the assistant starts at its settings). It sums up one value
over time:

- **Value** - open a device in the list and choose one of its values.
- **Unit** - the value's unit times hours: W gives **Wh**, A **Ah**, lx
  **lxh**, any other its unit with an `h`. A prefix may be chosen: `kWh`,
  `mAh`.
- **Gap after** - two readings further apart than this, or one without a
  number (OL, ----), are a gap: the sum pauses over it and goes on after.
- **Start at 0 when a recording starts** - on by default: the recording
  shows the energy since its start.
- **Start at 0 when the value rises above** a threshold - e.g. from the
  moment a load is switched on. Staying above it does not start it again;
  a value that wavers around the threshold starts it at each rise, so put
  the threshold clearly between off and on. It is in the value's base
  unit, shown beside the field: 0.5 A for 500 mA.

The key **0** on its front panel, *Set integral to 0* in its context menu
in the sidebar, the button *Set to 0* in its dialog and SCPI
`QTDMM:NODE:RESet` start it at 0 by hand. After a restart of QtDMM it
starts at 0; changed settings keep the sum as long as the value stays the
same. **HOLD** on its front panel keeps its sum and adds nothing until it
is pressed again; it stays held with the next start.

A reading in another unit than the sum's - the meter switched from W to
V - adds nothing: the sum pauses, and its status says *Unit does not fit:
V instead of W*.

Each new reading of the value adds the trapezoid since the one before: the
mean of both times the time between them.

## Logic node (script)

When a formula is not enough - a value with a memory (a switch with
hysteresis, a counter, an average over time) or one with cases - let a
small script compute it, of blocks or in [Python](python.md): *Add device*,
the tile **Calculated**, in its list **Logic node (script)**.

- **Inputs** - as for a formula: v1, v2 ... The first one ticked leads:
  each of its readings calls the script once.
- **Script** - one of the project's or your own scripts; scripts of blocks
  are listed once they have the start block **logic node**. **New...**
  asks for blocks or Python: blocks start with the start block, Python
  from a template. The script editor opens when you close the dialog
  (with **New...** or **Edit**). After you changed the script, press
  **Restart** on the device, or **F5** in the script editor: it starts the
  logic nodes running the script anew.
- **I know where this script comes from: run it** - shown for a script that
  came with a project: it runs only after you ticked it, as from the
  *Scripts* menu.
- **It may set power supplies and function generators and switch their
  outputs** - for this script, as for one from the menu.
- **Time limit of one computation** - a script that does not answer in
  time gives a gap and says so; it goes on with the next reading.
- **Computes** - **at each reading of the leading input**, or **every**
  so many seconds: then the script also computes without inputs, as a
  generator.
- **Maximum age of an input** - an older reading is no value: `None` in
  the script.

The script runs as its own Python process for as long as the bench is
open; it keeps its variables from one reading to the next. Its `print()`
goes to the script console, its errors are shown on the device. The LED
**alive** is lit while it runs, the key **Restart** starts it anew (after
you changed it). The values it computes and their units are what the
script names; they appear once it ran the first time.

```python
import qtdmm.node as node

state = {"on": False}

@node.step
def step(v, t):          # v.v1, v.v2 ... (None: no number), t in s
    if v.v1 is None:
        return {}        # a gap
    if v.v1 > 25.5:
        state["on"] = True
    elif v.v1 < 24.5:
        state["on"] = False
    return {"on": 1.0 if state["on"] else 0.0}

node.run(outputs={"on": ""})   # the values and their units
```

`v.v1_2` is the second value of input 1 (its `v1.2` in a formula). A
value missing in the returned dict, or `None`, is a gap. Units with a
prefix work as in a formula: `{"p": "mW"}` and the script returns mW.

The templates of **New...**:

| Template | Inputs | Values |
|---|---|---|
| Two-point control (hysteresis) | v1 | on: 1 above 25.5, 0 below 24.5 |
| Counter: how often above a level | v1 | count |
| Dew point from temperature and humidity | v1 °C, v2 % | dewpoint (°C), frost: 1 below 0 °C (frost point over ice) |
| Moving average, minimum and maximum | v1 | mean, min, max over 10 s |
| Charge and discharge phase of a battery | v1 current (A) | phase (1, 0, -1), charge (Ah), phase_s (s) |

The constants at their top (levels, window) are meant to be changed.

**Without Python: blocks.** In the script editor (*New script...*, with
blocks) the category **Node** has the start block **logic node**:

- **values** - one block **value** *name* **unit** *unit* for each value
  it computes.
- **at the start** - what is done once, e.g. **set** a variable to 0.
- **at each reading** - what is done with each reading: **input** *n*
  **value** *k* is v*n* (k = 1) or v*n*.*k*, **input** *n* **has a value**
  tells whether it has one, **seconds since the start** is t, **set value**
  *name* **to** ... gives a value its result.

Variables keep their value from one reading to the next. Saving the blocks
writes their Python next to them (*name*.py); choose *name* (blocks) as the
script, and after a change **Restart** the node.

## Setpoint

A *setpoint* node turns a value into a setting of a power supply, a
function generator or an electronic load: **Add device → Calculate →
Setpoint**. Choose

- the **value** that sets, in the target's unit - a formula (a ramp, a
  step), a [logic node's](#logic-node-script) output or a meter's value;
- the **device**, its **channel** and what it **sets**: the voltage or the
  current limit of a supply, the frequency, amplitude, offset or duty
  cycle of a generator, the setpoint of a load's mode (current, voltage,
  resistance, power) - a real one of My devices or a
  [simulated](#simulated-power-supply) one. A load keeps a setpoint per
  mode and the node leaves its mode as it is: set in another mode, the
  LED's tooltip says the load does not draw by it;
- **limits**: below or above them it sets the limit (empty: the device's);
  the display keeps the number, the LED's tooltip says it is at its limit;
- a **step**: a new setpoint goes out only when it differs by this much
  from the last one sent (empty: any change);
- **every**: how often it looks at its value (0.5 s by default); a reading
  older than **gap after** counts as no input;
- **without input**: hold the last value, set a fallback value, or switch
  the output off.

While the node runs, the channel shows **EXT** on the front panel: its
knob and SCPI's `SOUR` commands are locked, only the node sets it, and the
knob's tooltip names the node. With the output off the supply's display
shows the setpoint, not the 0 V it measures. A second node on the same
channel is refused (*Channel taken*). Switched off, closed or deleted, the
node lets the channel go; the value stays.

For a ramp or a step, make a [formula](#formulas) first and choose its
value here.

The node **never switches an output on** - that stays with you. **All
outputs off** (or a lost connection) stops it (*Stopped - Continue*) until
you press **Continue** on its front panel. Before a node sets a real device for
the first time, QtDMM asks once; a simulated one is set without asking.

## Entries from before

The models **QtDMM / Simulated meter** (Virtual meter before 26.2) and
**QtDMM / Calculated value** of earlier versions open as simulated and
calculated values: a simulated meter keeps its waveform and its further
values, a calculated value takes the devices its formula names (by their
names in My devices, *UT61E Bench* as `ut61e_bench`) as its inputs. Their
settings stay as they were until you save them in the dialog. One that
names a device no longer in My devices does not open and says which;
*Info and settings* lets you set it up anew.

## When an input is missing

While an input is not connected, has not delivered a reading within the
maximum age, or shows *OL*, a value that needs it has no number: the
display shows dashes, the graph a gap, and the status says which input it
waits for. The other values go on.

A result is computed at the time of the leading input's reading, with the
others' last readings. An input that is itself calculated from the leading
device is waited for: its result of the same reading is taken. *Record* records the open devices together, on one
time base (see [The recorder](recorder.md)); every CSV export carries
timestamps.
