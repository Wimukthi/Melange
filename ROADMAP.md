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
a message panel with click-to-locate.  In order, each step tested and committed on its own:

1. *(done 2026-12-10)* **Sources:** SPICE's PULSE (V1 V2 TD TR TF PW PER), PWL (points, repeating, read from a file) and SIN with delay
   and damping, in `Wave`, the live simulator and run(), with breakpoints on every corner; the reader and writer take
   any such line; symbols and properties for them; ngspice references.
2. *(done 2026-12-10)* **Analyses from the schematic:** the schematic keeps a list of analyses (OP, transient, AC, DC sweep, noise, .tf)
   with their settings in the .ohm file; a Simulate menu runs one on the job pool with progress and cancel, never
   blocking the window; the results go to a new Results tab.
3. *(done 2026-12-11)* **Waveform viewer:** the Results tab plots any result: traces chosen from its signals, wheel and box zoom, pan,
   fit, linear or log axes (AC: dB and phase), several panes stacked on one x axis, two cursors with their
   difference, and CSV export of what is shown.
4. *(done 2026-12-11)* **Probing and trace math:** clicking a net or a part while results exist adds its voltage or current, a
   differential probe between two nets, and traces that are expressions of other traces.
5. *(done 2026-12-11)* **Net labels and annotation:** a label part that joins every net with the same name, text notes on the sheet,
   and renumbering of part ids.
6. *(done 2026-12-11)* **Message panel:** the errors and warnings of runs, the reader and the checks in one list; a message that names a
   part selects it and brings it into view.
7. *(done 2026-12-11)* **Part search and part dialogs:** a search over the part types and the library's models that places what is
   chosen; a source editor with a preview of its waveform; a model picker for semiconductors.
8. *(done 2026-12-11)* **Hierarchical sheets and buses:** a sheet as a block with pins that is itself a schematic; buses of named nets.
9. *(done 2026-12-11)* **Export and printing:** the schematic and the plots as SVG and PDF, and printing through the Windows dialog.
10. *(done 2026-12-11)* **Context menus:** a right click on a part, a wire, the empty sheet, a trace or a pane offers what can be done
    there (rotate, delete, properties, probe, add to a pane, remove a trace ...), the shortcuts shown beside them.
11. *(done 2026-12-11)* **Dark menu bar:** the menu bar and its menus drawn in the window's dark theme instead of the white Windows
    standard, keyboard access (Alt, letters, arrows) kept.
12. *(done 2026-12-11)* **Detachable panels:** the scope/results panel and the properties panel can be undocked into their own windows
    (a second monitor) and docked back; the layout is remembered between runs.
13. *(done 2026-12-11)* **Settings, colour schemes, About:** a settings dialog, seventeen schemes as files with every colour changeable, all kept in
    Melange.ini beside the program.
14. *(done 2026-12-11)* **Updates and installer:** looks for GitHub releases, downloads, checks and installs; an Inno Setup installer.
15. *(done 2026-12-11)* **Part library in files:** some 700 common parts (more than 750 by 0.12.0) in `lib/`, none compiled in; the examples likewise.

## Phase 5: Mixed-signal and other programs
1. *(done 2026-12-11)* **Digital engine:** gates (AND NAND OR NOR XOR XNOR), inverter/buffer with hysteresis, D and JK
   flip-flops; events with inertial delay, analog/digital bridges that end analog steps where they change.
2. *(done 2026-12-11)* **KiCad schematic import** (`.kicad_sch`): the parts Melange knows, with their values and wires; what it does not know is listed.
3. *(done 2026-12-19)* **Clock, PWM and microcontroller:** a digital clock, a PWM generator whose duty follows its input voltage,
   and an MCU with four inputs and four outputs that runs a small typed program at every tick (outputs, PWM outputs, variables).
4. *(done 2026-12-19)* **Counters, registers, multiplexers, ADC/DAC as library parts:** 19 chips in `lib/` files, the digital
   ones logic blocks whose programs are in the files (`.code`), run on events; DACs and the CD4051 behavioural.
