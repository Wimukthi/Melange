# Real parts

[Documentation](README.md) › Real parts

An ideal capacitor is only a capacitance, and an ideal source holds its voltage whatever you draw from it. Real ones
don't: a capacitor has series resistance (ESR) and inductance (ESL) and leaks a little, an inductor's winding has
resistance, and a function generator has 50 Ω inside. **Real mode** builds your circuit from parts like that, so the
simulation is closer to what the circuit does on the bench.

## Switching it on

Press **Ideal** in the toolbar; it becomes **Real**, and the circuit restarts with real parts. The same switch is in
**Simulate › Ideal or real parts**. It is saved with the circuit and undone like any other change.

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

The kinds also carry ratings (`power`, `volts`, `isat`, `amps`) and a tolerance (`tol`). Real mode doesn't use these
yet; they are there for the next steps: warnings when a part is overloaded, and the spread a real build would have.

## The kinds are a file

The kinds are in `lib\Real parts.ini` beside the program, a text file you can read and change:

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

- A section `[TYPE: NAME]` is one kind, for R, C, L, V or I.
- Every number is an **expression of `value`**, the part's own value (a source's DC voltage or amplitude), written as in
  a behavioural source: SPICE suffixes, `+ - * / ^`, `sqrt`, `pwr`, `min`, `max`, `if`.
- `default` makes it a kind that Auto picks: `yes`, or an expression of `value` that is not 0 where it fits (the first
  that fits wins). A voltage source's kind says `dc` or `signal`.
- 0, or a number left out, adds nothing.

To add your own, put a `.ini` file of the same kind in `Documents\Melange\Libraries`, or in a folder listed in
**Settings › Editing › Library folders**. A kind with the same type and name replaces the one that comes with Melange.

A circuit in Real mode keeps a copy of the kinds it uses in its file (`realkind` lines), so it simulates the same on a
computer with other kinds.
