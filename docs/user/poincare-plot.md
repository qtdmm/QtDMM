# Poincaré plot

The Poincaré plot shows how much a reading scatters. Every reading is a
point: its value x(n) to the right, the value of the next reading x(n+1)
upwards. A perfectly steady value is a single point on the dashed diagonal;
real readings make a cloud, and its shape says what kind of scatter it is:

- **Noise** - reading to reading jitter - widens the cloud *across* the
  diagonal.
- **Drift** - a slow change, warming up, a battery running down - stretches it
  *along* the diagonal.
- **Jumps** between two or more levels - a loose contact, a relay - make
  separate clusters next to the diagonal.

![Poincaré plot of a slow sine with a little noise](poincare-plot.png)

Switch it on with **Poincaré plot** in the toolbar or the menu (Ctrl+5); it
sits in the column next to the graph. It collects the main value while
QtDMM runs, shown or not, independent of the recorder.

**New...** in the list at the arrow of the **Poincaré plot** button asks for
its value first and opens another one; a click on the button shows or hides
all of them (in a plot's right-click menu it opens one with the same value), each with its own value; **New
Poincaré plot** in the menu of a value in the sidebar opens one for that
value. **Close window** in its right-click menu removes an added plot; the
window layout and benches keep them. Distance, points and the ellipse
are the same for all plots.

## The numbers

The ellipse and the numbers in the top left corner put the shape into two
figures, in the unit of the reading:

- **SD1** - the spread across the diagonal, the short-term noise from one
  reading to the next.
- **SD2** - the spread along the diagonal, the long-term variation.

**n** is the number of points, **k** the distance of the pairs (below). The
newest point has a ring; older points fade, so you see where the value is
heading. Hovering shows the two values under the cursor.

## What counts

- The last **500** readings, in base units: a range change (mV to V) goes
  on, another function (V DC to Ω, °C to °F) starts afresh.
- No pair spans a gap: an overload (OL), a held display (HOLD) or a meter that
  stopped sending breaks the sequence.
- Above the plot stands the device the value comes from.

## The context menu

Right-click into the plot:

- **Distance k** - pair each reading with the one 1, 2, 3, 5 or 10 readings
  later. With a larger distance slow changes show more clearly.
- **Points** - how many readings the plot keeps, 100 to 5000.
- **Ellipse SD1/SD2** - the ellipse on or off; the numbers stay.
- **Picture** ▸ **Hold** (or the ⏸ / ▶ button at the top right; *paused* shows next to it) - freezes what you see; the readings go on being
  collected, and the next update after releasing it shows them.
- **Picture** ▸ **Reset** - starts afresh.
- **Picture** ▸ **Copy** - copies it to the clipboard.
- **Picture** ▸ **Save...** - the plot as PNG or SVG.

**Sources...** in its right-click menu chooses the value plotted, of any
connected device; another one starts afresh. Kept with the window layout.

Distance, points and the ellipse are kept with the other settings of the
window.
