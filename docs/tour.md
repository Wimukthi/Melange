# A tour of the window

[Documentation](README.md) › A tour of the window

Melange is one window with five areas. Everything is drawn by Melange itself, so it looks sharp at any display
scaling and follows the colour scheme you choose.

![The Melange window](images/window.png)

| Area | Where | What it does |
|---|---|---|
| Toolbar | top | New, Open, Save, Undo, Redo, Run/Stop, Restart, Fit, Find part |
| Palette | left | every part, grouped; click one or press its key to place it |
| Drawing | middle | the circuit itself |
| Properties | right | the selected part's values, an analysis's settings, or an overview of the circuit |
| Scope panel | bottom | the live scope and the Bode, Results and Messages tabs |

A status bar along the bottom shows messages, what is under the mouse, and the simulated time and step.

## Toolbar

| Button | Does |
|---|---|
| **New**, **Open**, **Save** | the usual file commands (Ctrl+N, Ctrl+O, Ctrl+S) |
| **Undo**, **Redo** | up to 200 steps back (Ctrl+Z, Ctrl+Y) |
| **Run** / **Stop** | starts or stops the live simulation |
| **Restart** | starts the circuit again from t = 0 |
| **Fit** | zooms so the whole circuit fits (F) |
| **Find part** | searches every part type and library model (Ctrl+F or /) |

## Palette

The parts are in folding groups: **Draw** (select, wire, bus, net label, port, ground, probe, text, sheet),
**Passive**, **Sources**, **Semiconductors**, **Analog ICs**, **Digital** and **Advanced** (controlled and behavioural
sources; folded at first). Click a group's heading to fold or open it; Melange remembers which are folded.

Once you have placed a part, a **Recent** group appears on top with the last four part types you placed.

The palette scrolls with the wheel when it does not fit. Its size can be **Normal**, **Compact** or **Icons only**
(Settings › Drawing › Palette size):

| Compact | Icons only |
|:---:|:---:|
| ![The compact palette](images/palette-compact.png) | ![The icons-only palette](images/palette-icons.png) |

## Drawing

The sheet has a dot grid, and everything snaps to it.

- **Wheel** zooms at the mouse; **middle-drag**, or **Space** and drag, pans; **F** fits the circuit.
- Each part shows its name and value beside it, placed where they cover no other part, wire or label.
- The **pin under the mouse** lights up with a tag: the pin's name (collector, gate, clock, pin 1, vdd), the net it is
  on and, while running, its voltage.
- Hovering a wire or a part shows its voltage or current in the status bar.
- The Wire, Place and Probe tools show what to do next in a line at the top of the sheet.

See [Drawing circuits](drawing.md) for everything about editing.

## Properties panel

What the right panel shows depends on what is selected.

**One part selected**: its fields, such as *Resistance 4.7k*. Click a field to type a value (`4k7`, `100n`, `2.2meg`
all work) or turn the wheel over it to step it: resistors and capacitors step through the E12 series, other values by
10 %, choices to the next option. A change goes into the running simulation at once. Sources have an **Edit waveform**
button. Below the fields: the part's voltage, current and power now (and in Real mode its load and temperature), the
net and voltage of each pin, and what the part is for.

**An analysis chosen in the Results tab**: the analysis's settings, and below them

- **Actions**: run it again, the spectrum of a transient run (and back), show all of it, save as CSV
- **What the run found**: for each probe the range and rms over time, the highest gain and the −3 dB points of an AC sweep,
  the strongest frequency of a spectrum; gain and resistances of a transfer function; the total noise
- what the analysis is for, and how to choose its settings

![An analysis in the right panel](images/panel-analysis.png)

**Nothing selected**: an overview of the circuit.

- its title or file name, and how many parts, nets and probes it has
- whether it is running, and the simulated time
- its description, which the examples use to say what to try
- up to four problems with the circuit; click one to see where it is
- the probes with their live readings; click one to select it
- the analyses; click one to open it in the Results tab
- the most useful keys, when there is room

**Several things selected**: how many, and what you can do to them (rotate, mirror, copy, delete, make a sheet).

The panel's **Undock** button moves it into a window of its own, for example on a second monitor.

## Scope panel

The bottom panel has four tabs. Drag the splitter above it to change its height.

