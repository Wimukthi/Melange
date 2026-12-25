# Getting started

[Documentation](README.md) › Getting started

This page takes you from installing Melange to a working circuit of your own in about ten minutes.

## Install

**From a release.** Download `MelangeSetup-<version>-x64.exe` from the repository's releases and run it. It installs
into `C:\Program Files\Melange`, for everyone on the computer, so Windows asks for administrator rights. Your settings
are your own, in `%LOCALAPPDATA%\Melange\Melange.ini`. If you had 0.9.0 or 0.8.0, which installed for one person, the
installer replaces it and Melange takes over your settings.

**From source.** See [Building from source](building.md).

Melange needs Windows 10 or 11, 64-bit, and nothing else.

## The first start

Melange opens with an example circuit already running: a common-emitter amplifier. Take a moment to look at it.

![The Melange window with the common-emitter amplifier running](images/window.png)

- The **circuit** is in the middle. While it runs, the wires are coloured by their voltage (green is positive, grey
  is zero, red is negative) and small dots move along with the current.
- The **oscilloscope** along the bottom shows the voltage at each probe (the yellow flag, P1). The table
  under it has that trace's minimum, maximum, peak to peak, mean and frequency.
- The **right panel** describes the circuit: its name, its size, what it shows and what to try, the probes with their
  readings, and its analyses.
- The **palette** on the left holds every part. The small letter on each one is its key.

Try this: click the resistor **R3**, then turn the mouse wheel over its value in the right panel. The gain changes and
the scope follows straight away, without stopping the simulation.

## Your first circuit: an RC low-pass filter

You will build a square wave feeding a resistor and a capacitor, and watch the capacitor charge and discharge.

### 1. Start a new circuit

Press **Ctrl+N**. The drawing is empty and shows a short guide for drawing a first circuit.

### 2. Place the parts

| Press | Then | You get |
|---|---|---|
| **V** | click on the left of the sheet | a voltage source |
| **R** | click to the right of it, a little higher | a resistor |
| **C** | click to the right of the resistor | a capacitor |
| **G** | click under the source, and again under the capacitor | two grounds |
| **Esc** | | back to Select |

While a part follows the mouse, **Ctrl+R** or the right mouse button turns it, and **Ctrl+M** mirrors it.

### 3. Wire them

Press **W**, then click on a pin and click again where the wire should go. A wire has at most one corner; the right
mouse button flips which way the corner goes. Each click adds a wire and starts the next one there; a click on a pin
or on another wire ends the run, and the tool stays on for the next one. Press **Esc** when you are done.

The pin under the mouse lights up and shows a small tag with its name and the net it is on, so you can see you are
on the right pin.

![The tag over a pin shows its name, its net and its voltage](images/pin-tag.png)

Connect: the source's top pin to the resistor, the resistor's other end to the top of the capacitor, and both bottom
pins to their grounds.

### 4. Make the source a square wave

Double-click the source. The waveform editor opens with a preview:

![The waveform editor](images/waveform-editor.png)

Choose **Square**, set **Offset** to 2.5 V, **Amplitude** to 2.5 V and **Frequency** to 100 Hz, then press **Done**.

### 5. Add a probe and run

Press **T** and click on the wire at the top of the capacitor. A coloured flag appears, and its trace appears in the
scope. If the circuit is not running yet, press **Run** in the toolbar.

You should see the curved charge and discharge of the capacitor. Click the resistor and turn the wheel over its value:
a smaller resistance charges the capacitor faster and the curves get steeper.

### 6. Save

Press **Ctrl+S**. Melange saves `.ohm` files, which are plain text ([format](file-format.md)).

## Reading the scope

- **Lost?** Press **Auto set** above the scope: it finds the signal for you.
- **Time base**: the time per division, above the scope. The **−** and **+** buttons, or the wheel over
  the scope, change it.
- **Volts per division**: chosen for each trace by itself, shown in the trace's box under the scope. Turn the wheel over the box to set it yourself.
- **Click anything** to change it: a trace, its box, the time, the trigger. Its settings open on the right, each with a
  line that says what it is for. **Esc** closes them.
- **+ Add** under the scope puts something new on it: another voltage, a current, a formula, a spectrum, a number.
- **Pause** (or **Space**) freezes the picture while the circuit keeps running.
- Hover the scope to read the time and voltage under the mouse.

## Where to go next

- [The drawing assistant](assistant.md): tips, tested fixes and ready-made blocks while you draw.
- Press **Ctrl+E** for the [examples browser](examples.md). Every example says in the right panel what it shows and what to change.
- Run a proper analysis, such as a frequency sweep: **+ Analysis** beside the scope's **Live** tab lists them all, each
  with what it shows. See [Analyses](analyses.md).
- Learn what else the scope can do: [Live simulation](live-simulation.md).
- Learn the drawing tools properly: [Drawing circuits](drawing.md).
- Make it look the way you like: [Settings and colour schemes](settings.md).
