# The recorder

The recorder graph — shown with the **Graph** button in the toolbar, hidden by
default and brought up automatically when a recording starts — shows
every reading of the meter's primary value, at the time it came: a short
spike between two others is kept, and a slow meter is drawn from reading to
reading. What it records is the value in base units — a reading of 12.3 mV
is stored as 0.0123 V — so the curve stays continuous when the meter
changes range.

## Live, recording and view

The graph is in one of three modes:

- **Live** — right after connecting the graph runs with the meter: it
  holds the readings of the last recording length, or of the last hour
  when the recording has no length, and older ones fall out on the left.
  A shorter time span for a while loses nothing: back on **All** the curve
  still starts where Live started (up to the hour). The newest
  reading is at the right edge. Live starts with **All**: the graph shows
  what there is and grows with it up to the recording length (or the
  hour). The time begins with the first reading, so the curve starts at 0
  also when the meter took a while to connect or after *Clear*. Live is no recording: there is
  nothing to lose, and leaving it asks nothing.
- **Recording** — the red dot above the graph, *Record* (Space, in the
  menu) or *Start recording* in the graph's right-click menu asks
  how long to record, with the last length ready: Enter starts it, *Until
  Stop* (the choice at first) records until you stop it. Then it clears the
  graph and records with the next reading, until the length is reached or you
  press the button again (now a red square ■). Beside it stands, in bold,
  `Recording · 0:00:42`. A recording keeps all its readings from the start,
  up to two million; beyond that the oldest go.
- **View** — a recording that ended, or a file loaded with *Import*,
  stands in the graph to zoom, scroll, save and export. Top left in grey
  stands where it comes from: `Recording of 06.10.26 14:32 · 10:00`, or
  the file's name.

*Live* beside `Stopped` above the graph, or *Back to live* in its
right-click menu, goes back to Live from View. Going back to Live, starting a new recording
and importing a file ask first when the readings viewed are not saved yet:
**Export data first**, drop them, or cancel.

*Export* while live saves what the graph holds up to now.

The time axis runs on smoothly with the clock, also between two readings of
a meter that sends one a second: live, and while recording with the end of
the recording in view. A slow computer draws it less often by itself.

## The grid of the export

**Settings → Recording** (Ctrl+F8) sets:

