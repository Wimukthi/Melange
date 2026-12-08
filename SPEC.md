# OhmBench

A native Windows circuit simulator: draw a circuit, press Run, and watch the voltages on a live oscilloscope while you change values.
C++20, Win32, Direct2D, DirectWrite, standard library. No other libraries, one small .exe.

## Rules for all code
- Read-only: `src/core/circuit.h`, `src/core/schematic.h`, `tests/`, `tools/`, `CMakeLists.txt`, `check.cmd`, `SPEC.md`.
- Source files are found by name: simulator `src/core/sim_*.cpp`, schematic `src/core/sch_*.cpp`, app `src/app/*.cpp` and `.rc`. Own headers go beside them.
- Every source file stays under 18,000 bytes. Split by topic before a file gets big.
- The core has no Windows headers and no global mutable state.
- No warnings at /W4. Readable code, short functions, a comment where the reason is not obvious. No placeholders, no TODOs, no special cases that only satisfy a test.
- The program never starts processes, uses the network, deletes files or touches the registry.

## Simulator method
- Modified nodal analysis: one unknown per node except "0", one extra unknown (a branch current) for each V, L (in DC) and OpAmp.
- Newton iteration for D, NPN, PNP, NMOS and the op-amp limits. Junction voltages are limited between iterations (the usual pnjlim with the critical voltage), exponentials are capped so nothing overflows.
- A conductance of 1e-12 S from every node to ground, so half-drawn circuits still solve. Operating point: plain Newton first, then gmin stepping, then source stepping.
- Converged when every voltage changes by less than 1e-6 V + 1e-6 relative, and no limiting was active. A step that does not converge is retried as smaller backward Euler substeps before an error is thrown.
- Dense LU with partial pivoting is right for up to about 60 unknowns. Names are turned into indices once, in the constructor; `step()` allocates nothing and looks up no strings.
- A singular matrix gives a CircuitError in plain words ("V1 and V2 are connected in a loop of voltage sources", or as close as can be told).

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

**Properties**: the fields of the selected part as label and value ("Resistance 4.7k"), click to type ("4k7" works), wheel over a value steps through E12 values or 10 %. A change goes to the running simulation at once through `Simulator::update` without a restart.

**Oscilloscope**: 10 x 8 divisions, one trace per probe in its own colour, trigger on the first probe's rising edge, volts per division per trace (auto by default), time base from the toolbar or the wheel,
readout of min, max, peak-to-peak, mean and frequency per trace, pause with the space key, cursor readout under the mouse.
A second tab shows the Bode plot (`solveAC` from the first V or I source that is not DC, 10 Hz to 1 MHz, 200 points): gain in dB and phase per probe.

**Files**: File menu and Ctrl+N/O/S/Shift+S, extension `.ohm`, asks before losing changes, an Examples menu with all `examples()`, the title bar shows name and a dot when changed. Starts with the "ce-amp" example running.

**Errors**: a CircuitError stops the run and is shown in the status bar in red; the program never crashes because of a circuit.

**Command line**: `OhmBench.exe --screenshot out.png [--example key] [--run seconds] [--size 1600x1000] [--tab scope|bode] [--select id] [--scale 1.5]` renders one frame offscreen (WIC bitmap render target, software),
after simulating that many seconds of circuit time, writes the PNG and exits 0, without ever showing a window. Any error: message on stderr, exit 1. `OhmBench.exe file.ohm` opens a file. `OhmBench.exe --smoke out.png` tests the real window without showing it (see tasks/4-window.md).
