# Live simulation

[Documentation](README.md) › Live simulation

Live mode is Melange's signature: the circuit runs continuously, like a circuit on a bench with a scope attached, and
responds the moment you change something.

## Running

Press **Run** in the toolbar. **Stop** stops it, **Restart** starts again from t = 0. A circuit runs as soon as it is
opened unless you turn that off (Settings › Simulation › Run at once).

At the normal speed the scope sweeps a screen in two seconds, whatever the time base. A 1 µs/div circuit and a
100 ms/div circuit both look like a real scope.

The status bar shows the simulated time `t`, how much of it passes each second, and the time `step`. Each circuit keeps its own step and time base in its
file. A new circuit starts with the ones in Settings › Simulation.

### Speed

The **Speed** button above the plot, beside the time, sets how fast the circuit runs while you watch. The keys **,** and
**.** make it slower and faster, and **Simulate › Speed** has the same choices.

| Choose | And |
|---|---|
| **Slow motion** | it runs ten times slower: follow a signal through the circuit |
| **Normal** | one screen passes in 2 seconds, whatever its time per square |
| **10 times** | it runs ten times faster: get past a slow start |
| **Real time** | a second of the circuit takes a second: for lamps, motors, buttons and Arduino programs |
| **Fastest** | it runs as fast as your computer can |

**−** and **+** go from 1/100 to 100 times, and you can type a number such as `2` or `1/4`. The page also says what your
computer reaches, compared with reality. The results are the same at every speed. A circuit that is too heavy for the
speed you set runs slower and says so. Another circuit starts at the normal speed again.

![The speed page beside the stereo FM radio: this heavy circuit runs 8500 times slower than in reality](images/speed.png)

## Probes and the scope

Press **+ Add** under the plot, choose **A voltage** and click a wire: that places a **probe** (key **T** does the same).
Each probe gets its own colour, its own trace and its own box under the plot.

**To change anything, click it.** Its settings open in the right panel and stay there while you work, each with a line
that says what it is for:

| Click | And set |
|---|---|
| a trace, or its box | its scale, position and coupling; trigger on it, measure it, show its spectrum, combine it, keep a copy |
| the time (`2 ms/div`) | how much time the screen shows |
| **Speed** | how fast the circuit runs: slow motion, real time, as fast as possible |
| **Trigger**, or a triangle at the top or right edge | what keeps the picture still |
| **Cursors**, or a cursor line | the lines that read times and heights |
| **Measure**, **+ Add a value**, or a row of the table | the numbers in the table under the screen |
| a math trace's, a spectrum's or a reference's box | what it computes, its scale; the trace and the window; the kept copies |
| the empty screen, **XY** or **Afterglow** | how the screen draws |

