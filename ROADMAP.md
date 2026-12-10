# Melange roadmap

Written 2026-12-09 at the start of the "professional simulator" work, saved here 2026-12-10. Live mode (edit a value
while it runs and the scope responds) stays the signature feature; the professional engine is built underneath it.

## Phase 0: Foundations (done 2026-12-10)
Part types with parameter tables instead of a fixed `Kind`; sparse LU; one `Device` class per part type; `run()` for OP,
DC sweep, AC and transient; SPICE subset reader; file format 2; ngspice reference decks (`tests/reference`,
`tools/make_reference.py`, ngspice 47). Step control with truncation-error estimate and breakpoints for the transient
of `run()`. The worker-thread job runner moved to Phase 3.

## Phase 1: Accuracy (results you can trust) (done 2026-12-10)
In this order; each step adds ngspice reference decks for what it adds.
1. *(done 2026-12-10)* **Diode, full SPICE model:** series resistance RS (internal nodes in the System), junction capacitance CJO VJ M FC,
   transit time TT, breakdown BV IBV (zeners).
2. *(done 2026-12-10)* **BJT, Gummel-Poon:** VAF VAR (Early), IKF IKR, ISE NE ISC NC, RB RC RE, CJE VJE MJE CJC VJC MJC, TF TR.
3. *(done 2026-12-10)* **MOS level 1, full:** LAMBDA, GAMMA PHI (body effect), RD RS, CBD CBS CGSO CGDO CGBO, W L; **PMOS**.
4. *(done 2026-12-10)* **JFET** (SPICE NJF/PJF).
5. *(done 2026-12-10)* **Controlled sources** E, F, G, H and **coupled inductors** K (transformers).
6. *(done 2026-12-10)* **Behavioural B sources** with an expression parser.
7. *(done 2026-12-10)* **Temperature:** one circuit temperature, TNOM, the models' temperature coefficients (XTI EG for junctions, TC1 TC2
   for resistors).  The SPICE reader now reads and drops XTI, EG, XTB (and KF, AF for noise): they must be stored
   from here on.
8. *(done 2026-12-10)* **Live Simulator step control:** `step()` keeps its fixed output step but takes the same controlled internal steps
   as `run()`. This changes what the live scope draws, so the app's reference pictures are renewed and looked at.
9. *(done 2026-12-10)* **Gear-2** integration as an option (SPICE `method=gear`).

Model parameters that a person rarely changes (RS, CJO, TT ...) are marked `advanced` in the part table: files and
SPICE decks carry them, the property panel does not show them yet (part-specific dialogs are Phase 4).

## Phase 2: SPICE interoperability
`.model` and `.subckt` import, SPICE netlist import and export; a part library with symbol and model binding (1N4148,
2N3904, BC547, TL072, NE5532, LM358 ...) and user libraries; subcircuit symbols in the schematic. In this order:

1. *(done 2026-12-10)* **Reader: subcircuits and parameters.** `.subckt` / `.ends` / `X` lines flattened (nested, with `params:` and
   defaults), `.param` and `{expression}` values (the B-source parser on constants), `.include` and `.lib` sections
   from files, POLY forms of E F G H as B sources (vendor op-amp macromodels use them).
2. *(done 2026-12-10)* **Subcircuits in the circuit model:** an X part names a subcircuit definition that the Circuit carries; the System
   flattens it, so the live simulator and the schematic can use one. A box symbol with the definition's pins.
3. *(done 2026-12-10)* **Part library:** built-in models and subcircuits (1N4148, 1N4007, 1N5819, BZX55C5V1, 2N3904, 2N3906, BC547,
   BC557, 2N7000, BS250, J310, TL072, NE5532, LM358 ...), a part bound to a model by name, user libraries read from
   .lib files; the properties panel picks the model.
4. *(done 2026-12-10)* **Netlist export:** a schematic or a Circuit written as a SPICE deck that ngspice runs and that reads back the same.
   File > Export SPICE netlist; every example round-trips, five exported examples are ngspice references (the buck
   converter's ideal-switch edges stop ngspice's step, so it is not one).

## Phase 3: Analyses
Worker-thread job runner with progress and cancel; parameter stepping, temperature sweep, Monte Carlo and worst case;
noise; transfer function and impedance; FFT with THD and SINAD; Fourier; sensitivity; pole-zero later.

Steps, in order (each tested, committed and pushed on its own; results checked against ngspice where ngspice has the
analysis):
1. *(done 2026-12-10)* **Job runner:** a pool of worker threads (`jobs.h`) running analyses with progress, cancel and the error carried
   back; a job that a newer one replaces is cancelled.  The app's Bode plot moves onto it, so a change of the circuit
   never waits for the AC sweep on the GUI thread.
2. *(done 2026-12-10)* **Measurements:** `.meas` of the transient, AC and DC results (FIND/WHEN, MAX MIN AVG RMS PP INTEG, TRIG/TARG
   delays, DERIV), read from SPICE decks and checked against ngspice's own `.meas` output (meas_tran, meas_ac, meas_dc).
3. *(done 2026-12-10)* **Stepping:** any analysis repeated over a part parameter (list, linear, decade, octave) or the temperature, nested
   up to three deep, the runs spread over the job runner; `.step` (LTspice syntax) and `.temp` lists read from decks.  Each
   run's measurements give a table.
4. *(done 2026-12-10)* **Monte Carlo and worst case:** tolerances per part parameter (uniform or Gaussian, a default per part type), N runs
   from a seed whose results do not depend on the number of threads; worst case at the tolerance ends, every corner
   when there are few, else the corners the sensitivities choose.  Statistics of the measurements.
5. *(done 2026-12-10)* **Noise:** `.noise` of resistors (thermal), junctions (shot and flicker) and the transistors' channels, the output
   noise density and the input-referred one, and the total over the band; ngspice references.
6. *(done 2026-12-10)* **Transfer function and impedance:** `.tf` (DC gain, input and output resistance) and the AC impedance seen at a
   port; ngspice references.
7. *(done 2026-12-10)* **FFT and Fourier:** the spectrum of a transient signal (window, resampling onto an even grid), THD, SINAD, SNR and
   ENOB; `.four` with its harmonic table, checked against ngspice's.
8. *(done 2026-12-10)* **Sensitivity:** `.sens` DC and AC sensitivity of an output to every parameter; ngspice references.

## Phase 4: Professional UI
Waveform viewer (zoom, pan, cursors, probes, trace math, panes, CSV export); PULSE, PWL and file sources; net labels,
hierarchical sheets, buses, annotation, part-specific parameter dialogs, SVG/PDF export and printing, part search;
a message panel with click-to-locate.

## Phase 5: Mixed-signal (optional)
Event-driven digital gates and flip-flops with analog/digital bridges; a simple MCU/PWM block.
