# A tour of the window

[Documentation](README.md) › A tour of the window

Melange is one window with five areas. Everything is drawn by Melange itself, so it looks sharp at any display
scaling and follows the colour scheme you choose.

![The Melange window](images/window.png)

| Area | Where | What it does |
|---|---|---|
| Toolbar | top | New, Open, Save, Undo, Redo, Run/Stop, Restart, Ideal/Real, Analyze, Fit, Find part |
| Palette | left | every part, grouped; click one or press its key to place it |
| Drawing | middle | the circuit itself |
| Properties | right | the selected part's values, an analysis's settings, or an overview of the circuit |
| Scope panel | bottom | the live scope, a tab for each analysis, and the messages |

A status bar along the bottom shows messages, what is under the mouse, and the simulated time and step.

## Toolbar

| Button | Does |
|---|---|
| **New**, **Open**, **Save** | the usual file commands (Ctrl+N, Ctrl+O, Ctrl+S) |
| **Undo**, **Redo** | up to 200 steps back (Ctrl+Z, Ctrl+Y) |
| **Run** / **Stop** | starts or stops the live simulation |
| **Restart** | starts the circuit again from t = 0 |
| **Ideal** / **Real** | parts exactly as drawn, or with the losses and limits of bought ones ([Real parts](real-parts.md)) |
| **Analyze** | the list of analyses, as **+ Analysis** has it |
| **Fit** | zooms so the whole circuit fits (F) |
| **Find part** | searches every part type, library model and ready-made block (Ctrl+F or /) |

## Palette

