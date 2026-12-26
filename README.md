<div align="center">

# Melange

**Draw a circuit, press Run, and watch it work.**

A native Windows circuit simulator with a live oscilloscope, a SPICE-class engine checked against ngspice,
mixed analog and digital simulation, and a library of more than 750 real parts, in one small program.

![Windows 10 and 11](https://img.shields.io/badge/Windows-10%20%7C%2011-0078D4?logo=windows&logoColor=white)
![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white)
![Direct2D](https://img.shields.io/badge/graphics-Direct2D-5C2D91)
![Version 0.16.0](https://img.shields.io/badge/version-0.16.0-2EA44F)

![Melange running a class AB power amplifier, with the live scope below and the circuit overview on the right](docs/images/hero.png)

</div>

---

## Why Melange

Most simulators make you draw, run and then read a plot. Melange runs **while you draw**: the scope sweeps live, wires
glow with their voltage, current dots move through the parts, and changing a value (turn the mouse wheel over a
resistor) changes the waveform in front of you. Underneath sits a real engine (the SPICE device models, step control,
sparse matrices) whose results are compared point by point with ngspice.

It is meant for everyone from someone building their first LED circuit to an engineer checking a regulator loop.

## Highlights

<table>
<tr>
<td width="50%" valign="top">

### Live, like a bench
- Oscilloscope with 10 × 8 divisions, channels with their own volts/div, coupling and position, a trigger with source, edge, level, position and Auto/Normal/Single/Roll modes, 20 screens of memory to zoom through, current probes, 24 automatic measurements with statistics, a table of every trace's values, cursors
- Runs in slow motion, in real time or as fast as your computer can, and says how fast that is
- Math traces from any formula, live spectra (FFT), XY mode, afterglow and reference traces
- One rule for all of it: **+ Add** puts something on the screen, a click on anything opens its settings on the right
- Edit values while the circuit runs; the simulation follows without restarting
- Wires coloured by voltage, moving current dots, the value under the mouse
- A Bode plot (the AC sweep) that updates in the background after every change

</td>
<td width="50%" valign="top">

### A real engine
- SPICE models: Gummel-Poon BJTs, level 1 and VDMOS power MOSFETs, JFETs, diodes with breakdown and charge storage
- Transmission lines, and filters or controllers given as a formula H(s)
- Operating point, transient, AC, DC sweep, noise, transfer function, sensitivity
- Trapezoidal and Gear-2 integration with error-controlled time steps
- **Repeat it** in any analysis: once, for several values of a part or temperatures with the curves overlaid, or for many real builds
- Real builds are Monte Carlo and worst-case runs: the band real boards lie in, their statistics and histograms
- Every model and analysis checked against **ngspice 47** reference results
- **Real mode**: capacitors with ESR, ESL and leakage, inductors with winding resistance, sources with their internal resistance, ratings (an overloaded part glows, one at twice its rating burns out and smokes), self-heating with thermal runaway, thermal and shot noise at their true levels, ceramic capacitors that lose capacitance with DC bias, saturating inductors, current-limited supplies, and real builds on the scope: faint traces of eight builds spread by the parts' tolerances

</td>
</tr>
<tr>
<td valign="top">

### Analog meets digital
- Gates, inverters, D and JK flip-flops, clocks and PWM generators
- **31 real microcontrollers and boards** programmed in C: Arduino, ATtiny, PIC, 8051, STM32, Raspberry Pi Pico, ESP32 and more, with your own Arduino sketches (drop an `.ino` file on the window), and a program editor that completes, explains and marks mistakes
- Counters, shift registers, multiplexers, ADCs and DACs as library chips
- Logic that takes its levels from its own supply pins (12 V CMOS works)

### Power supplies
- Buck, boost and isolated converters that switch cycle by cycle: LM2596, MT3608, UC3843, TL494, MC34063 and more
- Building blocks for any other chip: enter its reference, frequency and current limit

</td>
<td valign="top">

### Works with your other tools
- Opens **KiCad** schematics, **LTspice** drawings and **SPICE** netlists
- Exports SPICE netlists that ngspice runs
- Exports circuits and plots as **PDF** or **SVG**, and prints them
- A **parts explorer** for the whole library: browse by kind, search by figures (`npn >60V`), see symbol, pins and values
- Parts, examples, layouts and colour schemes are plain files you can add to
- More than 100 [example circuits](docs/examples.md) from all areas, from an LED and its resistor to a complete stereo FM receiver with 31 transistors

### Your own parts
- Fill in a few figures from the datasheet: Melange writes the model and measures it against them
- Or paste the maker's SPICE model, make a part from a drawing, or let an AI read the datasheet

### Learn while you draw
- A **drawing assistant** underlines mistakes, offers fixes it has already tried in the simulator, and suggests what comes next
- Rest on a part: what it does in *this* circuit, with your numbers in the formula
- Type `divider 12V 5V` or `555 blinker 2 Hz` and get the wired circuit
- No AI, no internet: its rules are text files you can add to

### An AI at your side, if you want one
- **Ask** how the circuit works, **fix** what is wrong, **reach a goal** ("3.3 V at 1 A"), **draw** a circuit from words, or have a formula or program **written**
- Melange tries every proposal on a copy and shows the measured result before you take it
- Any provider with your own key, or a model on your own PC

</td>
</tr>
</table>

## A look around

| | |
|:---:|:---:|
| ![AC sweep of a Sallen-Key filter](docs/images/results-ac.png) | ![The waveform editor for a voltage source](docs/images/waveform-editor.png) |
| **Analyses** with a zoomable waveform viewer, cursors and trace math | **Waveform editor** with a live preview for every source |
| ![An LM2596 step-down converter starting up](docs/images/examples/lm2596.png) | ![The New component window with an op-amp made from its datasheet](docs/images/component-values.png) |
| **Switching supplies**: ripple, start-up and load steps | **Your own parts** from the figures of a datasheet, each one measured |
| ![The examples browser](docs/images/examples-browser.png) | ![The drawing assistant suggesting the next part](docs/images/assist-next.png) |
| **Examples browser**: more than 100 running circuits, found by area or by a word | **Drawing assistant**: suggests what comes next, without an AI |
| ![The program editor with a program in C](docs/images/code-editor.png) | ![The Settings dialog with seventeen colour schemes](docs/images/settings-schemes.png) |
| **Real microcontrollers** in your circuit, programmed in C | **Seventeen colour schemes**, every colour changeable |
| ![The drawing assistant explains and fixes an LED without a resistor](docs/images/assist-mark.png) | ![A 555 blinker made by typing its name](docs/images/assist-blinker.png) |
| **Drawing assistant**: what is wrong, a tested fix, and why | **Ready-made blocks**: type what you need, with your numbers |
| ![An AI finds the missing resistor, and Melange tries the repair](docs/images/ai-fix.png) | ![Values for a goal, measured](docs/images/ai-goal.png) |
| **Fix a problem** with an AI: the repair is tried before you take it | **Reach a goal**: the AI proposes values, Melange measures them |

## Quick start

1. Install Melange from a release (`MelangeSetup-<version>-x64.exe`, into Program Files) or
   [build it from source](docs/building.md).
2. Start it. An example circuit opens and runs.
3. Press **Ctrl+E** to browse more than 100 finished examples, or press **Ctrl+N** and draw your own:
   press **V** and click to place a source, **R** for a resistor, **G** for ground, **W** to draw wires,
   **T** for a probe. The scope shows the probe at once.

The [Getting started](docs/getting-started.md) guide walks through a first circuit step by step.

## Documentation

| Guide | What is in it |
|---|---|
| [Getting started](docs/getting-started.md) | Install, your first circuit, reading the scope |
| [A tour of the window](docs/tour.md) | Toolbar, palette, drawing, properties, scope, menus, panels, layouts for one or two monitors |
| [Drawing circuits](docs/drawing.md) | Placing, wiring, net labels, buses, sheets, notes, part search |
| [The drawing assistant](docs/assistant.md) | Tips, tested fixes, suggestions and ready-made blocks while you draw |
| [Live simulation](docs/live-simulation.md) | Run, scope, Bode plot, editing values while it runs |
| [Analyses](docs/analyses.md) | OP, transient, AC, DC, noise, TF, sensitivity; the waveform viewer |
| [Digital parts](docs/digital.md) | Gates, flip-flops, clocks, PWM, logic chips |
| [Microcontrollers in C](docs/microcontrollers.md) | Arduino, AVR, PIC, STM32, ESP32 and more, their programs and the program editor |
| [Working with an AI](docs/ai.md) | Ask about a circuit, fix a problem, reach a goal, draw from words, write formulas and programs, teach Melange a tip |
| [Parts and libraries](docs/parts.md) | Every part type, the library files, switching supplies, adding your own models |
| [Making your own component](docs/components.md) | A part that is not in the library, from its datasheet, by hand or with an AI, or from its maker's SPICE model |
| [Real parts](docs/real-parts.md) | Real mode: ESR, ESL, leakage, winding and source resistance, ratings and burnt parts, self-heating, noise, nonlinear parts, real builds on the scope, from a file |
| [Import and export](docs/import-export.md) | KiCad, LTspice, SPICE; PDF, SVG, printing |
| [Settings and colour schemes](docs/settings.md) | Every setting, schemes, Melange.ini |
| [Keyboard and mouse](docs/shortcuts.md) | All shortcuts in one place |
| [Examples](docs/examples.md) | A gallery of the circuits that come with Melange |
| [The .ohm file format](docs/file-format.md) | The text format of Melange's circuit files |
| [Command line](docs/command-line.md) | Opening files, screenshots and pictures from scripts |
| [How the engine works](docs/engine.md) | The simulator's methods and how it is checked against ngspice |
| [Building from source](docs/building.md) | Toolchain, build, tests, project layout, code rules |

## Requirements

- Windows 10 or Windows 11, 64-bit
- Nothing else: no runtime, no .NET, no Python. Melange is one executable plus its `lib`, `kinds`, `examples`, `schemes` and `layouts` folders.

## Status

Melange is at version 0.16.0. Phases 0 to 5 of the [roadmap](ROADMAP.md) are done: the engine, accuracy work,
SPICE interoperability, the analyses, the professional interface and mixed-signal simulation. So are Real mode, the
bench-style scope, sweeps and Monte Carlo, the component editor, switching supplies, the AI menu and the drawing assistant, built since. The full technical
specification is in [SPEC.md](SPEC.md).
