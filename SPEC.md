# Melange

A native Windows circuit simulator: draw a circuit, press Run, and watch the voltages on a live oscilloscope while you change values.
C++20, Win32, Direct2D, DirectWrite, standard library. No other libraries, one small .exe.

## Rules for all code
- Read-only: every header whose first line says FIXED CONTRACT or FIXED DESIGN (`src/core/circuit.h`, `analysis.h`, `spice.h`, `schematic.h`, `sparse.h`, `sim_system.h`, `src/app/editor.h`, `engine.h`, `app.h`, `ui.h`), `tests/`, `tools/`, `tasks/`, `CMakeLists.txt`, `check.cmd`, `SPEC.md`.
- Source files are found by name: simulator `src/core/sim_*.cpp`, schematic `src/core/sch_*.cpp`, app `src/app/*.cpp` and `.rc`. Own headers go beside them.
- Every source file stays under 18,000 bytes. Split by topic before a file gets big.
- The core has no Windows headers and no global mutable state: two analyses may run at the same time on different threads.
- No warnings at /W4. Readable code, short functions, a comment where the reason is not obvious. No placeholders, no TODOs, no special cases that only satisfy a test.
- The program never starts processes, uses the network, deletes files or touches the registry.

## Part types
- Every part type is one entry in the table of `partTypes()` (circuit.h): name, title, id prefix, pin names and its parameters (`ParamDef`: name, label, unit, default, rule, choices, display factor, wheel step, when it is shown).
- A part (`Component`) is an id, a type name, its nodes and a map of parameter values; a missing entry means the default. `checkComponent` is the one place that decides whether a part is valid; the editor, the file loader and the simulator all call it.
- The editor's properties panel, the mouse wheel, the file format and validation are all driven by the table, so a new part type needs a table entry, a device class, a symbol and its pin positions, and nothing else.
- A parameter marked `advanced` (a model parameter a person rarely changes: a diode's RS, CJO, TT ...) is carried by files and SPICE decks and checked like any other, but the properties panel does not show it and a newly placed part does not store it.

## Simulator method
- Modified nodal analysis: one unknown per node except "0", one per internal node of a device (a diode's node behind RS), one extra unknown (a branch current) for each V, L and OpAmp. Node voltages first in order of first appearance, then the internal nodes in part order, then branch currents in part order. Internal nodes are not signals and have no name a person sees; a live `update()` that would add or remove one is refused.
- One `Device` class per part type or family (`sim_system.h`), each in its own `sim_dev_*.cpp`, made by `makeDevice`. A device asks for its matrix slots and state values once, in `setup()`, and adds into them by slot in every `load()`. Nothing outside the device files knows the equations of a part.
- Sparse LU (`sparse.h`, `sim_sparse.cpp`): Markowitz pivot order with threshold 1e-3, chosen on the first factorisation and reused until a pivot becomes too small. A refactorisation and a solve allocate nothing.
- Everything a device remembers lives in the System's two state vectors: `now` (the time point being solved) and `prev` (the last accepted one). Charges and fluxes are integrated by `Load::integrate` (backward Euler or trapezoidal); saving and restoring a step is a copy.
- Newton iteration for D, NPN, PNP, NMOS and the op-amp limits. Junction voltages are limited between iterations (the usual pnjlim with the critical voltage), exponentials are capped so nothing overflows.
- The diode is the SPICE one: IS, N, series resistance RS, depletion capacitance CJO VJ M (linear above FC·VJ), transit time TT (diffusion charge TT·I), reverse breakdown BV with the current there matched to IBV as ngspice does, and SPICE's reverse-region current below -3·N·Vt. pnjlim works on the breakdown side too, mirrored about -BV.
- NPN and PNP are SPICE Gummel-Poon (ngspice bjtload.c) without substrate, excess phase or quasi-saturation: NF NR, Early VAF VAR, knee currents IKF IKR, leakage ISE NE ISC NC, RB with RBM and IRB, RE, RC (internal nodes), CJE VJE MJE, CJC VJC MJC, FC, TF with XTF VTF ITF, TR. With every model parameter at its default it is the Ebers-Moll transport model. The SPICE reader reads and drops XTI, EG, XTB, KF and AF (no effect at the one temperature, no noise analysis yet).
- NMOS and PMOS (bulk on the source pin) and NMOS4 and PMOS4 (own bulk pin; not in the palette until the part search) are SPICE level 1 (ngspice mos1load.c): VTO KP (or from U0 and TOX), LAMBDA, GAMMA PHI, RD RS (internal nodes), W L LD, the bulk diodes (IS) with CBD CBS or CJ MJ CJSW MJSW from AD AS PD PS, PB FC, the overlaps CGSO CGDO CGBO and, with TOX, Meyer's gate capacitances integrated as ngspice does. A negative vds swaps the roles of drain and source.
- NJFET and PJFET are SPICE's JFET (ngspice jfetload.c): VTO BETA LAMBDA, the doping tail B, RD RS (internal nodes), the gate junctions (IS N, gmin across each) with CGS CGD PB FC. VTO is the device-polarity pinch-off voltage for both, as in SPICE.
- E G F H are SPICE's linear controlled sources: E (out+ out- in+ in-, gain) and H (out+ out-, r) add a branch current like a V; G (gm) and F (gain) push their current from out+ through the source to out-. F and H name the controlling V in `Component::refs` (TypeInfo::refs says what each reference is); POLY forms are refused. K names two inductors (k in [0, 1]): each inductor's flux gains M i_other, M = k sqrt(L1 L2), in transient, AC and the initial flux. References are resolved by `Device::link` after numbering, a wrong or missing name is a CircuitError; the file stores them as `ref=NAME` tokens in order, renaming a part renames the references to it, and Simulator::update refuses a change to them.
- B is SPICE's behavioural source (output Voltage: a branch current like a V; Current: from + through it to -), its expression in `Component::expr` (sim_expr.h has the grammar: ngspice's operators and B-source functions, v() i() time pi, SPICE number suffixes). The expression is parsed once and evaluated with forward-mode derivatives, so Newton and AC see its exact Jacobian; exp continues straight above e^80 like the junctions. In DC `time` is 0. Names are resolved at link time (a missing node or a part without a branch current is a CircuitError); the file stores `expr=` escaped; an update must keep the expression and the output kind. A non-finite Newton iterate is never taken as converged.
- Temperature: `Circuit::temp` (C, default 27; SPICE `.temp` with one value or `.options temp`) is given to every device as kelvin before read(); the thermal voltage is k/q T with ngspice's constants (25.865 mV at 27 C). read() applies ngspice's *temp.c rules from each model's TNOM (`.options tnom` is the default): diode IS by EG and XTI, BJT IS by EG and XTI and the betas and leakage currents by XTB, MOS1 KP / PHI / built-in voltage / bulk IS, JFET IS by the 1.11 eV gap, VTO + VTOTC dT and BETA 1.01^(BETATCE dT); every junction potential and zero-bias capacitance by SPICE's junction rule. R C L scale by 1 + TC1 dT + TC2 dT^2 from 27 C. B expressions read `temper`. The ngspice references run at the decks' own temperatures (temp_*.cir away from 27 C).
- The junction helpers (safeExp, pnjlim, the SPICE junction current, depletion charge) live in `sim_dev.h` and are shared by every semiconductor.
- A conductance of 1e-12 S from every node to ground, so half-drawn circuits still solve. Operating point: plain Newton first, then gmin stepping, then source stepping.
- Converged when every voltage changes by less than 1e-6 V + 1e-6 relative, and no limiting was active. A step that does not converge is retried as smaller backward Euler substeps before an error is thrown. After convergence the devices are loaded once more at the accepted solution, so their state matches it.
- The live `Simulator` advances by its fixed output step dt per `step()`, through the same controlled internal steps as the transient of `run()` (`sim_control.h`), at most 64 of them per dt: past that the rest of dt is taken whole, whatever its error, so the live display keeps up. Integration is trapezoidal, backward Euler for the first step, the step after `update()`, after a corner of a source, and after a node was seen zigzagging (its change reversed on two steps in a row; trapezoidal does not damp a mode much faster than the step). A step that fails is tried once more with the op-amp flip search; after four failures the rest of the way to the output point (or corner) is taken in backward Euler substeps that may flip the circuit to a far state, as two transistors of an astable change over within one step.
- The transient of `run()` chooses its own steps between the output points (`sim_control.h`, shared with the live Simulator): the local truncation error of every unknown, from divided differences of the last accepted points (trapezoidal h³/12·|x‴|, backward Euler h²/2·|x″|), must stay below 1e-4·|x| + 1e-5 V or 1e-7 A; a step above it is taken again shorter. Steps land exactly on every output point (nothing is interpolated) and on every corner of a square or triangle source, after which, as at t = 0, the history starts again with a short backward Euler step. The largest step is `tmax` (SPICE's fourth `.tran` number), at most `tstep`.
- Gear-2 (`Analysis::gear`, SPICE `.options method=gear`): variable-step BDF2 over the present step and the one before (`Pass::h1`; the System keeps the state two points back in `prev2`), backward Euler where there is no step before; its truncation error is 2/9 h^3 |v'''| and it needs no ringing watch. The live Simulator stays trapezoidal.
- Names are turned into indices once, in the constructor; `step()` and `newton()` allocate nothing and look up no strings.
- A singular matrix gives a CircuitError in plain words naming the node or branch that has no pivot ("node out cannot be solved: ..."), as close as can be told.

## Analyses (`analysis.h`, `sim_analysis*.cpp`)
- `run(circuit, analysis)` does OP, DC sweep (any numeric parameter of any part), AC sweep (any V or I as the source, linear, decade or octave) and a transient with step control (from the operating point, or from the ic values with uic). One result type: `Dataset`, signals named `V(node)` and `I(part)`.
- `run` is synchronous, safe to call from any thread, checks a cancel flag at least every 10 ms and reports progress. A worker thread for the app comes with the analysis window (Phase 3).
- `solveDC`, `Simulator` and `solveAC` keep their behaviour; they are built on the same System.

## SPICE netlists (`spice.h`, `sim_spice*.cpp`)
- `readSpice` reads the subset that the part types can represent (see spice.h) and refuses everything else with a line number, so nothing is ever silently simulated differently from what the netlist says.
- Before the element lines are read, `spiceExpand` (`sim_spice_subckt.cpp`) splices in `.include` files and `.lib file section`s (relative to the deck's folder: `readSpice(text, dir)`, `readSpiceFile`), evaluates `.param` and `{expression}` / `'expression'` values with the B-source parser, and flattens every X line into its `.subckt` lines, renamed as ngspice does (node `x1.n`, part `r.x1.r1`, the definition's own model `x1.m`, nested `x1.x2.n`). A definition sees the global parameters and its own (`params:` defaults, the X line's values, its `.param` lines), not its caller's. E G F H with `POLY(n)` or `VALUE={expr}` become B sources (POLY as its polynomial in SPICE's coefficient order). A problem inside an included file is reported at the line that brought it in.

## Checking against ngspice (`tests/reference`)
- Each `NAME.cir` is a deck in that subset with one analysis and a tolerance; `NAME.csv` is ngspice's result, made by `tools/make_reference.py` with the temperature set so that its thermal voltage equals Melange's 25.852 mV. `tests/test_reference.cpp` runs every deck and compares point by point.
- A new model or analysis is finished only when a reference deck for it passes.

## The app (src/app)
One window, dark theme, crisp at any DPI (per-monitor v2 manifest), standard Windows behaviour. Layout: toolbar on top, part palette on the left (about 150 px), drawing in the middle,
properties on the right (about 240 px), oscilloscope along the bottom (about 35 % of the height, splitter to resize), status bar line.

**Structure**
- `editor.h/.cpp`: the document and editing state, no Windows headers: schematic, selection, undo and redo (whole-schematic snapshots, 200 levels), hit testing, place, move, rotate, delete, duplicate, wire drawing, new ids, dirty flag.
- `engine.h/.cpp`: runs the `Simulator` on the UI thread in slices of at most 8 ms per frame, keeps one ring buffer per probe, reports errors as text. Simulated time advances so that the scope sweeps a screen in about 2 s at most.
- `render*.cpp`: ALL drawing, through `ID2D1RenderTarget`, from the same state for screen and screenshots. No drawing anywhere else, no child controls except an edit box for typing a value.
- `symbols.cpp`: the part symbols (IEC/ANSI textbook shapes: zigzag resistor, two-plate capacitor, coil, sources with their waveform, diode, transistors with arrows, triangle op-amp, switch, ground, probe flag in its trace colour).
- `window*.cpp`: the window, input, menus, file dialogs, timer. `main.cpp`: wWinMain, command line.

**Drawing area**: dot grid, wheel zooms at the cursor, middle-drag or space-drag pans, F fits the circuit. Snap to the grid. Wires are drawn click to click with one corner, joints get a dot, crossings do not.
Every part shows its id and value beside it, never on top of the symbol or a wire when there is room elsewhere. Selected parts are highlighted, the pin under the cursor lights up.
While running, wires are coloured by voltage (green positive, grey zero, red negative) and moving dots show the current through two-terminal parts; hovering a wire or a part shows its voltage or current in the status bar.

**Editing**: click a palette entry or press its key (R, C, L, V, I, D, N npn, P pnp, M nmos, O op-amp, S switch, G ground, T probe, W wire), then click to place; Escape stops; Ctrl+R or the right button rotates before and after placing.
Del, Ctrl+Z, Ctrl+Y, Ctrl+C/V/D, Ctrl+A, box selection, drag moves the selection and wires attached to a moved pin follow it. Double-click a switch toggles it, also while running.

**Properties**: the fields of the selected part as label and value ("Resistance 4.7k"), taken from its type's ParamDefs, click to type ("4k7" works), the wheel steps a value by its ParamDef rule (E12, 10 %, a fixed step, the next option). A change goes to the running simulation at once through `Simulator::update` without a restart.

**Oscilloscope**: 10 x 8 divisions, one trace per probe in its own colour, trigger on the first probe's rising edge, volts per division per trace (auto by default), time base from the toolbar or the wheel,
readout of min, max, peak-to-peak, mean and frequency per trace, pause with the space key, cursor readout under the mouse.
A second tab shows the Bode plot (`solveAC` from the first V or I source that is not DC, 10 Hz to 1 MHz, 200 points): gain in dB and phase per probe.

**Files**: File menu and Ctrl+N/O/S/Shift+S, extension `.ohm` (format "Melange 2"; "Melange 1" and "OhmBench 1" files still open), asks before losing changes, an Examples menu with all `examples()`, the title bar shows name and a dot when changed. Starts with the "ce-amp" example running.

**Errors**: a CircuitError stops the run and is shown in the status bar in red; the program never crashes because of a circuit.

**Command line**: `Melange.exe --screenshot out.png [--example key | --file circuit.ohm] [--run seconds] [--size 1600x1000] [--tab scope|bode] [--select id] [--scale 1.5]` renders one frame offscreen (WIC bitmap render target, software),
after simulating that many seconds of circuit time, writes the PNG and exits 0, without ever showing a window. Any error: message on stderr, exit 1. `Melange.exe file.ohm` opens a file. `Melange.exe --smoke out.png` tests the real window without showing it (see tasks/4-window.md).
