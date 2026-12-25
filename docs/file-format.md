# The .ohm file format

[Documentation](README.md) › The .ohm file format

Melange circuits are UTF-8 text files with the extension `.ohm`, one item per line. They are easy to read, to compare
in version control, and to write from a script.

## A complete example

The *RC charging* example:

```text
Melange 2
title RC charging
description A square wave charges and discharges the capacitor through the resistor - the probe shows the exponential curves. Change R1 or C1 to change the time constant.
dt 1e-05
div 0.002
part V1 V 0 0 1 amplitude=5 duty=0.5 freq=100 offset=5 wave=2
part R1 R 6 -8 0 value=1000
part C1 C 12 0 1 value=4.7e-06
ground GND1 0 4 0
ground GND2 12 4 0
probe P1 16 -2 0
wire 0 -2 0 -8
wire 0 -8 4 -8
wire 8 -8 12 -8
wire 12 -8 12 -2
wire 12 -2 16 -2
wire 0 2 0 4
wire 12 2 12 4
end
```

## Rules

- The first line is `Melange 2`. Files that start `Melange 1` or `OhmBench 1` (older formats) still open.
- The last line is `end`; nothing may follow it.
- Fields are separated by spaces. Coordinates are whole grid units; y grows downwards.
- Text that may contain spaces (notes, programs, expressions, subcircuit text) is **escaped**: `\s` for a space,
  `\n` for a new line, `\r` and `\t` for a carriage return and a tab, `\\` for a backslash. The `title` and
  `description` lines take the rest of the line as it is.
- Numbers are written in their shortest exact form.
- Anything Melange does not understand is an error with its line number; a file is never half read.

## Header lines

| Line | Meaning |
|---|---|
| `title TEXT` | the circuit's name (the rest of the line) |
| `description TEXT` | what the circuit shows and what to try; written only when not empty |
| `dt SECONDS` | the live simulation's time step |
| `div SECONDS` | the scope's time per division |

## Parts

```text
part ID TYPE X Y ROT [key=value ...]
```

- `ID` is the part's name (`R1`, `Rload`).
- `TYPE` is a part type: `R C L V I D NPN PNP NMOS PMOS NMOS4 PMOS4 NVDMOS PVDMOS NJFET PJFET E G F H K B T Laplace OpAmp
  Switch Gate Inverter DFF JKFF Clock PWM MCU X`.
- `ROT` is 0 to 3 for a quarter turn each; add 4 to mirror the part left to right first.
- `key=value` pairs are the part's parameters; a parameter left out has its default. Library models add
  `model=NAME`. References to other parts are `ref=NAME`, in order (the controlling source of F and H, the two
  inductors of K). Expressions are `expr=` (escaped), and so is the C program of a microcontroller, which is an `X` part.
- A subcircuit part has `subckt=NAME`, naming a `subckt` line in the same file; a sheet block has `subckt=NAME
  model=sheet`, naming a `sheet`.

## Markers

| Line | Meaning |
|---|---|
| `ground ID X Y ROT` | a ground |
| `probe ID X Y ROT [key=value ...]` | a probe; its scope channel's settings, only those that differ from the default: `show=0` hidden, `vdiv=` volts per division (absent: automatic), `pos=` offset in divisions (-8 to 8), `coupling=1` AC or `2` ground, `invert=1`; `of=R1` makes it a current probe, showing part R1's current in amps |
| `label ID X Y ROT NAME` | a net label; every label with the same NAME is one net, `0` is ground |
| `port ID X Y ROT NAME` | a port: a pin of the sheet it is on |
| `note ID X Y TEXT` | a text note (escaped, at most 500 characters) |

## Wires

```text
wire X1 Y1 X2 Y2
bus  X1 Y1 X2 Y2
```

Straight segments between grid points. Wires connect where an end meets a pin, another end, or the middle of a wire.

## Analyses

```text
analysis TYPE key=value ...
```

`TYPE` is `op`, `tran`, `ac`, `dc`, `noise`, `tf` or `sens`; the keys are the analysis's settings. A transient:

```text
analysis tran tstop=0.004 tstep=2e-06 tmax=0 uic=0 gear=0
```

One that steps a value has more keys (without `step` there are none of them): `step` the part, or `temp`; `stepParam`
which of its values, empty for the main one; `stepValues` 0 a list, 1 even steps, 2 even ratios; then `stepList`, or
`stepFrom`, `stepTo` and `stepRuns`. With `step=tolerance` (Monte Carlo and worst case) they are `tolPick` 0 random,
1 bell curve, 2 worst case; `tolBuilds`; `tolR`, `tolC` and `tolL` in percent; `tolOwn`, the other parts; and `tolSeed`
when it is not 1. A space in a value is written `\s`:

```text
analysis tran tstop=0.004 tstep=2e-06 tmax=0 uic=0 gear=0 step=R1 stepParam= stepValues=0 stepList=1k\s2.2k\s4.7k
```

## The scope's trigger

```text
trigger source=P2 slope=1 level=2.5 mode=1 pos=0.5
```

Only what differs from the default is written, and without a line the trigger is the default: the first probe, rising
edge, automatic level, Auto mode, at the left edge. `slope` is 0 rising, 1 falling, 2 either; `level` in volts (left out:
automatic); `mode` 0 Auto, 1 Normal, 2 Single, 3 Roll; `pos` from 0 (the left edge) to 1 (the right edge).

## Scope measurements

```text
measure rise P1
measure delay P1 P2
```

One line per measurement, at most eight: the kind, then the probe (delay and phase: two probes). The kinds are `max`,
`min`, `pkpk`, `top`, `base`, `amp`, `mean`, `cmean`, `rms`, `crms`, `acrms`, `freq`, `period`, `pwidth`, `nwidth`,
`duty`, `nduty`, `rise`, `fall`, `over`, `pre`, `edges`, `delay` and `phase`.

## Real mode

```text
real on
realkind [C: Ceramic X7R]\nesr = 0.005 + 5e-11 / value\nesl = 0.8n\n...
```

`real on` builds the circuit from [real parts](real-parts.md); `ghosts on` adds the scope's
eight faint [real builds](real-parts.md#real-builds-on-the-scope). Each `realkind` line holds one kind the circuit uses,
escaped, in the format of `lib\Real parts.ini`. A resistor, capacitor, inductor or source names its kind with
`model=NAME`; without one it takes the automatic kind. A diode or transistor's `model=` is its library model, and its
ratings come from the kind whose `models` list fits it.

## Subcircuit definitions

```text
subckt .subckt NAME pins...\n...lines...\n.ends NAME
```

One line holding the escaped SPICE text of a `.subckt` the circuit uses. Library parts are copied in this way, so the
file works without the library. A `*.drawing` line in it says how the part is drawn
([Making your own component](components.md#the-file)).

## Sheets

```text
sheet NAME
...parts, markers and wires of that sheet...
```

Everything after a `sheet` line, up to the next `sheet` line or `end`, belongs to that sheet. The lines before the
first `sheet` are the main drawing.

## Limits

At most 100 analyses and 200 sheets per file. A part's name has letters, digits and `_`; a net name or sheet name has
letters, digits, `_`, `+` and `-`.
