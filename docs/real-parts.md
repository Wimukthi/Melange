# Real parts

[Documentation](README.md) › Real parts

An ideal capacitor is only a capacitance, and an ideal source holds its voltage whatever you draw from it. Real ones
don't: a capacitor has series resistance (ESR) and inductance (ESL) and leaks a little, an inductor's winding has
resistance, and a function generator has 50 Ω inside. **Real mode** builds your circuit from parts like that, so the
simulation is closer to what the circuit does on the bench.

## Switching it on

Press **Ideal** in the toolbar; it becomes **Real**, and the circuit restarts with real parts. The same switch is in
**Simulate › Real parts** and, as **Parts**, in the settings of every analysis and of the live screen. It is saved with the circuit and undone like any other change.

The *RLC ringing* example, ideal and real. The 10 mH ferrite inductor's winding resistance, about 30 Ω, damps the
ringing far sooner:

| Ideal | Real |
|---|---|
| ![Ideal parts: the ringing lasts](images/real-off.png) | ![Real parts: the winding resistance damps it](images/real-on.png) |

## Each part's kind

In Real mode, every resistor, capacitor, inductor and source has a **Real part** field in its properties. It starts on
**Auto**, which picks a sensible kind for the part's value, and a click steps through the others:

| Part | Kinds that come with Melange | Auto picks |
|---|---|---|
| Resistor | Thick film SMD 0805, Metal film 1/4 W, Carbon film 1/4 W, Wirewound 5 W, Ideal | thick film |
| Capacitor | Ceramic X7R, Aluminium electrolytic, Ceramic C0G, Film (polyester), Tantalum, Ideal | X7R up to 10 µF, electrolytic above |
| Inductor | Ferrite power inductor, Iron powder toroid, Air core, Ideal | ferrite |
| Voltage source | Bench supply, Function generator, 9 V battery, AA cell, USB port, Ideal | bench supply for DC, function generator for a signal |
| Current source | Current source, Ideal | current source |

Choose **Ideal** for a part that should stay ideal while the rest are real.

## What each kind adds

| Part | Added | Drawn as |
|---|---|---|
| Resistor | `esl` series inductance, `cpar` parallel capacitance | R, then L in series; C across both |
| Capacitor | `esr` series resistance, `esl` series inductance, `leak` leakage | L, R and C in series; the leakage across C |
| Inductor | `dcr` winding resistance, `cpar` winding capacitance, `rpar` core loss | L and R in series; core loss across L, capacitance across both |
| Voltage source | `rint` internal resistance | R in series with the source |
| Current source | `rpar` output resistance | R across the source |

These parts exist only in the simulation: the drawing stays as you drew it. A part's current, its readings and changes
to its value work as before. A change of value also moves the numbers that depend on it, such as an electrolytic's ESR
with its capacitance. An exported SPICE netlist of a circuit in Real mode contains the added parts, named after their
part (`C1#esr`).

## Self-heating

Real parts warm up with the power they take, and warm parts change. Each kind has a thermal resistance (`rth`, degrees
per watt from the part to the air) and a thermal time constant (`tau`); a part settles at `rth` times its power above
the circuit's temperature, and its temperature shows under it once it is 5 degrees above the air.

![Two transistors: Q1 with a fixed base voltage runs away to 149 degrees C, Q2 with an emitter resistor holds at 68](images/real-heat.png)

- A **resistor** drifts by its temperature coefficient (`tc`): carbon film -500 ppm per degree, metal film 50.
- A **diode's or transistor's junction** follows its SPICE model at its own temperature: the forward and base-emitter
  voltage fall by 1 to 2 mV per degree, the current gain and the leakage rise. That is how a transistor without an
  emitter resistor runs away: warmer, more current, warmer still.
- Above its maximum temperature (`tmax`: 150 degrees C for a junction, 155 for most resistors) a part **burns out**,
  whatever its power rating says.
- Real parts take seconds to warm, which the live view (a screen every 2 seconds) would hardly show at a fast time base.
  Melange lets them warm within about two screens at any time base: the temperature they settle at is the real one, only
  the way there is faster.
