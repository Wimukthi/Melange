# Parts and libraries

[Documentation](README.md) › Parts and libraries

Melange has a set of built-in **part types** (a resistor, an NPN transistor, an op-amp …) and a **library** of more than
750 real parts (the 1N4148, the 2N3904, the TL072, the LM2596 …) that are models and subcircuits for those types, kept in plain
text files.

## Part types

### Passive and sources

| Type | Pins | Main settings |
|---|---|---|
| Resistor `R` | pin 1, pin 2 | resistance; temperature coefficients TC1, TC2 |
| Capacitor `C` | pin 1, pin 2 | capacitance, initial voltage |
| Inductor `L` | pin 1, pin 2 | inductance, initial current |
| Inductor coupling `K` | none | two inductors and a coupling coefficient k (0 to 1): a transformer |
| Switch `S` | pin 1, pin 2 | open or closed (10 mΩ / 1 GΩ); double-click toggles |
| Voltage source `V` | +, − | waveform: DC, sine, square, triangle, pulse, PWL |
| Current source `I` | + (current in), − (current out) | the same waveforms |

**Source waveforms.** Double-click a source for the waveform editor, which previews the waveform with its peak to
peak, mean and RMS.

| Waveform | Settings |
|---|---|
| DC | offset |
| Sine | offset, amplitude, frequency, phase, delay, damping |
| Square | offset, amplitude, frequency, duty |
| Triangle | offset, amplitude, frequency, phase |
| Pulse | initial value, pulsed value, delay, rise and fall time, pulse width, period (SPICE's PULSE) |
| PWL | a list of time and value points, once or repeating (SPICE's PWL) |

### Semiconductors

| Type | Pins | Model |
|---|---|---|
| Diode `D` | anode, cathode | SPICE diode: IS, N, RS, CJO, VJ, M, FC, TT, BV, IBV |
| NPN, PNP transistor `Q` | collector, base, emitter | SPICE Gummel-Poon: beta, Early voltages, knee currents, leakage, resistances, capacitances, transit times |
| N-, P-channel MOSFET `M` | drain, gate, source (bulk on source) | SPICE level 1: threshold, KP, lambda, body effect, capacitances |
| MOSFETs with bulk pin | drain, gate, source, bulk | the same, from the part search |
| Power MOSFETs (NVDMOS, PVDMOS) | drain, gate, source | SPICE VDMOS: smooth turn-on, gate charge, body diode, quasi-saturation |
| N-, P-channel JFET `J` | drain, gate, source | SPICE JFET: VTO, BETA, LAMBDA, B, resistances, capacitances |

The properties panel shows the settings people usually change. The other model parameters (marked *advanced* in the
engine) come from library models and SPICE files, and are kept and saved.

### Analog ICs and controlled sources

| Type | Pins | Settings |
|---|---|---|
| Op-amp `U` | out, in+, in− | open-loop gain, output maximum and minimum (an ideal op-amp; library op-amps are full macromodels) |
| Subcircuit `X` | from its definition | a library chip or your own `.subckt` |
| VCVS `E` | out+, out−, in+, in− | voltage gain |
| VCCS `G` | out+, out−, in+, in− | transconductance |
| CCCS `F` | out+, out− | current gain; the controlling voltage source |
| CCVS `H` | out+, out− | transresistance; the controlling voltage source |
| Behavioural source `B` | +, − | an expression (`v(a)*2`, `if(time > 1m, 5, 0)`), voltage or current output |
| Transfer function `H` | out+, out−, in+, in− | its formula H(s), gain, voltage or current output |

#### Transfer functions: a part given by its formula

**Laplace H(s)** in the palette is a filter, a controller or a whole subsystem written as a formula in *s*, before
there is a circuit for it:

| H(s) | What it does |
|---|---|
| `1/(1+s*1m)` | low-pass with the time constant 1 ms (159 Hz), like 1 kΩ and 1 µF |
| `s*1m/(1+s*1m)` | high-pass, 159 Hz |
| `1/(1+s*0.2m+(s*0.2m)^2)` | second-order low-pass, 796 Hz |
| `2+100/s` | a PI controller |
| `exp(-s*1m)` | a delay of 1 ms |

It takes numbers, `s`, `pi`, `+ - * /`, whole powers up to 20 (`^` or `**`) and delays `exp(-s*T)`. A gain that would
grow without end, such as `s*1m` alone, needs a limit: `s*1m/(1+s*1u)`. Roots of `s` are refused.
See the example [Control loop from transfer functions](examples.md#control-loop-from-transfer-functions).

#### Transmission lines

**Transm. line** `T` (pins a+, a−, b+, b−) is a cable or a long track. Its settings are the characteristic impedance
(50 Ω), the delay from end to end (about 5 ns per metre of cable) and the resistance of the whole line. A signal
arrives after the delay, and echoes come back from an end whose load differs from the impedance: see the example
[Echoes in a cable](examples.md#echoes-in-a-cable).

The line carries what flows between its own two conductors. For the outside of a coax, which carries a current of its
own, add a second line.

### Digital

Gates, inverters, D and JK flip-flops, the clock and the PWM generator are described in [Digital parts](digital.md), the
31 microcontrollers and boards in [Microcontrollers in C](microcontrollers.md).

### Markers

Ground, probe, net label, port, text note, sheet block. See [Drawing circuits](drawing.md).

## The library

The library is the `lib` folder beside `Melange.exe`. Nothing is compiled into the program: every model is in these
files, so you can read, fix and extend them.

| File | Holds |
|---|---|
| `Diodes.lib` | about 190 models: signal and rectifier diodes, Schottkys, zeners, LEDs |
| `Bipolar transistors.lib` | about 170 models and 18 subcircuits: small-signal, power and Darlington transistors |
| `MOSFETs.lib` | about 70 power MOSFETs as VDMOS models |
| `JFETs.lib` | about 40 JFETs |
| `Op-amps.lib` | about 90 op-amps and comparators |
| `LM3886.lib` | the LM3886 audio power amplifier with mute, a worked [example of a component](components.md#a-complete-example-the-lm3886) |
| `Regulators.lib` | about 45 linear regulators and references |
| `Switching converters.lib` | building blocks for buck, boost and isolated supplies, and chips and modules made of them: LM2596, LM2576, XL4015, MT3608, TPS54331, URB4805 ... |
| `PWM controllers.lib` | MC34063, UC3842 to UC3845, TL494, LM5116 |
| `Optocouplers and switches.lib` | optocouplers, thyristors, triacs, relays, analog switches and drivers |
| `Passive and electromechanical.lib` | transformers, bridges, batteries, crystals, sensors, lamps, loudspeakers, motors |
| `Vacuum tubes.lib` | triodes, pentodes and rectifier tubes |
| `Logic.lib` | logic gates and flip-flops as chips, with supply pins, and the 555 timer |
| `Counters and registers.lib` | counters, shift registers, multiplexers, decoders, adder, comparator |
| `Converters.lib` | ADC8/10/12, DAC8/10/12 |

The op-amps are Melange's own macromodels built from datasheet figures (open-loop gain, gain-bandwidth, slew rate,
output swing to each rail, supply current); the other devices are SPICE models or behavioural models from typical
datasheet values. A test reads and runs every one, and checks one of each kind against its datasheet.

### LEDs that shine

An LED on the sheet lights up in its colour with the current through it, and dims or blinks with it: see
[LEDs in five colours](examples.md#leds-in-five-colours). The colours are in `lib\LED light.txt`, a line for each kind
of LED; an LED of your own that has a line there lights up too.

### Switching supplies

The switching parts are behavioural: they switch at the chip's frequency, with its reference, soft start, current limit
and lockout, so ripple, start-up, load steps and a short circuit can be seen.

| Block | Is |
|---|---|
| `BUCK`, `BUCK-SYNC` | a step-down chip with its switch inside, with an outside diode or a second switch of its own |
| `BUCK-COMP` | the same with its compensation and soft-start pins |
| `BOOST`, `BOOST-SYNC` | a step-up chip |
| `DCDC`, `DCDC-DUAL` | an isolated module with one or two outputs, averaged: it does not switch, so it is quick |
| `DCDC-3PIN` | a module in place of a 78xx |

For a chip that is not in the list, place the block and set its values from the datasheet: `vref` (feedback or fixed
output voltage), `f` (frequency), `ilim` (current limit), `ron` and `vsat` (the switch). The top of
`lib\Switching converters.lib` explains every value.

To keep such a chip, open the [New component window](components.md#from-a-spice-model), choose **A SPICE model** and type
it in. One line does it, with the block's name and the figures from the datasheet:

```spice
* My step-down converter, 3.3 V, 2 A, 400 kHz
.subckt MYBUCK vin gnd sw fb en
X1 vin gnd sw fb en BUCK params: vref=3.3 f=400k ilim=3.5 ron=0.12
.ends MYBUCK
```

![The chip in the component window: its name, its symbol and its pins](images/component-buck.png)

The pins of a block are in the order of its `.subckt` line in that file. A chip of your own can use any other part of
Melange's library in the same way.

See it work in the example [Step-down supply with an LM2596](examples.md#step-down-supply-with-an-lm2596).

What they do not do: heat, thermal shutdown, light-load modes that skip pulses, and the compensation inside a chip, which
datasheets do not give. A load step is therefore typical, not exact, and input current is within some percent.
Every run starts from rest, so an operating point (DC) shows the chip off. A coil and diode without any loss ring for a
long time when the current ends, which also makes the simulation slow; a few kilohms across the coil stop it.

### Using a library part

- **Search**: Ctrl+F and type the part number (`2N3904`, `TL07`, `zener`). The search also matches each part's
  description.
- **Model field**: a diode, transistor, JFET, MOSFET or subcircuit has a Model field. Click it to pick from the
  models of that kind, or turn the wheel over it to step through them.
- **Subcircuit** (key **U**) starts as a TL072; its Model field picks any other chip.

A model, once chosen, is copied into your circuit file, so the file works on a computer that does not have the
library.

## The parts explorer

When you do not know a part's name yet, browse: press **Ctrl+L**, or **Browse all** at the top of the palette. The part
search has a **Browse all parts…** button too, which takes along what you have typed.

![The parts explorer with a search for NPN transistors for 60 V and more](images/parts-explorer.png)

- **Left:** the groups of the library, with how many parts each has. Click one to see its parts and its sections.
- **Middle:** the parts, with the voltage and the current of their description. Click **Name**, **Voltage** or
  **Current** to sort by it; a second click turns the order round, a third one takes it away.
- **Right:** the chosen part: its symbol, what it is, its pins, its values, and the examples that use it. Click an
  example to open it.

**Search by words and by figures.** Every word has to match, and `>` or `<` asks for a figure:

| Type | Finds |
|---|---|
| `npn >60V` | NPN transistors for 60 V and more |
| `mosfet <30mohm logic` | logic-level MOSFETs with 30 mΩ or less |
| `schottky >40V >3A` | Schottky diodes for at least 40 V and 3 A |
| `op-amp >10MHz audio` | audio op-amps from 10 MHz |
| `regulator 5V >1A` | regulators for 5 V and at least 1 A |

A figure is looked for in the part's description, so a part whose description does not name it is not found.

**Place it** (or Enter, or a double click on the row) puts the part at your mouse, over the drawing. The explorer stays
open for the next one. Is a transistor, a diode or a chip marked in the drawing, **Use it for Q1** gives that one the
chosen model instead.

![The group Optocouplers and switches with its sections](images/parts-groups.png)

Your own library files are the last group, **Your own**.

## Your own libraries

For a single part the [New component window](components.md) does all of this for you: paste the model, name it, save. It can also write the model from the figures of a datasheet, make a part from a drawing, or let an AI fill in the form.

Melange reads every `.lib`, `.mod` and `.sub` file in:

1. the `lib` folder beside the program,
2. the folders listed in Settings › Editing › Library folders (separated by `;`),
3. `Documents\Melange\Libraries`.

A library file is ordinary SPICE text:

- every `.model` of a type Melange has becomes a model for that part type;
- every `.subckt` becomes a chip for the Subcircuit part, with the models it uses copied inside it;
- the `*` comment line right before a `.model` or `.subckt` is its description in the part search and the parts explorer;
- `* --- Zener diodes` starts a section of the parts explorer, `* === Diodes` a group (without one, the file's name is the group);
- anything else is skipped with a warning in the Messages tab.

Vendor models usually work as they are: parameters Melange does not use are dropped with a warning naming them.
Encrypted models cannot be read.

```spice
* My favourite small-signal NPN, from its datasheet
.model MYNPN NPN(IS=14f BF=200 VAF=74 CJE=22p CJC=7p TF=400p)
```

Logic chips with their behaviour in a `.code` block are described in
[Writing your own logic chip](digital.md#writing-your-own-logic-chip).
