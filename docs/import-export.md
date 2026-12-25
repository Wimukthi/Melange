# Import and export

[Documentation](README.md) › Import and export

Melange opens the files of other circuit programs, writes SPICE netlists, and makes pictures for documents and
print. It never changes the other programs' files: an imported circuit opens as a new, unsaved Melange circuit.

Open a file with **File › Open**, by dragging it onto the window, or by naming it on the command line.

## KiCad schematics (`.kicad_sch`)

KiCad 6 and later.

- The **whole hierarchy** becomes one drawing, its sheets placed below each other.
- **Nets follow KiCad's own rules** (wire ends, junctions, local and global labels, power symbols, hidden power pins,
  sheet pins), not the look of the picture.
- Each **symbol becomes a part** by its simulation fields (`Sim.*` or the older `Spice_*`), or else by its reference,
  library name, value and pin names, with models from Melange's library.
- **Your own symbols work too.** Melange goes by what a symbol says, not by whose it is: several gates or op-amps in
  one box (`1A 1B 1Y 2A ...`), relays, bridge rectifiers, four-terminal shunts, resistor networks, RGB LEDs, and
  regulators by their output voltage (`HT7533` is 3.3 V).
- **Switching supplies**: a buck or boost chip, or a DC/DC module, that the library does not have becomes a general one
  with the volts, amps and frequency from its description. The message lists what was read, and what was assumed. An
  adjustable chip is left out when nothing says its feedback voltage; a `reference` line in the file below adds it.
- **No exact model?** Diodes, transistors and bridges get the library part with the nearest ratings. The message names
  it, so you can check that it is close enough.
- **Checked against KiCad**: after drawing, every net is compared with KiCad's. A net that came out wrong is drawn
  with labels at its pins instead of wires, and any net that still cannot be matched is named in a message.
- A supply net with a voltage in its name and no source (`+5V`, `VCC_12V`) gets a source.
- Whatever was left out, guessed or replaced is listed in the **Messages** tab.

Not read: KiCad 5's older `.sch` format. Buses are joined by their labels only.

**Teach it a name.** Which names mean the same part or pin is in a text file, `lib\Import names.txt`. To add your own,
put a file of the same name in your library folder (`Documents\Melange\Libraries`); its lines come first:

```
* MYAMP1, MYAMP2 ... are the same as an LM358
part LM358 = MYAMP*
* a pin called "result" is an output
pin out = result
* the coil pins, then the common, the closed and the open contact
relay MYRELAY* = 2 5  1 4 3
* adjustable switching chips with 0.8 V at their feedback pin
reference 0.8 = MYBUCK*
* ... and their switching frequency, where the description does not say it
frequency 500000 = MYBUCK*
```

In a name `*` is anything, `?` one character and `#` one digit; capitals do not matter. The file that comes with Melange
explains the other kinds of lines, such as `rating` (how a part number says its amps and volts), `output` (how it says a
regulator's voltage) and `open pins` (pins that a symbol may lack).

The feedback voltages in it are typical ones, written down without checking every datasheet. Compare the one the
message names with yours: the output voltage follows from it.

## LTspice drawings (`.asc`)

- Melange looks for what the drawing uses (symbols `.asy`, sheets, `.model`, `.lib` and `.include` files,
  subcircuits) beside it, then in LTspice's folders on this computer, then in its own library. Everything it finds
  is copied into the circuit, which then needs none of those files.
- `lib/ltspice-symbols.txt` knows the pins of LTspice's usual symbols, so a computer without LTspice can open most
  drawings too.
- LTspice's own extensions are translated: A devices, resistance inside L, C and V, ideal diodes, `.param` in any
  order, currents in expressions.
- Five-pin op-amps are drawn as triangles with their supply pins.
- Every net is checked against the original, as for KiCad.

Not read: encrypted chip models and EXP sources. They are listed in Messages.

## SPICE netlists (`.cir`, `.net`, `.sp`, `.spi`)

A netlist has no drawing, so Melange lays one out: a part's column is its distance from the signal source, supplies
become labels, and a router draws the wires. A net it cannot route gets labels; above 300 parts, all nets do.

Melange reads the part of SPICE its parts can represent, and refuses anything else with a line number, so nothing is
ever simulated differently from what the netlist says:

- R, C, L, K, V, I, D, Q, M, J, E, F, G, H, B, S, W, X lines
- T lines (`Z0=` with `TD=` or `F= NL=`), and O lines with an LTRA model that has L and C
- E, G and B lines with LTspice's `Laplace=H(s)`, and PSpice's `LAPLACE {V(in)} = {H(s)}`
- `.model`, `.subckt` (nested, with `params:`), `.include`, `.lib file section`
- `.param` and `{expression}` values, `.func` functions; POLY and VALUE forms of E, F, G, H become behavioural sources
- PULSE, PWL (including `PWL FILE=`), SIN and the SPICE number suffixes
- `.temp`, `.options temp tnom method=gear`
- `.op`, `.tran`, `.ac`, `.dc`, `.noise`, `.tf`, `.sens`, `.meas`, `.four`, `.step`

A `.step` in a netlist or an LTspice drawing becomes the step of its analyses
([Stepping a value](analyses.md#stepping-a-value)) when it steps a source, the temperature, or a `.param` that is the
whole value of one resistor, capacitor, inductor or source, such as `R1 a b {rx}`. Any other is opened at its first
value, with a note, and so is a second `.step`.

## Exporting a SPICE netlist

**File › Export SPICE netlist** writes the circuit as a deck that ngspice runs and that Melange reads back into the same
circuit, with a `.tran` of its time step over ten scope divisions.

- Every semiconductor gets its own `.model` with the parameters that differ from the defaults.
- Subcircuit definitions come first.
- The op-amp is written as a clamped behavioural source and the switch as a 10 mΩ or 1 GΩ resistor.
- A transfer function is written with LTspice's `Laplace=`, which LTspice and Melange read and ngspice does not.
- Gates and inverters are written as behavioural sources without their delay. Flip-flops, clocks and PWM
  generators cannot be written; such circuits are refused with a message.
- A microcontroller is written with its description and its C program, in lines that Melange reads back. No other simulator can
  run it.

## Pictures

**File › Export circuit as a picture** and **Export plot as a picture** write a **PDF** or an **SVG** (the file name's
ending decides). The circuit is cut to what is drawn; the plot is whatever the bottom panel shows (the scope, or an
analysis's plot or table).

- Drawn by the same code as the window, so they look the same, at any size.
- Letters are outlines, so no font is needed to view them; a PDF also carries the text invisibly, so it can be
  searched.
- The grid, the selection, the mouse and the current dots are left out.
- Colours: the Paper scheme on white with the wires as dark as the parts, or the window's own colours
  (Settings › Drawing › Exports and prints).

Here is the common-emitter example exported as SVG:

![The common-emitter amplifier as an SVG picture](images/circuit-ce-amp.svg)

## Printing

**File › Print circuit** (**Ctrl+P**) and **Print plot** open the Windows print dialog. The page is turned to suit the
picture, which is printed as large as fits, up to twice its size. Transparency is blended with the background, since
printers have none.
