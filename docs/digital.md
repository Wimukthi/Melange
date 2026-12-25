# Digital parts

[Documentation](README.md) › Digital parts

Melange simulates analog and digital parts together in one circuit. Digital parts change on events (an edge, a
delay running out) instead of on every analog step, and where a digital output drives an analog net it does so through
a resistance along a short ramp, so the analog side sees a real edge.

![A 12 V CMOS oscillator and divider](images/digital-12v.png)

## The parts

| Part | Pins | Settings |
|---|---|---|
| **Logic gate** | out, in1, in2, vdd, vss | kind: AND, NAND, OR, NOR, XOR, XNOR |
| **Inverter** | out, in, vdd, vss | inverter or buffer |
| **D flip-flop** | q, qn, d, clk, set, reset, vdd, vss | rising edge, falling edge, or a latch that follows d while clk is high |
| **JK flip-flop** | q, qn, j, clk, k, set, reset, vdd, vss | clock edge |
| **Clock** | out, vdd, vss | frequency, duty (50 %), delay before it starts |
| **PWM generator** | out, in, vdd, vss | frequency; the duty follows the input voltage |

Every digital part shares these settings:

| Setting | Default | Meaning |
|---|---|---|
| high | 5 V | the high level, while the supply pins are not connected |
| delay | 10 ns | how long an output takes to follow; inertial, so a shorter pulse disappears |
| hyst | 0.1 | input hysteresis, as a share of the swing |
| threshold | 0.5 | the switching point, as a share of the swing (advanced) |
| rout | 50 Ω | output resistance (advanced) |
| edge | 5 ns | how long an output takes to swing (advanced) |

Flip-flops also have **first**, the state they start in. **set** and **reset** are active high. An input connected to
nothing reads low; set, reset, q and qn may be left open without a warning. Inputs draw no current.

## Supply pins

Every digital part has a **+** pin (vdd) and a **−** pin (vss).

- **Both connected** (ground counts): the part runs from them like a real CMOS chip. Its thresholds are shares of
  vdd − vss, a high output switches to vdd and a low one to vss through rout, and the output current really comes from
  the supply. A 12 V supply gives 0–12 V logic.
- **Either one open**: the part ignores them and uses its *high* setting. Handy for quick logic sketches.

Nets that mix parts on different supplies are followed by their voltages, so a 5 V clock driving a 12 V chip only
switches it if it really crosses that chip's threshold.

## Microcontrollers

Real microcontrollers and boards, from an ATtiny to an ESP32, run programs in C: they have a page of their own,
**[Microcontrollers in C](microcontrollers.md)**.

## Library logic chips