- **Grid of the export** — the rows of the [export](#export-and-import), in
  tenths of a second, seconds, minutes, hours or days: one row per
  interval, the average of the readings in it, each weighted with how long
  it was shown. A reading counts until the next one, at most until it
  [goes stale](#gaps). The graph always shows every reading.

How long a recording runs is asked when you press *Record* (see above).

**Settings → Graph** sets the visible window (**Time axis**) and the
vertical scale (**Y axis**: automatic, or a fixed minimum and maximum). The
automatic axis fits the data closely; **Include zero line** keeps zero on it.

The status bar shows how much is recorded and the recording's length, the
time left until the length stops the recording, and whether it records:
`0:42 / 10:00 - 9:18 left - Recording`. While live it shows how much the
live graph holds and the time span shown (the recording length, if one is
set): `12:30 / 1:00 - Live`. Its tooltip says what the numbers are.

The vertical axis is in the unit that suits its range - mV for an axis up to
0.4 V. A meter that changes range (V, mV) does not change the axis.

## Starting and stopping

Three ways to start, chosen under **Start** on the Recording page:

- **By hand** — the red dot above the graph, *Record* in the menu (Space) or
  the graph's right-click menu. With several devices connected, *Record*
  records all of them on one time base; the red dot and *Start recording* in
  the graph's menu only those whose
  values the graph shows (the others stay Live). A device opened while it
  records joins when the graph shows a value of it.
- **At a clock time** — recording begins at the given time of day.
- **At a threshold** — recording begins when the reading crosses a
  threshold, rising above it or falling below it. The threshold is drawn
  into the graph as a line you can drag. With **Pre-trigger** the recording
  reaches back by the time set there: it takes the readings of that time
  from the live graph, so the recording shows how the value got to the
  threshold, and a green mark shows where it crossed. The length counts
  from the crossing.
  With more than one value - of one meter, or of the devices connected
  beside the window's - a list in front of the edge chooses the value the
  threshold watches (start a recording of the voltage when the current
  rises above 5 A, also of another device). Its device then leads the
  recording: the threshold, the clock time and the length are its, and all
  the others start and stop with it. A value of a device not connected now
  stays chosen and is marked so. The recording keeps all values; the line
  in the graph is only drawn for the main value.

A recording started at a clock time or a threshold runs for the length
last chosen when *Record* asked.

The predefined time and the trigger wait while the graph is live. A
recording that ended stands in View and is not overwritten by the next
crossing: press ▶ *Live* to wait for the next one. *Record* starts at once
in every mode.

*Clear* (Ctrl+Del) empties the recording, or the live graph; in View it
goes back to Live. QtDMM warns before you lose unsaved data
by clearing, importing, going back to Live, starting a new recording, switching to another device or
quitting; the warning can be switched off under
**Settings → General → At program exit**.

[Alarms](alarms.md) can start and stop the recorder as well, on any of
their conditions. Such a start - and one from the [SCPI server](scpi-server.md) - asks
nobody: a recording
running goes on instead of starting afresh, and a recording shown that is
not saved yet stays; the status bar says why the start was ignored.

A recording measures one thing. When you switch the meter to another
function while it runs - V DC to Ω, DC to AC, °C to °F - the recording
stops, the status bar says what changed, and an orange mark in the graph
shows where. *Record* begins a new recording in the new function. The
stopped one keeps its unit, on the axis and in the export. A change of the
range or prefix (mV to V) is no new function; the recording goes on.

## Gaps

Where the meter showed no value, the curve has a gap instead of a line:

- **OL** - the reading was out of range (overload).
- **No value** - the meter stopped sending, or the connection dropped.
  QtDMM learns how often the meter sends and takes a value as gone after
  three of its intervals (at least 1 s, at most 30 s). The digital display
  and the needle meter fade their value at the same time.
- **No number** - the meter shows dashes or nothing instead of a number
  (`----` of an APPA, `--` of a Victron's time to go while charging, the
  field strength of a ZOTEK's NCV). The display shows what the meter shows,
  the needle rests.
- **Fault** - the meter shows a fault word instead of a number (`FUSE`,
  `Er`, `PROBE`, `BATT` of an APPA). The display shows the word, the status
  line says it, and the graph and the readings table get a red mark where
  it began.

The strip of meter states at the bottom of the plot (see below) has a lane
for the gaps and tells their causes apart by a hatching and a word each:
**no value** (the meter fell silent for longer than its rhythm allows),
**connection lost** (the port went away, QtDMM reconnects), **paused**
(QtDMM gave the port away on purpose, to an alarm's program with
*Disconnect first*), **no number** and **fault**. A recording saved keeps
the cause (`LOST`, `PAUSE` in the column `flags`).

Hovering over a gap shows "OL", "fault", "no value", "connection lost" or
"paused". In the export, an interval
that holds some values and some gaps is the average of the values there
were; the integration curve carries on across a gap.

## Looking at the data

- The buttons at the top right of the graph set the time window: **All**
  shows the whole recording so far and grows with it, **1 min**, **5 min**
  and **30 min** show the last minutes. Buttons longer than the recording
  (its length, or what a stopped recording or a file holds) are left out.
  Zooming ends **All**; the window set under **Settings → Graph → Time
  axis** stays the start. While a recording runs and the graph shows its
  end, the graph follows it; scroll back to stay at a part.
- The **overview** below the graph shows everything the graph holds, the
  part on screen between two brackets - of the value on the left axis, the
  main one unless it is off (see *Other values of the meter* below). Each
  pixel shows the lowest to the highest reading there, so a short spike
  stays visible in a recording of hours. A red band along the top marks an
  overload, hatching a gap, dots on the bottom edge the alarm marks. Drag
  the part between the brackets (or click beside it) to move there; drag a
  bracket to widen or narrow the window. Moved back while live, the graph
  stays at that part (`Live paused` top left) while the readings go on; a
  click at the right end of the overview, a time button or *Live* follows
  the newest reading again. **Overview** in the ⚙ page (Display) switches it
  off: the scroll bar is back. Whether it shows is kept with the window
  layout and in a saved bench.
- **Min/max band** in the ⚙ page draws a faint band behind the
  curve: at each point the lowest to the highest the curve reaches within
  four pixels to either side. It shows how much a value scatters around
  the curve, as wide on screen at 1 minute as at 1 hour. It is off at
  first; whether it shows is kept with the window layout.
- **Other values of the meter:** a meter with a second display (the
  temperature of a hygrometer or an anemometer, the frequency of a UT61E,
  the second value of a Victron or a Fluke 45) shows it as another curve,
  recorded with the main value on the same time axis. Each value has a
  colour of its own; a legend centred above the plot names the curves (in a
  narrow graph with shorter names: first without the device's vendor, then
  without the device, at last the units alone). Zoomed far out, with more
  readings than the plot has pixel columns, a curve
  becomes a band from its lowest to its
  highest reading: a faint fill with the outline in the curve's own dashes,
  so it is still told apart without its colour and every peak stays
  visible. Zoomed in again it is a line. A value in
  the main value's unit shares its axis, the first other unit gets an axis
  on the right with a scale of its own, a third unit a third axis outside
  it. The titles of the right axes ([°C], [kHz]) are in the colour of their
  first curve, so it is clear which axis is whose. Like the left axis, a
  right axis takes the prefix of the range it shows: 12 kHz reads 12 under
  [kHz], 3.5 mV 3.5 under [mV]. The curve stays one curve when the meter
  changes range (Hz to kHz, V to mV); a value in mV shares the axis of a
  value in V. **[Hz] Fixed** in
  the ⚙ page's group **Axes** fixes the axis of a unit, left or right
  (*Auto*: automatic): a minimum and a maximum, 49.5 to 50.5 Hz
  say, while the other axes scale themselves. The axis then shows that
  range, whatever the readings do. It is kept per unit with the window
  layout and in a saved bench. At most three units are
  drawn at a time: putting a value in a fourth unit on an axis switches off
  the curves of the unit there. When the second display
  changes what it shows (Hz to %), its curve ends and a new one begins; the
  recording goes on. The other values are off at first, so the graph shows
  the main value as before: the menu of a value in the sidebar (**Graph**,
  see [The meter's values](my-devices.md#the-meters-values)) puts each of
  them on the left, right or third axis or switches it off - the main value too. Without it the left axis takes the unit of the
  next value shown (the temperature of a CO2 meter, say), and the reference
  line, the band and the cursors' level lines follow it: they are of the
  value on the left axis. The trigger line belongs to the main value and
  goes with it. Every change sets the axes and
  scales afresh from the curves shown; the recording stays as it is, and
  the main value is still recorded and exported. The choice is kept with
  the window layout. They are recorded either way. The statistics beside
  the graph show every value drawn; the overview shows
  the value of the left axis (with none there the first one on the right),
  in its colour. With none of the graph's device (the device of its first
  value) on the left axis, the first value of another device there is the
  left axis' value: the overview, the reference line, the cursor levels
  and the PASS/FAIL band are then that device's; the triggers are the main value's. The export of a recording has all
  values of every device that recorded, also those switched off here (see
  [Export and import](#export-and-import)).
- **Mouse wheel** zooms the time axis; the **middle button** drags it. On the
  keyboard: Ctrl++ / Ctrl+- zoom, Ctrl+0 shows the whole recording, after a
  click into the graph also `+`, `-`, `0`, the arrow keys, Home and End (see
  [Keyboard and mouse](keyboard.md)).
- **Copy image** (right-click menu **View ▸ Copy**, or Ctrl+Shift+C) puts a picture of the graph
  on the clipboard.
- **Export image...** (right-click menu **View ▸ Save as...**) writes the graph to a file: **SVG** or
  **PDF** keep the curve, the axes and their labels as vectors, so they stay
  sharp at any size and can be edited in Inkscape or dropped into a document;
  **PNG** and **JPEG** are pixels. The picture is what the graph shows, so zoom
  and pan first.
- Hovering shows a crosshair with the time as the axis counts it (to the
  millisecond; the clock time is in the tooltip) and the value on the left
  axis of the reading at the cursor.
- The **reference line** is off at first. The ⚙ page's group
  **Reference line** puts it across the graph, at 0 for instance: it shows
  whenever 0 lies inside the vertical scale, with its value small at the
  right end (`0 A`), so a current that charges and discharges, or a voltage
  around zero, reads against it at a glance. The phosphor colours draw it
  with their fine scale.
  Drag the line to move it: it snaps to 0, to the mean, minimum and
  maximum of what the graph shows, to the thresholds of the alarms and to
  the limits of the [PASS/FAIL test](limit-test.md); in
  between it takes the value where you let go. The menu chooses the same,
  and **Off** hides the line again. On the mean, minimum or maximum the
  line follows the readings and says what it is (`mean 1.83 A`). Where it
  stands is kept with the window layout and in a saved bench.
  **Add a line at ...** in the same menu adds up to four more lines at
  fixed values, dashed, where the menu was opened; drag them like the first one, **Remove the line at ...**
  takes one away. The window layout keeps them.
- **Crossings:** where the curve of the left axis crosses a reference line
  in the window shown, a small hollow triangle marks the place, pointing up
  where the curve rose through the line and down where it fell; the line's
  label counts them (`1.2 V · 8×`). Crossings closer than three pixels
  count once. A line on the mean, minimum or maximum gets none - a noisy
  curve crosses its mean at every other reading. **Mark the crossings** in that group
  switches the marks off; kept with the window layout.
- **Outliers:** the ⚙ page's group **Outliers** leaves single wrong readings out of the
  drawing - a contact that bounced, a spike from a motor starting. The
  recording, its export and the readings table keep them; the line runs
  from the reading before to the one after.
  - **More than n σ from their neighbours...**: a reading further from the
    mean of the 25 readings on each side of it than n times their
    standard deviation (n = 3 at first). Neighbours rather than the whole
    window: a drifting value keeps its ends, and Live need not draw
    everything anew with each reading.
  - **Spikes larger than...**: a reading further than the given amount
    from both the reading before and the one after it, the same way. A
    step to another level is away from one side only and stays; the
    newest reading shows until the next one comes.
  - **Outside limits...**: below a minimum or above a maximum.

  Spikes and limits are in the unit of the left axis and leave curves in
  other units alone; σ applies to every curve. The statistics leave the
  hidden readings out too (`Shown 28 s without 2 outliers`), and the top
  left of the plot says how many are hidden in the window. **Show all**
  draws them again; the choice is kept with the window layout.
- **Time cursors:** a click into the graph sets cursor **A**, Shift+click
  cursor **B** (or **Cursor A here** / **Cursor B here** in the right-click
  menu); drag them to move them, Esc or **Remove time cursors** in
  the right-click menu takes them away. The statistics beside the graph
  show the time and the values drawn at each cursor and, with both, the
  time between them and for each value its change (Δ), its mean, standard
  deviation (σ), minimum, maximum, the number of readings and for a
  current or a power its integral, in Ah, Wh or VAh - the charge a battery
  took between two points, for instance. When a value
  changed what it measures in between (Hz to %), the values are of what it
  measures at the later cursor.
- **Statistics:** beside the graph, on its left, a column with the
  cursors (as above) and, under **Shown**, each value's mean, σ, minimum,
  maximum, peak-peak and number of readings over the window the graph
  shows; it follows the readings a few times a second. It is hidden at
  first: the **Σ** button at the left of the time bar opens the side area with
  the statistics and closes it again; which page is open is kept with
  the graph (window layout and bench). *Settings → Graph → Statistics* puts
  it left or right of the graph, for every graph. The mean and σ weigh each
  reading for as long as it held.
  The numbers of a value share one prefix and one number of decimals, so
  they stand below each other (3.000 V, 0.075 V), a unit stays with its
  number, and a long name is cut. A cursor's time is given as the time axis
  counts it (16.874 s); the tooltip of the column has the clock times.
  Curves of other devices in the graph are listed too, under the device's
  name.
- **Meter states:** a strip at the bottom of the plot shows what the meter
  reported with the readings of the value on the left axis, as bars over
  the time it held: **HOLD** (the display was frozen, the flat line is no
  measurement), **MIN**, **MAX** or **PEAK** (a stored extreme, not the
  value at that time), **REL** (a difference to a reference) and **OL**
  (overload). Each state has a lane, a colour and its name in the bar; the
  line under the mouse names the state of the reading. Without such a state
  in the window there is no strip. **Meter states** in the
  ⚙ page switches it off, kept with the graph. A recording saved
  keeps the states (see Export), so a file loaded shows them again; files
  written before 27.1 have only OL.
- **The time bar:** on the left Σ the statistics, ⚙ the display
  settings and ✎ a note now; on the right what the graph shows (*Live*),
  the time buttons and the pause button that holds the picture. The bar
  and the side area keep the window's colours, legend and plot the
  graph's. Σ and ⚙ open the side area with their page; the same button
  again closes it, the other one switches the page. The ⚙ page works at once: the switches **Overview**,
  **Min/max band**, **Meter states** and **Patterned lines**; below them
  groups that fold open: **Axes** (a row per unit: *Auto*, or *Fixed*
  with its minimum and maximum - empty while automatic, the axis' range
  shown faintly; below, when there is a choice, each value's axis:
  Automatic, Left, Right or Third), **Reference line** (the line, up to four
  further lines at fixed values, and whether the crossings are marked) and
  **Outliers** (show all, more than n σ from their neighbours, spikes
  larger than a step, outside limits); at the bottom **More settings...**
  (*Settings → Graph*). The page scrolls when the graph is low. A dashed line across the graph at the
  value of the left axis under each cursor shows the change as the distance between them;
  the cursors' names hang as flags under the graph, at the time labels.
- **Zoom on a frame:** hold Shift and drag a frame over the graph: the
  graph shows its time and its height, on the right axes too. New readings
  leave the height alone. **Undo zoom** in the right-click menu gives back
  the window and the axes of before, **Live** follows the readings again
  with the axes automatic. A drag without Shift does what it did.
- **Notes** mark a moment of the measurement: *Note here...* in the
  graph's context menu sets one where you clicked, N (in the
  graph, Ctrl+Shift+N anywhere) at the newest reading. A note has a title,
  shown on its flag under the graph next to the alarm marks, and an
  optional longer text. The marks are numbered in the order of their time.
  A click on a flag shows its title, time and text, a double click edits
  them - an alarm's or the trigger's mark can get a text too -, and its
  context menu removes the mark. Drag a note's flag along the time axis
  to move it (Esc while dragging puts it back); alarm and trigger marks
  stay where it happened. A note also marks the reading nearest to it in
  the readings table, and that mark moves along. The marks with their text
  go into a QtDMM recording (`.qtdmm-rec`) and into the columns `mark` and
  `note` of a CSV or spreadsheet; a SCPI client sets a note with
  `QTDMM:MARK "title","text"`.
- **Print** (Ctrl+P) prints the graph with a title and comment.

An integral over time (the charge of a battery, the energy of a load) is
no curve of the graph: the statistics give it between the time cursors
for a current or a power, in Ah or Wh.

## More than one graph

**New...** in the list at the arrow of the **Graph** button opens another
graph window (with more than one value to choose from it asks for its values
first); *New graph* in the menu of a value in the sidebar, or dropping a
value on the free area, opens one with that value. A click on the button
shows or hides all of them. In a layout you arranged, a new graph goes
below the last one, as wide as it.

All graphs are alike and show the same readings, the recording is one for
the whole bench: Record, Stop, Live and Clear in any graph act on all. Each
graph has its own curves and axes, time window and zoom, fixed ranges,
time cursors, statistics, reference line, overview, buttons and colours.
One graph can show the last minute while another shows the whole
recording.

- With several graphs the **Graph** entry of a value in the sidebar has a
  submenu for each, by its window's title; a value dragged from the sidebar
  goes into the graph it is dropped on.
- Print, Export, *Save (with picture)*, *Copy graph image* and the zoom and note
  keys work on the graph used last (a click in it, its menu, its window
  active); from a graph's own menu on that graph. *Import* in the toolbar
  and a recording opened from the project go into the graph used last.
- *Settings → Graph → Time axis* sets the time window a new graph starts
  with.
- **Close window** in an added graph's menu removes it; the first graph only
  hides. The window layout and benches keep the graphs with what they show.

## The graph's menu

The right-click menu of a graph holds, from top to bottom (the same order
as in every other window); what it shows and how is in the ⚙ page beside
the graph (see above):

- **Sources...** (the values of any open device), **Load recording...**
  (a file in this graph instead of the devices' readings; **Back to the
  device** returns. A device that starts recording or goes live ends the
  look at the file, and so do *Live* and *Clear* in the toolbar. A value
  dragged onto a graph that shows a file is not taken).
- **Colour scheme**: this graph's colours (see below).
- What the click point means: **Note here...** (a note where you clicked;
  N alone sets one at the newest reading), **Cursor A here** / **Cursor B
  here**, and only when there is something to undo **Undo zoom** and
  **Remove time cursors**.
- **Start recording** / **Stop recording**, and **Back to live** while a
  recording stands.
- **Data**: **Save (with picture)** (the recording as CSV and the graph as a
  picture into the open project; only while one is open), **Export...**,
  **Live in LabPlot**, **Reset** (deletes the readings, asked first when not
  saved).
- **View**: **Hold**, **Copy**, **Save** (the picture into the open project,
  without asking), **Save as...**, **Print...** - the same in every graph
  window. The picture is the legend, the plot and the states' strip, without
  the buttons, the overview and the statistics. **Hold** is also the pause button at the
  right end of the time bar (play while the picture stands); the readings
  go on being recorded.
- **Hide view** / **Close window** last.

## Colours

At the top of **Settings → Graph**, **OpenGL: XY diagram, histogram and
heatmap** lets the graphics card draw those three plots. It is
off at first and still experimental: with several plots open it can leave
artefacts and raise the load. QtDMM takes it at its next start.

**Settings → Graph → Colours** sets the colours of the graph:

- **Neutral** follows the window's design.
- **Scope blue** (the default), **Phosphor green**, **Phosphor amber** and **Chart
  recorder** look like an oscilloscope or a paper recorder. The vertical
  scale has 8 divisions of 1, 2 or 5 units each (1 V, 2 V, 5 V, 10 V, ...)
  and grows to whole divisions. The time axis shows exactly the chosen time,
  in up to 10 divisions of a whole step (10 min: 10 × 1 min, 1 min:
  6 × 10 s); in Live the grid lines run along with the readings, like the
  paper of a recorder.
  The phosphor colours add a fine scale:
  on the reference line, else along the bottom edge, and on the trigger
  of a pre-triggered recording, else along the left edge. They have no
  cross in the middle - it looked like a reference and said nothing.
- **Colour-blind safe** draws on white with the Okabe-Ito colours (blue,
  vermilion, bluish green, orange, reddish purple, sky blue), which stay
  apart with red-green or blue-yellow colour weakness.
- **High contrast** draws white and pure, bright colours on black, the
  curves 1.5 times as thick.
- **Custom** uses the colour buttons that show up beside it.

A curve colour you chose yourself stays in every variant.

**Patterned lines** in a graph's ⚙ page dashes each curve
of another device in a pattern of its own (long dashes, dash-dot-dot,
sparse dots, long-short), so the curves are told apart without their
colours; the meter's own values are dashed, dotted and dash-dotted anyway.
Where the readings lie closer together than one round of a pattern, the
curve is drawn solid: dashes on a dense line only flicker. The legend shows the patterns. It is off at first; whether it is on is kept
with the window layout. The graph's
right-click menu, **Colour scheme**, can choose other colours for this graph
only; *Default* goes back to the setting.

## Export and import

**Export...** (Ctrl+E, also in the context menus of the graph and the
readings table) asks in one dialog what to export - the recording, the
readings table or a picture of the graph -, in which format, and where to:
a file, or the open [project](project-basket.md) with a name made of
date, time and device. It keeps the last choice. For the recording,
**Values** chooses **All devices** (the default: every value of every
meter that recorded) or **The values of this graph** - the curves of the
graph used last, with several graphs the one you clicked or zoomed last.
The main value of the recording is its time base and is always written.
The recording is written in the background, as it was when *Export* was
pressed: measuring, recording, alarms and the emergency off go on, and the
status line says when the file is there. One that takes longer shows there
how far it is, with a key to cancel it: then no file is written, and an old
one of that name stays. One export runs at a time; quitting meanwhile waits
until the file is whole, in a dialog that can cancel it too and has the
emergency off.
*Import* reads in the background too: the graph stays as it is until all of
the file is read, and the key beside the percent cancels it.
The formats of the recording:

- **QtDMM recording** (`.qtdmm-rec`) keeps what a CSV does not: the marks
  (alarms, trigger, your own) and, in its `meta.json`, start, end and
  sample time and each meter that recorded: its name, model and protocol,
  the values with unit and quantity (`voltage.dc`, the same in every
  language) and the meter's own name of a value where it has one, the
  alarms and the limit test (without
  sounds and commands, which are paths of this computer). It is a ZIP of
  the same CSV (`recording.csv`) and that `meta.json`; *Import* reads it
  back with its marks, and saved again it keeps what it said of the
  meters. Unpacked, the CSV reads anywhere.
- **LabPlot project** (`.lml`) opens in [LabPlot](https://labplot.org)
  without its import dialog: a spreadsheet *Data* with the time in seconds
  and one column per value, and a worksheet *Graph* with a plot per unit,
  one below the other on the same time axis, a legend where values share
  one. The axes are scaled to the values; what is no number (OL, a gap)
  stays a gap in the curve. Made for LabPlot 2.12; *Import* does not read
  it back.
- **Live in LabPlot** (in the graph's context menu, while it records)
  lets LabPlot follow the recording as it goes on: QtDMM writes a CSV that
  grows by each row (`… live.csv`, `#time[s];Sim A: value [V];…` as its
  first line, `nan` where there is no number) and a LabPlot project
  (`… live.lml`) with a *live data source* on that file and the graph as
  above; LabPlot reads the file on each change and its plots grow and
  scale along. Both go into the open project, else into
  *Documents/QtDMM*. The columns are those at the start; a value that
  ends is `nan` from then on. When the recording stops, the file has all of
  it and stays; open the project later and LabPlot reads it again. Clicked
  again while it runs, LabPlot opens the same project once more.
- **CSV for LabPlot** (`.labplot.csv`) has numbers only, for
  LabPlot's import or any other analysis program: the time in
  seconds, then one column per value in its unit without SI prefix,
  `time[s];Sim A: value [V];Sim A: value 2 [A]`, an empty cell where the
  value is no number. *Import* does not read it back.
- **Then open in LabPlot** writes the LabPlot project and starts LabPlot
  with it, the graph in front. QtDMM looks for `labplot` in the `PATH`, the Flatpak `org.kde.labplot` and
  the usual place on Windows and macOS; another place is set under
  **Settings → General → Programs → LabPlot**. QtDMM as Flatpak cannot
  start other programs: open the file in LabPlot yourself.

**Rows** says what a row is, in every format: **Every reading** (the choice
at first) writes each reading at its own time, as the graph shows it, a gap
as a row of its own; *Import* reads the times back. **On the grid, averaged**
writes one row per step of the **Grid of the export** in *Settings →
Recording*, the mean of the readings in it. Both begin with the first reading of any
of the devices. *Save (with picture)* writes every
reading. **Excel** and **OpenDocument** write a spreadsheet with
the same columns, at most 1,048,575 rows. In the spreadsheet the timestamps are date cells (shown with milliseconds) and the values
numbers, so charts and formulas work without converting anything; the
header row is bold and stays put when you scroll. CSV is what *Import*
reads back (spreadsheets are not imported; save as CSV from there).

**Columns...** beside the format chooses the columns of the CSV and the
spreadsheets: the timestamp, the time in seconds, the unit and the status
of each value, the limit test, the meter's states (HOLD, REL ...) and the
marks. The values are always written, and one of timestamp and time
stays. Without the unit column a value is a number in its unit without SI
prefix and the unit is in its header (`value [V]`); without the status a
value that is no number (OL, a gap) is an empty cell. The choice is kept;
the button says how many are left out. A QtDMM recording always has all
columns, LabPlot's formats their own. *Import* reads only a complete CSV:
without timestamp, time, unit or status it says so (one without limit,
states or marks reads as one that had none).

**Note** is a note on the whole recording ("Battery discharge, cell #47"),
on more lines if you like. The CSV has it before its header, a line
`# note: …` for each line of the note; a spreadsheet in its first rows,
then an empty row, then the header; the QtDMM recording as `note` in its
`meta.json`. *Import* reads it back, other lines with `#` before the header
are skipped, and the next export shows it again. LabPlot's formats have no
note. A CSV with a note is not read by QtDMM 27.1 and older; without one
the file is as before.

With marks, each row ends with **mark** and **note**: the title and text
of the marks nearest to that row's time (several on one row joined by
` | `). A text with `;`, `"` or a line break is in quotes, as spreadsheets
read it. *Import* brings them back as notes at the row's time - to the
row, not to the millisecond, and alarm marks as notes too; the QtDMM
recording keeps them exactly.

The CSV is semicolon-separated:

```
timestamp;time (s);value;unit;status
2026-09-19T10:00:00,000;0;12.3;mV;ok
2026-09-19T10:00:01,000;1;12.4;mV;ok
2026-09-19T10:00:02,000;2;nan;mV;OL
```

The value is written with an SI prefix and the matching unit, exactly as a
meter would show it. The status says what the value is: `ok`, `OL` or `-OL`
for an overload, `gap` for a [gap](#gaps), `none` when the meter showed no
number and `fault` for a fault word. A value that is no number is
written as `nan` in CSV and as an empty cell in a spreadsheet.

With the [PASS/FAIL limit test](limit-test.md) on, a column `limit` at the
end of the row keeps its verdict: `PASS`, `FAIL HI`, `FAIL LO`, or empty
where the test was off. On the grid a step with a FAIL in it is FAIL, even
when the other readings in it passed. A file read back shows the verdicts
again.

When the meter reported a state with a reading, a column `flags` after it
keeps the states: `HOLD`, `MIN`, `MAX`, `PEAK`, `AVG`, `REL`, several
separated by a space, empty where there was none. A gap has `LOST` there
when the connection was lost and `PAUSE` when QtDMM gave the port away on
purpose. On the grid a step has
the states of all readings in it. A file read back shows them in the
graph's strip of meter states. A recording without any state has no such
column.

The other values of the meter follow, three columns each - `value 2;unit 2;status 2`, then
`value 3` ... - on the same rows. On the grid each is the mean over the step
like the main value; with *Every reading* there is a row at every
reading of any of the values, and each value holds until its next one. Before
a value began, its cells are empty:

```
timestamp;time (s);value;unit;status;value 2;unit 2;status 2
2026-09-19T10:00:00,000;0;12.3;mV;ok;;;
2026-09-19T10:00:01,000;1;12.4;mV;ok;50.02;Hz;ok
```

Since 26.4 every column is named after its device, the graph's first
device too: `Sim A: value;Sim A: unit;Sim A: status`, its second value
`Sim A: value 2` ..., its PASS/FAIL verdict `Sim A: limit`; the values of
the other devices follow the same way (`Sim B: value` ...). A `;` in a
device name is written as `,` (it is the CSV's separator), so after
loading such a device is named with `,`. A recording is
written whole: every device that recorded with all its values, whichever
the graph shows - as `QTDMM:RECord:SAVE` at the meter that leads it writes
it - and all of them count as saved then. *Export* while live, or of a file
viewed, writes what the graph has. Files without the names (before 26.4)
are read as before.

```
timestamp;time (s);value;unit;status;Sim B: value;Sim B: unit;Sim B: status
2026-09-19T10:00:00,000;0;12.3;mV;ok;;;
2026-09-19T10:00:00,500;0.5;12.3;mV;ok;1.02;A;ok
```

*Import* (Ctrl+I) reads such files back, scaling the values into base units
again; the other values come back as curves (switch them on in the
sidebar), another device's values as curves of their own with its name in
the legend, until *Live* or the next recording. It also accepts files without the status column (`nan` is a
gap there) and the tab-separated format of QtDMM versions before 0.9.5. The
unit of the first row becomes the graph's unit.
