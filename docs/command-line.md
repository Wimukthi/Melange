# Command line

[Documentation](README.md) › Command line

## Opening a file

```powershell
Melange.exe circuit.ohm
```

Opens the file, as **File › Open** would. KiCad (`.kicad_sch`), LTspice (`.asc`) and SPICE (`.cir .net .sp .spi`)
files open as new circuits.

## Pictures without a window

`--screenshot` renders one frame offscreen and writes it to a file, without ever showing a window. Use it for
documentation, reports and automated checks; every picture in these docs was made this way.

```powershell
Melange.exe --screenshot out.png --file "examples\04-Amplifiers and audio\01-ce-amp.ohm" --size 1600x1000
```

The output's ending decides what is written: **`.png`** is the whole window; **`.pdf`** or **`.svg`** is the circuit as a
vector picture, or the plot when `--tab` or `--simulate` is given.

| Option | Does |
|---|---|
| `--file PATH` | the circuit to open |
| `--example KEY` | a built-in example by key, such as `ce-amp` |
| `--run SECONDS` | simulate this much circuit time first |
| `--size WxH` | the window size in pixels, such as `1600x1000` |
| `--scale FACTOR` | the display scaling, such as `1.5` |
| `--tab scope\|results\|messages` | the bottom panel's tab (`bode`: the same as `--simulate ac`) |
| `--simulate op\|tran\|ac\|dc\|noise\|tf\|sens` | run that analysis and show its tab; `spectrum` the FFT of a transient; with `:N` after it, for Monte Carlo, the histogram of the probes' figure N, from 0 |
| `--cursors` | turn the waveform viewer's cursors on |
| `--select ID` | select a part |
| `--list KEY` | open the list of choices under this box of the right panel, for example `--select V1 --list wave` |
| `--menu` | open the context menu of the selected part (or of the empty sheet) |
| `--add` | open the + Add menu of the view shown |
| `--topic NAME` | the settings the right panel shows: `ch:P1`, `time`, `trig`, `cursors`, `math` (a new one), `math:M1`, `meas`, `refs`, `screen` or `trace:V(P1)` |
| `--source` | open the waveform editor of the selected source |
| `--examples TEXT` | open the examples browser with this text, or at the area of this name |
| `--parts TEXT` | open the parts explorer with this text, or at the group of this name |
| `--find TEXT` | open the part search with this text |
| `--settings PAGE` | open the settings at a page: Schemes, Colours, Drawing, Editing, Simulation, AI, Updates |
| `--component FILE` | open the component window with the model in this file; `new` for an empty one, `drawing` to make it from the circuit's last sheet, `ask` for the page of an AI chat |
| `--code ID` | the program editor of this microcontroller instead of the main window |
| `--code-do STEP` | with `--code`, a step in the editor first (repeatable): `go:12:1` puts the caret at a line and column, `type:TEXT` types, `key:tab`, `act:side1` shows Functions |
| `--about` | open the About box |
| `--scheme NAME` | use a colour scheme, such as `Nord` |
| `--set KEY=VALUE` | set any setting, such as `paletteSize=Compact` (repeatable) |
| `--sheet X1` | show the inside of a sheet block (`X1.X2` for deeper) |
| `--mouse XxY` | put the mouse at this point, to show hover tags |
| `--printer NAME` | print to that printer instead |

The program exits with 0 on success. On any error it prints a message to stderr and exits with 1.

### Examples

```powershell
# An AC sweep of the Sallen-Key filter, as a picture of the plot
Melange.exe --screenshot bode.svg --file "examples\06-Filters\07-sallen-key.ohm" --simulate ac

# The class AB amplifier after 20 ms, at 150 % scaling, in the Paper scheme
Melange.exe --screenshot amp.png --example class-ab-amp --run 0.02 --scale 1.5 --scheme Paper

# The circuit alone, as a PDF
Melange.exe --screenshot circuit.pdf --file mycircuit.ohm
```

## Testing the real window

| Option | Does |
|---|---|
| `--smoke out.png` | opens the real window without showing it, exercises it and writes what it drew |
| `--window-shot out.png` | shows the window without taking the focus and writes what it draws; also `out-menu.png` with the Edit menu open |
| `--window-shot out.png --undock` | undocks both panels first and also writes `out-scope.png` and `out-props.png` |
| `--window-shot out.png --layout NAME` | arranges the panels as that layout of the View menu first, such as `"Two monitors"` |

These neither read nor write the saved window layout.
