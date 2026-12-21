# Analyses

[Documentation](README.md) › Analyses

Besides the live scope, Melange runs the classic SPICE analyses. They run in the background (the window never waits),
show a progress bar, and can be cancelled. Each has a tab of its own beside **Live**, with its plot.

## Running an analysis

Click **+ Analysis** beside the tabs and choose one; each entry says in a few words what it shows. **Analyze** on the
toolbar and the **Simulate** menu have the same list, with the same names in the same order. If the circuit has no
analysis of that kind yet, Melange adds one with sensible settings, opens its tab and runs it at once.

With no analysis in the circuit yet, **View › Analyses** shows the list with the question each one answers. Click one:

![The analyses, each with the question it answers](images/analyses-list.png)

Its settings show in the properties panel. Once it has run, changing any of them runs it again by itself, so you can
try another stop time or sweep range and see the result straight away; **Run again** (or F5) runs it again unchanged.

An **AC sweep** also follows the circuit: while it shows, every change of a part or a wire runs it again in the
background, and the curves on screen stay until the new ones are ready.

**Spectrum (FFT)** in the list is the spectrum of a transient run. For the spectrum of a trace as it runs, use **+ Add ›
Spectrum (FFT)** on the live view.

Below its own settings every analysis has the same two choices:

| Choice | Means |
|---|---|
| **Parts** | *Ideal*: every part exactly as drawn. *Real*: with the resistance, leakage and limits of bought parts ([Real parts](real-parts.md)). It is the toolbar's Ideal/Real button |
| **Repeat it** | *Once*. *Values*: a curve for each of [several values of a part](#stepping-a-value). *Real builds*: many circuits with [every part a little off](#tolerances-monte-carlo-and-worst-case) |

| Analysis | What it computes | Default when added |
|---|---|---|
| **Operating point** | every node voltage and part current at DC | |
| **Transient** | voltages and currents over time | ten scope divisions in 1000 steps |
| **AC sweep** | small-signal gain and phase over frequency | 10 Hz to 1 MHz, 20 points a decade, from the first source that is not DC |
| **DC sweep** | the operating point as a value is swept | the first voltage source from 0 to twice its value |
| **Noise** | output and input-referred noise density, and its total over the band | 10 Hz to 1 MHz |
| **Transfer function** | DC gain, input resistance and output resistance | |
| **Sensitivity** | how much the output changes with every part's every value | |

Where an analysis needs an output, it starts with the first probe.

Analyses are saved with the circuit, so a circuit can keep a transient, an AC sweep and an operating point side by
side. The results are not saved; run them again after opening.

## Stepping a value

*What does this resistor do to the gain? What if the supply is low, or the room is hot?* Any analysis can run once for
each of several values, and the plot shows a curve for each:

![A transient with five values of R1](images/results-step.png)

Two ways to start:

- press **Values** at **Repeat it** in the analysis's settings and choose a part, or the temperature
- right-click a part and choose **Step its value in an analysis**

**Once** goes back to one run.

The values Melange fills in suit the part: a quarter to four times its value, or 50 to 150 % for a source. Change them
in the panel and it runs again at once:

| Setting | Means |
|---|---|
| Which part | the part's name, or `temp` for the temperature of the whole circuit |
| Its value | which of the part's values, such as *Resistance*, or *Amplitude* and *Frequency* of a source |
| Step through | *A list*, *Even steps* (the same distance apart) or *Even ratios* (the same factor apart) |
| Values | the list, with spaces between: `1k 2.2k 4.7k` |
| From, To, Runs | the ends of a range, both included, and how many values: 2 to 200 |

With one signal in a pane, each run has its own colour. With several, each signal keeps its colour and goes from faint
(the first value) to full (the last). With the cursors on, the readout has a line for each run, and the panel lists
what each run found: the range of a transient, or the highest gain and the −3 dB points of an AC sweep. **CSV** writes
a column per run, and math traces and the spectrum are worked out for every run.

![The gain and phase with five values of R1](images/results-step-ac.png)

An operating point, a transfer function or a DC sensitivity gives single figures, so stepping one of those plots each
figure against the stepped value instead: the bias of a transistor over temperature, for example.

The drawing does not change. A value that cannot work (a negative resistance) is reported in the panel and the other
runs go on. The runs are spread over the processor's cores. A transient may have at most 10,000,000 steps in all its runs
together. The settings are saved with the circuit. One value is stepped at a time.

The example **Stepping a value** has a transient and an AC sweep ready to try.

## Tolerances: Monte Carlo and worst case

*Will every board I build work, or only the one I drew?* A 10 nF capacitor is really somewhere between 9 and 11 nF.
Any analysis can run for many **builds** of the circuit, each with every part somewhere within its tolerance:

![A filter's gain and phase over 200 random builds](images/results-spread.png)

Press **Real builds** at **Repeat it** in the analysis's settings. Then the panel has:

| Setting | Means |
|---|---|
| Builds | *Random*: any value within the tolerance is as likely. *Bell curve*: most values are near the middle and the tolerance is three sigma. *Worst case*: the values at the ends of their tolerances |
| How many | the random builds, 2 to 1000 |
| Resistors, Capacitors, Inductors | how far each may be off, in percent (shown when the circuit has any). At first 1, 10 and 10 % |
| Other parts | parts with a tolerance of their own, with commas between: `R1 0.1, V1 5, Q1 beta 50` makes R1 a 0.1 % part, lets the supply be 5 % off and the transistor's gain 50 % |

In [Real mode](real-parts.md) each resistor, capacitor and inductor has the tolerance of its real kind (its *Real part*
field) instead of the percentages; *Other parts* still goes first.

**Reading the plot.** The line is the circuit as drawn. The band is where the builds lie, the darker part of it where
90 % of them do (from 20 random builds), and the thin curves are a few of the builds. With the cursors on, the readout
gives the band's edges at A and B. The panel lists what the builds do to each probe: the range, the mean and the standard
deviation (σ) of a gain's highest point and −3 dB frequencies, or of a transient's highest, lowest and rms value. **CSV**
writes the drawn curve and one column per build.

**Histogram.** Choose **Histogram of a figure…** under the settings and one of those figures. With the cursors on, their
values at A and B are in the list too:

![How many of 200 builds have which cutoff frequency](images/results-histogram.png)

Each bar counts the builds with a value in its width. Turn the cursors on and put them on your limits: *A to B* says how
many builds are within them. **Back to all the builds** returns to the curves.

An operating point, a transfer function or a DC sensitivity gives a table instead, with the drawn value, the lowest and
the highest, and for random builds the mean and σ:

![The operating point of an amplifier over 200 builds](images/results-spread-op.png)

**Other random builds** draws new values. Until then the builds are the same each time, also when the file is opened on
another computer, so a change you see comes from what you changed.

**Worst case.** With up to 7 parts that vary, every combination of their ends is run, and the panel says which way each
part went for the lowest and the highest figure (`C1+` is the largest C1, `C1−` the smallest). With more parts, each is
first moved alone to see which way it pushes the probes' curves, and then the combinations that follow from that are run,
200 builds at most. That finds the true ends as long as each part pushes a result only one way over its tolerance, which
small tolerances nearly always do; a sharp resonance may be an exception. Real boards rarely come near the worst case.

Parts inside a library part (a subcircuit) and the values of semiconductors do not vary unless *Other parts* names the
part. A transient may have at most 10,000,000 steps in all its builds together.

The example **Monte Carlo filter** has an AC sweep and a transient ready to try.

## An analysis's tab

![An AC sweep](images/results-ac.png)

It works as the live view does. Above the plot: **Run again** (**F5**; **Cancel** while it runs), the state, the range and
the tools. The state tells you whether what you see is still true: **Up to date**, or **Circuit changed** when you have
changed a part since the run. The **×** on the tab removes the analysis; Ctrl+Z brings it back. A right click on the tab
has the same.

While the tab is open and nothing is selected, the right panel edits the analysis: type a number, turn
the wheel over it (25 % a notch), or click a choice to step it. Each change is one undo step.

Operating point, transfer function and DC sensitivity results are tables:

![The operating point of the common-emitter amplifier](images/results-op.png)

## The waveform viewer

Sweeps and transients are drawn in **panes** stacked on one x axis. Each pane has its own y axis and up to 8 traces.
At first the probes are shown (an AC run gets a gain pane in dB and a phase pane in degrees, on a logarithmic
frequency axis).

**Choosing traces.** Each trace has a box under the plot, in its colour. The dot hides or shows it, in every pane; a click
on the box, or on the curve itself, opens its settings in the right panel: hide it, show it in dB or as a phase, read its values, combine it with another in
a formula, give it a plot of its own, or remove it. A click on the empty plot or on the tab brings the analysis's settings back.
**+ Add** puts another one in the chosen pane (the one you last clicked):

| + Add › | Does |
|---|---|
| **Pick it in the circuit** | click a wire for its voltage, a part for its current |
| **Math…** | a formula of traces, such as v(P1)/v(P2) |
| **Spectrum (FFT)** | the frequencies in a transient run |
| **A plot below this one** | another pane with a scale of its own |
| a name | that voltage or current: the probes first, then every net and part |

![+ Add on an AC sweep](images/add-analysis.png)

**Buttons above the plot.**

| Button | Does |
|---|---|
| Auto set | shows the whole run, every trace on a scale that fits it |
| Cursors | turns the two cursors on or off |
| Log X, Log Y | logarithmic axes (Log Y for the chosen pane) |
| Shows dB / phase / … | for AC, what the pane shows: dB, phase, magnitude, real or imaginary part |
| + Pane, − Pane | adds a pane (up to 6) or removes the chosen one |
| CSV | writes the points shown to a CSV file |

**Mouse.**

| Do | How |
|---|---|
| Zoom x about the mouse | wheel |
| Zoom the pane's y | Ctrl+wheel |
| Move along x | Shift+wheel |
| Box zoom | left drag (also y when the box is at least 6 px high) |
| Pan | middle or right drag, or left drag with Space held |
| Fit | double-click |
| A trace's settings | click the trace (with the cursors off) |
| The analysis's settings | click the empty plot |

### Cursors

With **Cursors** on, a left click in the plot puts cursor A there (and the boxes open the traces' settings); a right click offers A or B; either can be dragged. The
readout gives A, B, B − A and 1 / (B − A) for time (B / A on a log axis), and every trace's values at both cursors
with their difference.

![A MOSFET switching: the gate and drain of a transient, with both cursors](images/results-tran.png)

### Probing the schematic

Choose **+ Add › Pick it in the circuit**, then:

- click a net (a wire, a pin or a probe) to plot its voltage
- click a part to plot its current
- drag from one net to another to plot the voltage between them, `V(a,b)`

**Esc** ends probe mode. Nothing on the schematic changes.

### Trace math

**+ Add › Math** asks for a formula, the same kind as on the live scope: `P1` or `v(P1)` reads the signal V(P1), `v(out)` the
node out, `i(r1)` the current I(R1), `time` the x value, with operators, `abs`, `sqrt`, `exp`, `ln`, `log`, the trigonometric functions,
`min`, `max` and more. Examples:

```text
P1 / P2                 the gain between two probes
v(out) * i(rload)       power in the load
abs(v(a) - v(b))        a difference, always positive
```

The math traces of the live scope come first among the card's examples, ready to click. The result gets its unit: volts,
amperes, watts, ohms.

For AC runs each complex signal is read as the pane's part (dB, phase …). Computed traces become signals of the run
and come back on every new run of the same analysis.

### Export

**CSV** writes the points inside the visible x range, one column per trace with its unit:
`time (s),V(P1) (V),…`. A pane's context menu also exports the plot as a picture or prints it.

## Analysis by analysis

### Operating point
The DC state: capacitors open, inductors shorted, sources at their DC value. Melange tries plain Newton first, then
gmin stepping, then source stepping, then a bisecting search, so circuits that are hard to start still solve.

### Transient
Time-domain simulation from the operating point (or, with *Start from* set to the initial values, from each
capacitor's and inductor's `ic`). Settings: stop time, output step, largest step, and method (trapezoidal or
Gear-2). The step is chosen by an estimate of the truncation error and lands exactly on every output point and every
corner of a square, triangle, pulse or PWL source.

### Spectrum (FFT)

The frequencies inside a transient run: each signal's spectrum over the whole run (Hann window), in dB of its unit
(dBV for a voltage), shown in decades as a run of its own titled "Spectrum of …". It uses the transient run on show,
or the last one; if there is none yet, Melange runs the transient first. The frequency resolution is one over the
run's length (20 ms gives 50 Hz), and the highest frequency is half of one over the output step. To get the time
signals back, run the transient again.

![The spectrum of the crossover's transient run: the 150 Hz, 1 kHz and 8 kHz tones in their bands](images/spectrum.png)

### AC sweep
The circuit is linearised at its operating point and driven by one source. Linear, decade or octave sweeps. Setting an
**impedance port** also gives the input impedance seen by the source, `Zin(V1)`, and the output impedance at the port,
`Zout(P1)`.

### DC sweep
Sweeps any numeric value of any part (a source's voltage, a resistor, a transistor's beta) from a start to a stop
value in steps, and plots the operating point at each.

![Noise analysis of the common-emitter amplifier](images/results-noise.png)

### Noise
At the operating point, every noise source is taken through the circuit to the output at each frequency: thermal
noise of resistors and series resistances, shot noise of junctions, channel noise of FETs, and flicker noise where the
model has KF and AF. Gives `onoise` (V/√Hz), `inoise` (referred to the input source), each part's share
`onoise(R1)`, and the RMS totals over the band.

### Transfer function
At DC: the gain from a source to the output, the resistance the source sees, and the output resistance.

### Sensitivity
How much the output changes per unit change of every non-zero value of every part, and of every source's DC value,
named `R1:value`, `Q1:beta` and so on. DC, or over an AC sweep.

## Beyond the menus

The engine underneath can do more than the window offers yet: stepping two or three values at once, `.meas`
measurements, and Fourier analysis with THD, SINAD, SNR and ENOB. They are built and tested against ngspice. See
[How the engine works](engine.md).