5. *(done 2026-12-11)* **Easy to use:** visible text boxes with examples and explanations, tips on every button, hints for the tools,
   a first-circuit guide on an empty sheet.
6. *(done 2026-12-11)* **Power MOSFETs:** SPICE's VDMOS model, checked against ngspice; the library's MOSFETs are such models.
7. *(done 2026-12-11)* **Convergence of real boards:** regulators and unpowered parts start from 0 V; a bisecting Newton as the last resort.
8. *(done 2026-12-11)* **LTspice drawings and SPICE netlists**: Open reads `.asc` with the symbols, models and subcircuits it uses, and lays
   out and wires a `.cir` by itself. Not readable: chips whose models are encrypted. (T lines and Laplace sources came on 2026-12-21.)

## Since then
What was built after Phase 5, with the version that first had it.

1. *(done 2026-12-20, 0.9.0)* **A bench-style scope:** channels, trigger, 20 screens of memory, current probes, 24 measurements,
   cursors, math, FFT, XY, afterglow and reference traces.
2. *(done 2026-12-20, 0.9.0)* **Real mode:** parts with their losses, ratings and burning out, self-heating, noise, nonlinear parts,
   and eight real builds beside the circuit.
3. *(done 2026-12-20, 0.9.0)* **Speed:** faster expressions and matrix solving, the live run on its own thread, real builds on others.
4. *(done 2026-12-21, 0.9.0)* **Docking panels:** any panel on any side or in a window of its own, tabs side by side.
5. *(done 2026-12-21, 0.10.0)* **Sweeps and Monte Carlo in the window:** any analysis over values, temperatures or real builds,
   with bands, statistics, histograms and worst case.
6. *(done 2026-12-21, 0.11.0)* **Transmission lines and Laplace transfer functions**, also from SPICE and LTspice files.
7. *(done 2026-12-22, 0.11.0)* **One frame for scope and analyses:** the same controls for both, settings of whatever is clicked in the
   right panel, one table of values, layouts for one and two monitors.
8. *(done 2026-12-22, 0.11.0)* **Component editor:** a part from its datasheet's figures, a SPICE model, a drawing, a logic chip's
   function table, or an AI that reads the datasheet.
9. *(done 2026-12-22, 0.11.0)* **KiCad import by general rules**, with the names in a file anyone can extend.
10. *(done 2026-12-23, 0.12.0)* **Switching supplies:** buck, boost and isolated building blocks, common chips and PWM controllers,
    and KiCad import of converters by their description.
11. *(done 2026-12-25, 0.13.0)* **The AI menu:** ask about the circuit, fix a problem, reach a goal, draw a circuit from words, and write
    formulas, programs, expressions and waveforms; every proposal is tried by the simulator before it is taken.
12. *(done 2026-12-25, 0.13.0)* **The drawing assistant:** marks with tried fixes, explanations of each part in its circuit, suggestions at a pulled
    wire, live hints while a value is typed and ready-made blocks in the part search, all from rules in text files and without an AI;
    on a click an AI explains more, or drafts a new rule that Melange tries on every example first.
13. *(done 2026-12-26, 0.14.0)* **More examples, and a browser for them:** 75 circuits from LEDs to radio, held to textbook values by tests; LEDs that
    shine with their current; the examples browser (Ctrl+E) with areas, drawings and a search.
14. *(done 2026-12-26, 0.15.0)* **Real microcontrollers in C:** a C compiler of its own, 31 chips and boards as text files, a program
    editor with completions, explanations, marks and a serial monitor, and fourteen examples.
15. *(done 2026-12-26, 0.16.0)* **Windows and a parts explorer:** every dialog is a window of its own that can be moved, resized and left open; the parts
    explorer (Ctrl+L) shows the whole library by the groups of its files, with a search by figures.
16. *(done 2026-12-26, for the next version)* **Arduino sketches, a stereo FM radio, and the speed:** `.ino` files open, upload and run, with the libraries
    Servo, EEPROM, SoftwareSerial, LiquidCrystal and Stepper; an FM stereo receiver from 31 real transistors as an example, tested for
    the separation of left and right; the live simulation runs in slow motion, in real time or as fast as the computer can.
