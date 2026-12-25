# How the engine works

[Documentation](README.md) › How the engine works

Melange's simulator is written from scratch in standard C++20, with no libraries. It uses the same methods as SPICE,
and every model and analysis is compared point by point with **ngspice 47** before it counts as done.

## The method

**Modified nodal analysis.** One unknown per node (except ground, `0`), one per internal node of a device (a diode's
node behind its series resistance), and one branch current for each voltage source, inductor and op-amp.

**Sparse LU.** The matrix is factorised with Markowitz pivoting (threshold 1e-3). The pivot order is chosen once and
reused until a pivot becomes too small; refactorising and solving allocate no memory.

**Devices.** Each part type is one device class that asks for its matrix slots once and adds into them on every
iteration. Nothing outside a device knows its equations.

**Newton iteration** solves the nonlinear parts. Junction voltages are limited between iterations (SPICE's pnjlim),
exponentials are capped so nothing overflows, and a solution counts as converged when every voltage changes by less
than 1 µV + 1e-6 relative and no limiting was active.

**Getting a hard circuit to start.** The operating point tries plain Newton, then gmin stepping, then source stepping,
then a bisecting search for circuits whose behavioural corners make Newton bounce. Every node has 1 pS to ground, so
half-drawn circuits still solve.

**Time steps.** The transient chooses its own steps from an estimate of the local truncation error (trapezoidal
h³/12·|x‴|, backward Euler h²/2·|x″|), kept below 1e-4·|x| + 10 µV or 100 nA. Steps land exactly on every output point
and every corner of a source, and where such a corner arrives at the other end of a line, after which the integration restarts with a short backward-Euler step. A node that
starts to zigzag gets backward-Euler steps until it settles. Gear-2 (variable-step BDF2) is an option.

**Live mode.** The live simulator advances by the circuit's fixed output step per call, but through the same
error-controlled internal steps (at most 64 per output step, so the display keeps up). It runs on a
thread of its own, the scope's real builds on others, and analyses on a pool of worker threads, so the window never waits.

## Models

| Device | Model |
|---|---|
| Diode | SPICE: IS, N, RS, depletion capacitance CJO VJ M FC, transit time TT, breakdown BV IBV |
| BJT | SPICE Gummel-Poon (ngspice's bjtload): NF NR, VAF VAR, IKF IKR, ISE NE ISC NC, RB RBM IRB, RE RC, CJE VJE MJE, CJC VJC MJC, FC, TF XTF VTF ITF, TR |
| MOSFET | SPICE level 1 (mos1load): VTO KP or U0 TOX, LAMBDA, GAMMA PHI, RD RS, W L LD, bulk diodes and capacitances, overlaps, Meyer gate capacitances |
| Power MOSFET | SPICE VDMOS (vdmosload): subthreshold turn-on, THETA, MTRIODE, RD RG RS RB, RDS, CGS, CGD between CGDMAX and CGDMIN, body diode, quasi-saturation |
| JFET | SPICE JFET (jfetload): VTO BETA LAMBDA, B, RD RS, gate junctions with CGS CGD PB FC |
| E G F H K | SPICE's linear controlled sources and coupled inductors |
| B | SPICE's behavioural source, with exact derivatives (forward-mode) for Newton and AC |
| T | a delay line with the waves of both ends kept in a history. Lossless: exact. Resistance: a quarter at each end and half in the middle in transients, spread along the line in AC |
| Laplace | a ratio of polynomials in *s* as a chain of integrators, scaled by its poles, with a delay; exact in AC |
| Digital | event-driven gates, flip-flops, clock, PWM and logic blocks, with analog bridges; microcontrollers that run compiled C, each step at its cost in clock cycles |

**Temperature.** One circuit temperature (27 °C by default); each model's parameters are adjusted from its TNOM by
ngspice's rules (IS by EG and XTI, betas by XTB, KP, PHI, junction potentials and capacitances; R, C and L by TC1 and
TC2).

## Analyses

Operating point, DC sweep (any numeric parameter), AC sweep (linear, decade, octave, with input and output
impedances), transient, noise (thermal, shot, channel and flicker, with per-part contributions and band totals),
transfer function and sensitivity (DC and AC) are in the window under **+ Analysis**, and each can be repeated for several values of a part or for many real builds
([Analyses](analyses.md)). A spectrum (FFT) works on a transient run and on the live scope.

The engine itself goes further than the window:

- **Stepping** over up to three axes at once (a part parameter, the temperature or a `.param`), runs spread over all cores; the window
  steps one
- **Monte Carlo** (uniform or Gaussian tolerances; results that do not depend on the number of threads) and
  **worst case** (every corner for up to 10 parameters, else the corners the sensitivities choose)
- **Measurements**: ngspice's `.meas` (FIND/WHEN, TRIG/TARG, MAX MIN PP AVG RMS INTEG, DERIV, PARAM)
- **Fourier** (ngspice's `.four`) and a windowed **FFT** with THD, SINAD, SNR, ENOB and SFDR

## Checked against ngspice

`tests/reference` holds SPICE decks, each with one analysis and a tolerance, and ngspice's results for them
(made by `tools/make_reference.py`, with ngspice's temperature set so its thermal voltage equals Melange's). A test runs
every deck in Melange and compares the results point by point.

There are reference decks for every device model, every source waveform, temperature, noise, transfer function,
sensitivity, measurements, Fourier, and exported example circuits. A new model or analysis is not finished until its
reference deck passes.

Where ngspice itself is wrong or does not compute something (some model-parameter and AC sensitivities, VDMOS flicker
noise), Melange is checked against exact formulas instead, and the difference is written down in [SPEC.md](../SPEC.md).

## Never silently different

- The SPICE reader refuses what it cannot represent, with a line number, instead of simulating something else.
- A circuit that cannot be solved stops with a message in plain words naming the node or branch, never a crash.
- Every example must simulate live smoothly and round-trip through a SPICE netlist with the same results.