The library has real chips whose behaviour is written in files, in a [small language](#the-language-of-logic-chips):

| Kind | Chips |
|---|---|
| Counters | 74HC161, 74HC193, 74HC4040, CD4017, CD4520 |
| Shift registers and registers | 74HC595, 74HC164, 74HC273 |
| Multiplexers and decoders | 74HC151, 74HC157, 74HC138, CD4051 (analog) |
| Arithmetic | 74HC283 adder, 74HC85 comparator |
| Converters | ADC8, ADC10, ADC12, DAC8, DAC10, DAC12 |

Place one with the part search (**Ctrl+F**, type its name) or the Subcircuit part's Model field. All of them take
their levels from their vdd and vss pins. Outputs you do not need may stay open; an open input gives a warning, as it
should.

![An ADC and a DAC sampling a sine](images/sampling.png)

### Writing your own logic chip

The easy way is the [New component window](components.md#a-logic-chip): enter the pins and what each output does, and Melange writes
and tests the chip. This is what such a file looks like inside.

A chip is a `.subckt` in a `.lib` file with a `U … logic` line and a `.code` block. This is the 74HC161 from
`lib/Counters and registers.lib`:

```spice
* 4-bit synchronous binary counter, high-speed CMOS ...
.subckt 74HC161 cp mr pe cep cet d0 d1 d2 d3 q0 q1 q2 q3 tc vdd vss
.drawing left=9
U1 q0 q1 q2 q3 tc cp mr pe cep cet d0 d1 d2 d3 vdd vss logic outputs=5 code=main delay=17n
Rq vdd vss 10meg
.code main
supply vdd vss
if (rise(cp) && !pe) n = d0 + 2*d1 + 4*d2 + 8*d3
if (rise(cp) && pe && cep && cet) n = mod(n + 1, 16)
if (!mr) n = 0
q0 = bit(n, 0)
q1 = bit(n, 1)
q2 = bit(n, 2)
q3 = bit(n, 3)
tc = cet && n == 15
.endcode
.ends 74HC161
```

- The `U` line lists the outputs first (`outputs=5` of them), then the inputs. It may set `high`, `delay`,
  `threshold`, `hyst`, `rout` and `edge`.
- The program runs whenever an input crosses its threshold, and once at the start with all variables at 0.
- `supply vdd vss` names the last two inputs as the chip's supply, with the behaviour described under
  [Supply pins](#supply-pins).
- `.drawing left=9` puts the first nine pins down the left of the box and the rest down the right.
- The comment line right before `.subckt` is the description the part search shows.
- Up to 32 inputs and 32 outputs.
- Without a `supply` line, inputs and outputs are measured against the circuit's ground, not against a pin of the chip.
  A chip whose own ground may sit at another voltage, such as an inverting converter, first brings its signals to ground
  with a B source:
  `Bx x 0 V={V(in,gnd)}`.
- In place of `logic` the line may name one of Melange's own digital parts, `gate`, `inverter`, `dff`, `jkff`, `clock`, `pwm` or `mcu`
  (with `code=`), its pins in the order of the table [above](#the-parts) and its values as `name=value`. A component made
  [from a drawing](components.md#from-a-drawing) has such lines.

#### The language of logic chips

- One statement per line: `name = value` or `if (condition) name = value`. `//` begins a comment.
- Values are expressions with the operators and functions of the behavioural source: `+ - * / ^`, comparisons, `&& || !`, `abs`, `min`,
  `max`, `floor`, `if(c, a, b)` and so on.
- An input's name is its level, 0 or 1; `volts(x)` is its voltage. `rise(x)` and `fall(x)` are 1 in the run that an edge of input x started.
- `bit(n, k)` is bit k of n, `mod(a, b)` the remainder, `time` the simulated time in seconds.
- An output is high when it is set above 0.5.
- Any other name is a variable of your own; it starts at 0 and keeps its value between runs.

Save the file in a [library folder](parts.md#your-own-libraries) and the chip appears in the part search.

## How digital and analog meet

- A net whose pins are all digital, with exactly one output, is followed by events alone: it is always exactly at a
  level and costs the analog solver nothing. A chain of flip-flops counts correctly at any time step.
- Any other output (on a net with resistors, capacitors, analog parts) is a bridge: it drives the node through rout
  along a straight ramp over edge, and the analog time step ends where the ramp starts and where it ends.
- A digital input on an analog net switches where the voltage crosses its threshold, found between time points.
- The operating point solves the analog part, reads the levels and solves again until they agree.

Gates and inverters are written to SPICE netlists as behavioural sources; circuits with flip-flops, clocks or PWM
generators cannot be exported to SPICE.

## The simple microcontroller of older circuits

Before version 0.15 Melange had one made-up microcontroller, the part **MCU** with in1–in4 and out1–out4, programmed in the
[language above](#the-language-of-logic-chips) and run at a fixed rate. It is no longer in the palette, but circuits that have it open and run as before, and
its **Program** box can still be changed. On top of the language it has `vin1`–`vin4`, the voltages at its inputs, and `pwm1`–`pwm4`: setting
one makes that output a PWM output with this duty, 0 to 1.