| Tab | Shows |
|---|---|
| **Scope** | the live oscilloscope: one trace per probe ([Live simulation](live-simulation.md)) |
| **Bode** | gain and phase at each probe from 10 Hz to 1 MHz, updated after every change |
| **Results** | the circuit's analyses and their results in the waveform viewer ([Analyses](analyses.md)) |
| **Messages** | errors and warnings: the circuit's current problems first, then a log |

![The Messages tab](images/messages.png)

The Messages tab's label carries the number of errors and warnings. A message that names a part selects that part and
brings it into view when you click it. Problems that you fix leave the list by themselves.

The panel has its own **Undock** button too.

## Menus

The menu bar is the real Windows menu (so Alt, the underlined letters and screen readers work), drawn in Melange's
theme.

| Menu | Has |
|---|---|
| **File** | New, Open, Save, Save as, Export SPICE netlist, Export circuit or plot as a picture, Print circuit or plot, Exit |
| **Edit** | Undo, Redo, Copy, Paste, Duplicate, Select all, Rotate, Delete, Find a part, New sheet, Make a sheet of the selection, Renumber parts, Settings |
| **View** | Fit, the Scope, Bode and Results tabs, Pause, each panel in its own window, Reset the panels |
| **Simulate** | Operating point, Transient, AC sweep, DC sweep, Noise, Transfer function, Sensitivity, run the chosen analysis, Cancel |
| **Examples** | the example circuits by group, and your own in Documents\Melange\Examples |
| **Help** | Keys (a list of the shortcuts), About Melange |

## Context menus

Right-click anything to see what you can do there. A part offers Toggle (for a switch), Edit value, Choose a model,
Edit waveform, Rotate, Copy, Duplicate, Delete, Net label here and, with a plot open, Plot this voltage or Plot its
current. The empty sheet offers Paste, Select all, Draw wire, Ground, Net label, Text note, Fit and Renumber parts. A
pane of the waveform viewer has its own menu for cursors, axes, panes and export.

![A part's context menu](images/context-menu.png)

The menu key or **Shift+F10** opens the menu from the keyboard.

## Docking panels

The part palette, the scope and the properties can go anywhere. Pick a panel up by its header (the six dots at its
left, or any empty part of the header) and drag it: it comes off into a window of its own under the mouse, and the main
window shows drop markers: a cross in the middle of the drawing and one at each edge. Over a marker, a blue area shows
where the panel will go; let go there and it docks. Let go anywhere else and it stays a window, for example on a
second monitor. Dragging a panel's window by its title bar shows the markers too.

![The parts palette dragged over the right-hand marker](images/docking.png)

The palette and the properties dock on the left or the right; the scope also docks on top or below. Panels on the same
side share it, one above the other. Drag the edge between a side and the drawing to resize it. A narrow scope puts its
tabs on a second row of its header.

**Undock**, **Dock**, the View menu or closing a panel's window also move a panel: Dock puts it back where it was last
docked. **View > Reset the panels** puts everything back where it started. The drawing keeps its middle whatever
moves, and Melange remembers the layout between runs.

### Analyze

**Analyze** on the toolbar lists what Melange can work out about the circuit, each with a few words of what it shows:
a transient, an AC sweep, a DC sweep, the operating point, the spectrum (FFT) of a transient run, noise, the transfer
function and sensitivity, and the live scope spectrum and Bode plot. Choosing one runs it at once and shows the result.
Change any of its settings in the properties panel afterwards and it runs again by itself.

### Two tabs at once

The scope panel's **Bode**, **Results** and **Messages** tabs can move into a second panel, so you can watch the scope
while a sweep's results or the Bode plot sit beside it.

- **One click:** the small two-pane icon after a tab puts that tab beside the scope, sharing the strip below the
  drawing. Drag the line between the two to share the width differently. In the second panel the same icon puts the
  tab back.
- **Drag a tab** wherever you want it. The tab follows the mouse, with a note under it saying what letting go does, and
  the place it would take is shaded. Markers show where it can dock: beside the scope (in the middle of the scope
  panel), left or right (also the window's edges). Let go over the second panel to add the tab to it, over the scope
  panel to put it back, or anywhere else for a window of its own.
- **Right-click a tab** for the same moves as menu entries.

The second panel's tabs work there as in the scope panel; it goes when its last tab leaves, and the Scope tab always
stays where it is.

![The scope and the AC sweep's Results side by side below the drawing](images/second-panel.png)

![Results dragged over the marker beside the scope: the shaded place it would take, and what letting go does](images/tab-drag.png)