**Browse all**, at the top of the palette, opens the [parts explorer](parts.md#the-parts-explorer) (Ctrl+L): every part by its
kind, with its figures and its symbol.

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

Wavy lines, light bulbs and suggestions on the drawing come from [the drawing assistant](assistant.md).

## Properties panel

What the right panel shows depends on what is selected.

**One part selected**: its fields, such as *Resistance 4.7k*. Click a field to type a value (`4k7`, `100n`, `2.2meg`
all work) or turn the wheel over it to step it: resistors and capacitors step through the E12 series, other values by
10 %, choices to the next option. A change goes into the running simulation at once. Sources have an **Edit waveform**
button. Below the fields: the part's voltage, current and power now (and in Real mode its load and temperature), the
net and voltage of each pin, and what the part is for.

**An analysis's tab open** (and no part selected): the analysis's settings, and below them

- **Parts** (Ideal or Real) and **Repeat it** (Once, Values or Real builds)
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
- the analyses; click one to open its tab
- the most useful keys, when there is room

**Something of the bottom panel clicked**, such as a trace, the trigger or the cursors: its settings, until you press Esc
or click in the drawing.

![The trigger's settings in the right panel](images/panel-trigger.png)

**Several things selected**: how many, and what you can do to them (rotate, mirror, copy, delete, make a sheet).

The panel's **Undock** button moves it into a window of its own, for example on a second monitor.

## Bottom panel

Everything you measure is here, and every view works the same way. Read it from the top:

1. **The tabs** choose what you look at. **Live** is the running circuit (its dot is green while it runs). Each analysis
   has a tab of its own, and **+ Analysis** adds one.
2. **The row of controls** runs it, sets its range, and holds the tools. Lost? **Auto set** finds the signal for you.
3. **The plot.**
4. **The boxes under the plot**, one for each trace, in the trace's colour. The dot hides or shows it. **+ Add** puts
   something new in the view.
5. **Click anything here to change it**: a trace, a box, the time, the trigger. Its settings open in the right panel, with
   a line that says what each is for, and stay there while you work.

![The live view: tabs, controls, plot, and a box for each trace](images/window.png)

| You want to | Do |
|---|---|
| see a voltage | **+ Add › A voltage**, then click a wire |
| see a current | **+ Add › A current**, then choose the part |
| see which frequencies get through | **+ Analysis › AC sweep (Bode plot)** |
| see which frequencies are in a signal | **+ Add › Spectrum (FFT)** |
| add, subtract or multiply two traces, or type a formula of them | **+ Add › Math** |
| get a number such as frequency or RMS | **+ Add › A value to measure** |
| compare before and after a change | **+ Add › Reference**, then change something |
| change a trace's scale, or do more with it | click the trace or its box: everything is on the right |
| see what another value of a part would do | an analysis's settings: **Repeat it › Values** |
| know if every board you build would work | an analysis's settings: **Repeat it › Real builds** |

![+ Add on the live view: each line says what it does](images/add-live.png)

[Live simulation](live-simulation.md) has everything about the live view, [Analyses](analyses.md) about the others.
When there are more analyses than room, the rest are in a menu at the end of the tabs. Tools that do not fit are in
**More ▾**. Drag the splitter above the panel to change its height.

### Analyses

**+ Analysis** beside the tabs, **Analyze** on the toolbar and the **Simulate** menu all have the same list of what
Melange can work out about the circuit, each with a few words of what it shows: a transient, an AC sweep (the Bode plot),
a DC sweep, the operating point, the spectrum (FFT) of a transient run, noise, the transfer function and sensitivity.
Choosing one runs it at once and shows the result. Change any of its settings on the right and it runs again by itself.
**Repeat it** there runs it for several values of a part, or for many real builds.

### Messages

The **Messages** tab, at the right, has the errors and warnings: the circuit's present problems first, then a log.

![The Messages tab](images/messages.png)

Its label carries their number. A message that names a part selects that part and
brings it into view when you click it. Problems that you fix leave the list by themselves.

The panel has its own **Undock** button too.

## Menus

The menu bar is the real Windows menu (so Alt, the underlined letters and screen readers work), drawn in Melange's
theme.

| Menu | Has |
|---|---|
| **File** | New, Open, Save, Save as, Export SPICE netlist, Export circuit or plot as a picture, Print circuit or plot, Exit |
| **Edit** | Undo, Redo, Copy, Paste, Duplicate, Select all, Rotate, Delete, Find a part, New component, New sheet, Make a sheet of the selection, Renumber parts, Settings |
| **View** | Fit, the live scope, the Bode plot (AC sweep), the analyses, Pause, [the layouts](#layouts-and-two-monitors), each panel in its own window, Reset the panels |
| **Simulate** | the same analyses as **+ Analysis**, run the shown one again (F5), Cancel, Real parts |
| **AI** | [ask about the circuit, fix a problem, reach a goal, draw from words, write a formula or program](ai.md), set up the AI |
| **Examples** | the [examples browser](examples.md) (Ctrl+E), as a whole or at one of its areas; your own circuits in Documents\Melange\Examples are in it too |
| **Help** | Keys (a list of the shortcuts), About Melange |

## Context menus

Right-click anything to see what you can do there. A part offers Toggle (for a switch), Edit value, Choose a model,
Edit waveform, Rotate, Copy, Duplicate, Delete, Net label here and, with a plot open, Plot this voltage or Plot its
current. The empty sheet offers Paste, Select all, Draw wire, Ground, Net label, Text note, Fit and Renumber parts. A
pane of the waveform viewer has its own menu for cursors, axes, panes and export. The boxes and buttons of the live scope
have short menus of what their settings on the right offer.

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
side share it, one above the other. Drag the edge between a side and the drawing to resize it. A narrow panel puts
its controls on more rows.

**Undock**, **Dock**, the View menu or closing a panel's window also move a panel: Dock puts it back where it was last
docked. **View > Reset the panels** puts everything back where it started. The drawing keeps its middle whatever
moves, and Melange remembers the layout between runs.

The part search, the parts explorer, the examples, the component editor, the settings and the waveform editor are windows of their own as
well. Move them anywhere, make them larger, and leave them open while you draw: each one comes back where it was.

### Layouts, and two monitors

**View › Layout** arranges all the panels in one click:

| Layout | Puts |
|---|---|
| **Standard** | parts left, settings right, measurements below: as Melange starts |
| **Large scope** | the measurements over most of the window |
| **Scope beside analyses** | the live scope and the analyses side by side below the drawing |
| **Wide screen** | the measurements at the right, full height |
| **Two monitors** | the drawing on this monitor; on the other one the live scope above and the analyses below it |

The main window stays where it is, and the whole circuit is fitted to its new place. With a single monitor, **Two
monitors** docks its panels instead.

![Two monitors: the drawing at the left, the live scope and an AC sweep on the other screen](images/two-monitors.png)

To keep an arrangement of your own, put the panels where you want them, on any monitor, and choose **View › Layout › Save
this layout…**. Type a name, and the layout is in the same menu from then on. Saving under the
same name replaces it.

Every layout is a small text file in the `layouts` folder beside the program (your own, for an installed Melange, in
`%LOCALAPPDATA%\Melange\layouts`), so you can copy one to another computer; delete the file
and the layout is gone the next time Melange starts (Messages says where a layout was saved). A panel's window is kept in percent of its
monitor, so it fits a screen of another size too.

### Two tabs at once

The analyses and the messages can move into a second panel, so you can watch the live scope
while a sweep, such as a Bode plot, sits beside it.

- **One click:** the small two-pane icon beside Undock puts the analyses (or the messages, when they show) beside the
  live scope, sharing the strip below the drawing. Drag the line between the two to share the width differently. In the second panel the same icon puts
  them back.
- **Drag a tab** wherever you want it; the analyses move together. The tab follows the mouse, with a note under it saying what letting go does, and
  the place it would take is shaded. Markers show where it can dock: beside the scope (in the middle of the scope
  panel), left or right (also the window's edges). Let go over the second panel to add the tab to it, over the scope
  panel to put it back, or anywhere else for a window of its own.
- **Right-click a tab** for the same moves as menu entries.

The second panel's tabs work there as in the first; it goes when its last tab leaves, and Live always
stays where it is.

![The live scope and the AC sweep side by side below the drawing](images/second-panel.png)

![The analyses dragged over the marker beside the scope: the shaded place it would take, and what letting go does](images/tab-drag.png)
