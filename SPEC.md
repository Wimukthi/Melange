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