- The [real builds](#real-builds-on-the-scope) share the real parts' temperatures.

The example **Thermal runaway** shows it.

## Noise

Real parts are noisy, and in Real mode the live simulation is too: every resistor has its thermal noise (4kT/R, at its
own temperature, so a hot resistor is noisier), every diode and transistor junction its shot noise (2qI), MOSFET
channels their thermal noise: the same sources, with the same formulas, as the [noise analysis](analyses.md). At every
time step each source becomes a random current of the right size.

![A 20 uV sine through 100 kOhm into a gain of 1001: the resistor's own noise half buries it](images/real-noise.png)

- The noise is white up to half the step rate, 1 / (2 x the time step): a smaller step lets more of it through, as a
  wider bandwidth does on the bench. Flicker (1/f) noise is left out of the live view.
- It is tiny in most circuits, as it is on the bench: a 1 kOhm resistor makes about 1 uV over 50 kHz. It shows where it
  matters: in high-gain amplifiers, with high source resistances, on a scope set to microvolts.
- It repeats: the same circuit gives the same noise after every Restart. Each tolerance ghost has its own.
- Ideal mode has no noise.

The example **Noise floor** shows it. Tested against kT/C (an RC's noise voltage, whatever R is) and a diode's shot
noise.

## Nonlinear parts

Some real parts are not the same at every voltage or current:

| Part | What changes | The kind's number |
|---|---|---|
| Ceramic capacitor (X7R) | loses capacitance with DC bias: about half is left at `vh`, never less than a tenth. Big values in small packages lose most (a 1 uF: half at 15 V) | `vh` |
| Ferrite inductor | saturates: 30 % less inductance at `isat`, then it collapses towards its core-less 2 %, and the current shoots up | `isat` |
| Bench supply, USB port | limits its current: beyond `limit` its voltage falls, as a supply in constant-current mode | `limit` |

![The same 100 uH twice: the ferrite one saturates past 1 A and its current shoots up; the air-core one follows its exponential](images/real-saturation.png)

They are real nonlinear parts in the simulation: the capacitor's charge and the inductor's flux follow their curves
(`q = C (0.1 v + 0.9 vh atan(v / vh))`, `flux = L (0.98 k tanh(i / k) + 0.02 i)` with `k = isat / 0.633`), so charge and
energy add up, and the AC analyses use the capacitance or inductance at the operating point. A part's own `vh`,
`isat` or `ilim` (Current limit, in a source's advanced properties) works in Ideal mode too.

The example **Inductor saturation** shows it.

## Real builds on the scope

No two real resistors or capacitors are the same: a 1 % resistor is somewhere within 1 % of its value, an electrolytic
within 20 %. With **Real builds** on (the button above the scope in Real mode, or **Repeat it** in the screen's settings: click the empty screen), Melange
runs eight more builds of the circuit beside the real one, each with every resistor, capacitor and inductor somewhere
within its kind's tolerance (`tol`), and draws their traces faintly behind the real trace. The band they make is the
spread a batch of real boards would have: a filter's corner, an oscillator's frequency, a timer's delay.

![An RC circuit with an electrolytic capacitor: eight faint traces around the real one show its 20 % spread](images/real-ghosts.png)

- The values are spread evenly over the tolerance, and the spreads are the same at every Restart, so a picture repeats.
- Changing a part's value moves every build with it; each keeps its own offset from the value.
- The faint traces follow the trigger and memory of the real trace, also on a stopped scope.
- Each build is a whole simulation, so the circuit runs slower with them on. They run on your processor's other cores,
  beside the real one, so on a multi-core PC they cost far less than eight times the time.
- A part whose kind has no `tol` (the Ideal kinds) doesn't spread. The setting is saved with the circuit.

The example **Tolerance spread** shows it.

## Ratings and magic smoke

Every real part has its ratings, and Real mode watches them while the circuit runs:

| Part | Watched | Over the rating | Burns out |
|---|---|---|---|
| Resistor | average power against `power` | glows | at twice it |
| Capacitor | peak voltage against `volts` | glows | at 1.5 times it |
| Diode, LED, zener | average current against `amps`, average power against `power` | glows | at twice it |
| Transistor, MOSFET | average collector (drain) current against `amps`, average power against `power` | glows | at twice it |
| Inductor | peak current against `isat` | glows: it saturates | never |
| Voltage source | average current against `amps` | glows: it cannot deliver that | never |

![An LED with too small a resistor has burnt out and smokes; a resistor above its rating glows](images/real-smoke.png)

The averages and peaks are over about half a screen, so a short spike doesn't count but a steady overload does. A part
above its rating glows amber, then red and faster as it nears its burning point, and the Messages tab says what it
takes and what it is rated: `R2 is over its rating: 368 mW where it is rated 250 mW (power)`. A part at its burning point
for a whole screen **burns out**: it turns dark, smokes and opens, as a real burnt part does, so the rest of the circuit
carries on without it. **Restart** puts all new parts in, or choose **Replace the burnt part** in its menu (after
changing what burnt it).

Diodes and transistors keep their library model; their ratings come from kinds that list the models they fit (`models =
LED-RED*, LED-GREEN*`): a red LED takes 30 mA, a 1N4007 1 A, a 2N3904 200 mA and 625 mW, a TIP31 on a heatsink 6 A and
40 W. One whose model no kind lists takes its type's small-signal kind. So that a burnt one can open, they get 1 mOhm of
lead resistance where their model has none.

The example **Magic smoke** shows all of it.

## The kinds are a file

The kinds are in `lib\Real parts.ini` beside the program, a text file you can read:

```ini
[C: Aluminium electrolytic]
note = General-purpose aluminium electrolytic, 25 V, 20 %: high ESR in small sizes, leaks a little
default = yes
esr = 0.3 * pwr(100u / value, 0.75)
esl = 15n
leak = 100 / value
volts = 25
tol = 0.2
```

- A section `[TYPE: NAME]` is one kind, for R, C, L, V or I, or ratings alone for D, NPN, PNP, NMOS or PMOS (`amps`,
  `power`, and `models`: the library models it fits, `*` for any letters).
- Nonlinear: `vh` for capacitors, `isat` for inductors (also their warning), `limit` for voltage sources.
- Self-heating: `rth` (degrees per watt), `tau` (seconds) and `tmax` (degrees C) for resistors, diodes and transistors;
  `tc` (per degree, may be negative) for resistors.
- Every number is an **expression of `value`**, the part's own value (a source's DC voltage or amplitude), written as in
  a behavioural source: SPICE suffixes, `+ - * / ^`, `sqrt`, `pwr`, `min`, `max`, `if`.
- `default` makes it a kind that Auto picks: `yes`, or an expression of `value` that is not 0 where it fits (the first
  that fits wins). A voltage source's kind says `dc` or `signal`.
- 0, or a number left out, adds nothing.

To add your own, put a `.ini` file of the same kind in `Documents\Melange\Libraries`, or in a folder listed in
**Settings › Editing › Library folders**. A kind with the same type and name replaces the one that comes with Melange.

A circuit in Real mode keeps a copy of the kinds it uses in its file (`realkind` lines), so it simulates the same on a
computer with other kinds.