![A click on P1's box: its settings on the right](images/panel-trace.png)

Type into a value or turn the wheel over it. When there is more than fits, the wheel scrolls the rest. **Esc**, the
**×** or a click in the drawing closes the settings. A right click on the same things gives a short menu instead.

![The scope with three probes on a microcontroller circuit](images/mcu.png)

| Feature | How |
|---|---|
| Everything at once | **Auto set**: a time base that shows about three periods, automatic scales and the trigger on the signal |
| Time | the − and + buttons at **Time**, or the wheel over the scope (1-2-5 steps) |
| Volts per division | automatic for each trace, or fixed per channel (see below) |
| Trigger | on any probe's rising or falling edge, at an automatic or chosen level (see below) |
| Values | a table under the boxes: minimum, maximum, peak to peak, mean and frequency of every trace, the values you add, and what the cursors read (below) |
| Cursor readout | hover the scope to read time and voltage under the mouse |
| Pause | the Pause button or **Space**: freezes the picture, the circuit keeps running; then zoom and pan through the memory (below) |

### Channels

Every probe is a channel of the scope, with a box in the **channel bar** under the plot, as on a bench scope.

![The channel bar: P2 AC coupled, inverted and moved up two divisions; P3 at a fixed 2 V/div](images/scope-channels.png)

| Do | Does |
|---|---|
| Click the dot in a channel's box | show or hide its trace |
| Wheel over a channel's box | volts per division in 1-2-5 steps (away from you: a bigger trace) |
| Click the box or the trace | its settings on the right: automatic or fixed volts/div, position, DC, AC or ground coupling, upside down, and what else can be done with it |
| Right-click the box | the same as a menu |
| Drag a trace's marker (the triangle at the left edge) | move the trace up or down; double-click it to put it back |

The marker sits where the trace's 0 V is; when that is off the screen, it becomes an arrow at the top or bottom edge.
**AC** coupling takes away the mean, **ground** shows a flat line at the trace's zero, and the readouts follow what the
channel shows. The same settings are in the properties panel when a probe is selected. They are saved with the circuit
and undone like any other change.

### Current probes

A probe can show a **part's current** instead of its net's voltage: press **+ Add › A current** and choose
the part, right-click the part and choose **Probe its current on the scope**, or set a probe's **Measures** field to the part (type `R1`, or step through the parts). The probe is
labelled `I(R1)` on the drawing, its trace reads in amps (`50 µA/div`), and it needs no wire: it may stand anywhere on
the sheet. The current is positive into the part's first pin, the convention of the analyses. A rename of the part
carries its probes along.

![P2 shows the current through R1: 100 µA peak, 1 V across 10 kΩ](images/scope-current.png)

### Trigger

The trigger holds a periodic signal still: every screen starts at the same point of the waveform. The **Trigger** button
above the plot shows its source, edge and level (`Trigger P1 ↓ 500 mV`); a click opens its settings on the
right.

![Triggered on the falling edge of P1 through 0.5 V, 30 % across the screen](images/scope-trigger.png)

| Do | Does |
|---|---|
| Trace to watch | the probe whose edges trigger |
| Which crossing: Rising, Falling or Both | which way the signal must cross the level |
| Drag the level marker (the triangle at the right edge, in the source's colour) | a level of your own, in fiftieths of a division; double-click it for the automatic level again |
| Drag the position marker (the triangle on the top edge) | where the trigger sits across the screen: at the left edge you see what came after it, in the middle also what came before; double-click it to put it back |
| When to draw a screen: Auto, Normal, Once or Roll | the mode, below |
| **Single** button | capture one screen at the next edge, then stop |

| Mode | What the scope does |
|---|---|
| **Auto** | triggers when it can; without an edge it still shows the newest signal, so you always see something |
| **Normal** | shows only triggered screens: when the edges stop, the last one stays, and the plot says it is waiting |
| **Once** (Single) | waits for the next edge, shows its screen and pauses the scope; press Single again for another, Pause to go on |
| **Roll** | no trigger: the newest signal at the right edge, the trace moving left, as a chart recorder; for slow signals |

The automatic level is the middle of what the source did recently. Beside the Single button the scope says what it is
doing: **Trig'd**, **Auto** (running untriggered), **Waiting**, **Armed**, **Stopped**, **Paused** or **Roll**. The trigger is saved
with the circuit, as the time base is.

### The table of values

Every number of the scope is in one table under the channel bar. It has up to three parts, beside each other when the
panel is wide enough:

| Part | Shows |
|---|---|
| **Trace** | what each trace does on the screen now: minimum, maximum, peak to peak, mean and frequency. It is there from the start; its **×** hides it, and **Measure** has the switch that brings it back |
| **Measured** | the values you add, with their statistics |
| **Cursor lines** | what the cursors read, while they are on |

Click a row for the settings behind it. When there are more rows than fit, the wheel over the table scrolls them; drag
the strip above the scope up for more room.

### Measurements

**+ Add a value** at the right end of the channel bar, or the **Measure** button (also **Measure it** in a trace's
settings) adds automatic measurements, up to eight. Each gets a row in the table: its value **now** and, since it was
added, the **mean, minimum and maximum**; a wide panel has the standard deviation and the number of screens counted too.

![Frequency, duty cycle, rise and fall time and peak-to-peak of an astable multivibrator, with their statistics](images/scope-measure.png)

Choose the trace, then what to measure of it:

| Group | Measurements |
|---|---|
| **How high** | Maximum, Minimum, Peak-to-peak, Top, Base, Amplitude, Mean, Cycle mean, RMS, Cycle RMS, AC RMS |
| **How long, how often** | Frequency, Period, +Width, -Width, +Duty, -Duty, Rise time, Fall time, Overshoot, Preshoot, Rising edges |
| **Against another trace** | Delay and Phase from one channel to another |

Choose one again to remove it, or press its **×** in the table; **Reset** starts the statistics again.

How they are measured, as on a bench scope:

- **Top** and **base** are the flat top and bottom of a pulse (the most common high and low values); a signal without
  flat parts, such as a sine, uses its maximum and minimum. **Amplitude** is top minus base.
- The time measurements use the crossings of the middle between base and top, with 10 % hysteresis so that noise does
  not count as an edge. **Rise** and **fall time** go from 10 % to 90 % of the way, averaged over the edges on the screen.
- **Cycle mean** and **cycle RMS** use whole cycles only, so they don't change with where the screen happens to cut
  the signal.
- **Phase** is the delay as a part of the first channel's period, 0 to 360°.
- A measurement the screen doesn't show (no edge, less than a cycle) reads `--`. Times are as fine as the screen's
  2000 points; for a fast edge, use a faster time base or zoom into a paused scope (the table measures what is shown).

The measurements are saved with the circuit.

### Cursors

For a number the automatic measurements don't give, such as the time between two particular peaks or the height of one
step, use the cursors. The **Cursors** button above the plot shows the time lines at once and opens their
settings:

- The **upright lines** are two dashed vertical lines, **X1** and **X2** (their tabs are at the bottom of the plot).
- The **level lines** are two dashed horizontal lines, **Y1** and **Y2**, in the colour of the channel they measure
  (their tabs are at the right). **Read the level lines on** chooses the channel, and so does **Read values on it**
  in a trace's settings.

Drag a line anywhere along its length; the mouse pointer turns into a double arrow over one. **Cursor lines** in the
table of values reads:

| Row | Line 1, Line 2 | Difference | As a frequency |
|---|---|---|---|
| **Time at X1, X2** | each upright line's time, counted from the trigger point (in Roll mode from the newest data, so earlier times are negative) | the time from X1 to X2 | of a cycle that long |
| **P1** and every other trace | its value at X1 and at X2 | the change between them | |
| **Level at Y1, Y2** | the values of the level lines on their channel | how far apart they are | |

![The time and voltage cursors on the ringing of an RLC circuit, with their readings in the table](images/scope-cursors.png)

The cursors stay where they are on the screen while the traces move under them, and they work on a paused scope too: a
drag on a line moves the line, a drag anywhere else pans the memory. **Put the lines back** returns them to their
first places and **Hide the lines** turns both pairs off. They are a way of looking, so they are not saved with the
circuit.

### The tools

The row above the plot reads from left to right: run, time, trigger, **Auto set**, then the tools: **Cursors**,
**Measure**, **XY**, **Afterglow** (and **Real builds** in Real mode). In a narrow panel the row continues below, and the tools
that do not fit go into a **More ▾** menu at the end, so none is ever out of reach. What becomes a trace of its own, math,
a spectrum or a reference, is in **+ Add** under the plot.

### Math and FFT

A **math trace** is worked out from the others all the time: the difference of two, their product, or any formula you
type. A **spectrum (FFT)** shows which frequencies are in a trace. Add as many as you need, up to eight; each gets its own
box under the plot, and all are saved with the circuit.

**+ Add › Math…** opens the page where one is made (**Combine it with another** in a trace's settings opens it with that
trace first):

1. Pick the **first** and the **second trace**.
2. Press what you want of them. It appears at once.

| Press | To see |
|---|---|
| **Add P1 + P2**, **Add P1 − P2** | the sum or the difference: the voltage across a part between two probes, or a differential signal |
| **Add P1 × P2** | the product: with a voltage and a current probe, the power in watts |
| **Add P1 ÷ P2** | the ratio: a voltage over a current gives ohms, two voltages a gain |

![The page for a new math trace](images/panel-new-math.png)

**Or type a formula** in the box below them. Traces go by their names, `P1`, `P2`, `M1`, with `+ - * / ( )` and functions such
as `abs`, `sqrt`, `min`, `max` and `log10`. The card beside the box has examples and the traces to click, and says what is
wrong with a formula it can't read:

```text
P1 / 23 - P2            what an amplifier with a gain of 23 adds of its own
(P1 + P2) / 2           the middle of two traces
P1 ^ 2 / 8              the power in an 8 ohm speaker
```

The new trace is called **M1**, the next **M2**, and a later one can use an earlier one: `M1 * 2`. It behaves like any
other trace: a click on its box or its line opens its settings, where you change the formula, the scale and the position;
the wheel over its box makes it taller or flatter; it can be measured, copied, read with the cursors and put across in XY
mode. The square in its box hides it, and **Remove it** takes it away. Its unit is worked out too: volts, amperes, watts,
ohms.

![The class-AB amplifier's distortion as a formula, and the spectra of its output and input](images/panel-math.png)

**+ Add › Spectrum (FFT)** shows the first trace's spectrum above the traces, and again, the next trace's over it, each in
its trace's colour, to compare an output with its input. **Show its spectrum** in a trace's settings does it for that one.
A spectrum's settings choose its trace, the window and the frequencies across.

![The spectrum of the crossover's output: its three tones at 150 Hz, 1 kHz and 8 kHz](images/scope-fft.png)

The FFT gets its own pane above the traces:

- **Up and down**: the level in dBV (the RMS voltage: 0 dBV is 1 V RMS, a 1 V peak sine is −3 dBV), 20 dB per
  division down from the top line. A current probe's spectrum is in dBA.
- **Across**: the frequency in decades (10 Hz, 100 Hz, 1 kHz...) from the lowest step to the highest. **Frequencies
  across: Evenly** gives a linear axis from 0.
- The strongest frequency of each is marked with its value, and the mouse reads the level at any frequency.
- The heading gives each one's window and **Δf**, the step between frequencies. Δf is one over the time on the screen: for finer
  steps, choose a slower time base.

The FFT reads what the screen shows, so a paused scope's zoomed window gets its own spectrum. The **window** shapes
the screen's ends so that a tone that doesn't fit a whole number of times doesn't smear out:

| Window | For |
|---|---|
| **Hann** | most signals (the default) |
| **Rectangular** | the sharpest peaks, when the signal repeats exactly on the screen |
| **Hamming**, **Blackman** | between the two |
| **Blackman-Harris** | small tones next to big ones |
| **Flat top** | reading a tone's true level |

![The difference of the class-AB amplifier's output and input as the trace M1](images/scope-math.png)

### XY mode

Normally time runs across the screen. In **XY mode** one channel moves the trace across and another moves it up, as on
an analog scope with its time base switched off. The **XY** button above the plot (or a click on the empty
screen) opens the screen's settings:

- **From left to right: Another trace (XY)** turns it on, and **Time** turns it off.
- **Across** and **Up** choose the channels (at first the first two probes); **Swap them** exchanges them.

Each channel keeps its own scale: its volts per division, position, coupling and inversion apply across as they do up.
The heading at the top left names both with their scales, a dot marks where the trace is now, and the mouse reads both
values at the crosshair. XY mode is saved with the circuit.

What to use it for:

| Put | Across | Up | And see |
|---|---|---|---|
| A transfer curve | the input | the output | the gain as the slope, clipping as flat ends, crossover distortion as a kink in the middle |
| Phase | one sine | another of the same frequency | a line when they are in phase, an ellipse for a shift, a circle at 90° |
| Frequency ratio | one sine | another | a Lissajous figure: 2 loops up for every loop across is a 2:1 ratio |
| A part's curve | the voltage across it | its current (a current probe) | a diode's knee, a resistor's straight line, a capacitor's ellipse |

![XY mode on the class-AB amplifier driven into clipping: the input across, the output up](images/scope-xy.png)

The trigger's markers, the cursors and the channel markers rest in XY mode, since they measure time; the trigger's state beside **Single** (Trig'd, Waiting, Armed) still shows.

### Afterglow

On an analog scope the screen's phosphor keeps glowing for a moment after the beam has passed. **Afterglow** does the
same: each earlier screen stays behind the newest one and fades out. A signal that repeats exactly looks the same as
without it, but anything that changes from screen to screen shows: jitter as a widened edge, noise as a band, a slow
drift as a fan of traces, and a rare glitch as a faint trace you would otherwise miss.

The **Afterglow** button above the plot opens the screen's settings, where you choose how long the screens last: **0.3 s**,
**1 s**, **3 s** or **10 s**; **Off** turns it off. A right click on the button also has **Clear the afterglow**. It
works in XY mode too, where it leaves the earlier figures behind. The choice is a setting (**Settings → Drawing →
Scope afterglow**), so it stays the next time Melange starts.

![Afterglow: the second sine drifts against the trigger and leaves a fading fan of its earlier screens](images/scope-afterglow.png)

The glow is made of whole screens, so it shows most when the screens come quickly: at a fast time base, or in Normal trigger mode with a steady signal. Pausing the scope holds the glow as it is, and a
new time base, a restart or another circuit clears it.

### Reference traces

A **reference trace** is a channel's screen saved to compare later ones with, like the REF memories of a bench scope.
Save one, change the circuit (a resistor, a part's model, Real mode) and the new trace runs over the old, so you see at
a glance what the change did.

To save one, click the trace and choose **Keep a copy of it**, or use **+ Add › Reference**. Up to four are kept, **Ref A** to **Ref D**. Each is drawn near
white, tinted by the channel it came from, and has its own box in the channel bar: the ring in the box shows or hides it,
and the box opens the kept copies' settings (keep another, show or hide, **Forget it**, **Forget them all**).

![Reference traces: Ref A, saved with R1 at 10 ohms, rings on where the live trace with 40 ohms has settled](images/scope-reference.png)

A reference keeps its time: when the time base changes, it is stretched to match, so its edges stay where they
happened. It takes its channel's present scale and position when that channel is on the scope, so moving the channel
moves its reference with it. The table of values reads references like any channel, and the voltage cursors can be put on one (**Read values** beside it in the settings). They are
kept while Melange runs, also when another circuit is opened, until you clear them.

### Memory

The scope keeps the last **20 screens** of every probe. Pause it (or let Single stop it) and the whole memory stays with
the picture, to look through:

| Do | Does |
|---|---|
| Wheel over the plot | zoom in or out in 1-2-5 steps about the time under the mouse, from a fiftieth of a screen to the whole memory |
| Drag in the plot | pan through the memory |
| Double-click the plot | back to the screen that was shown when it paused |

**Time** above the plot shows the zoomed time per division, the readouts measure what is shown, and a strip along
the bottom of the plot shows where the window is in the memory. Press Pause again to go back to the live picture.

## Seeing the circuit work

While it runs:

- **Wires are coloured by voltage**: green for positive, grey near zero, red for negative, brighter for larger.
- **Current dots** move through two-terminal parts at a speed that follows the current.
- **Hover** a wire to read its voltage, or a part to read its current (and for two-terminal parts the voltage across
  it), in the status bar.
- **Hover a pin** for its name, net and voltage in a tag beside it.
- The right panel lists every probe's present reading.

Each of these can be turned off or tuned in Settings › Drawing.

## Changing things while it runs

Every edit goes into the running simulation.

- **Values**: click a part and type a new value, or turn the wheel over a field. The simulation goes on from where
  it was, with the new value.
- **Switches**: double-click to open or close them.
- **Structure**: adding, removing or rewiring parts restarts the simulation with the new circuit, keeping the time
  base.

This is the quickest way to get a feel for a circuit: turn a resistor and watch the gain, the bias point or the
oscillation frequency move.

## The Bode plot

The Bode plot is the [AC sweep](analyses.md#ac-sweep): **+ Analysis › AC sweep (Bode plot)** shows the gain (dB) and phase
of every probe, driven by the first source that is not DC, from 10 Hz to 1 MHz unless you set another range. While it
shows, it follows the circuit: change a resistor and the curves move, computed in the background, with the old ones
staying until the new ones are ready. A ring marks where each gain is 3 dB below its highest, with the frequency.

![The Bode plot of the Sallen-Key low-pass filter](images/bode.png)

A probe the signal cannot reach is named in the plot: the sweep looks at small signals around the operating point, and a
multiplier or a switch at rest passes none (the phase-locked loop example has two such probes).

## When something goes wrong

A circuit that cannot be solved (a node connected to nothing that sets its voltage, two voltage sources in parallel, a
loop of inductors and sources) stops the run with a message in plain words in the status bar and the Messages tab,
naming the node or part when it can. Melange never crashes because of a circuit.

Half-drawn circuits still solve: every node has a tiny conductance (1 pS) to ground, so a part with an open pin does
not stop the simulation.
