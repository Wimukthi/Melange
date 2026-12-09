Phase 0, task 5d: the analyses and the SPICE reader.  Check: `cmd /c check.cmd analysis an_`, then `cmd /c check.cmd analysis spice_`.

Read SPEC.md (sections "Analyses" and "SPICE netlists"), src/core/analysis.h, src/core/spice.h, src/core/sim_system.h (all fixed), tests/test_analysis.cpp and tests/test_spice.cpp. Read each once, in full.
The core of tasks 5a and 5b is finished and read-only except for what this task names. The test reference_against_ngspice in the same program belongs to task 5e: leave it failing, run the two filtered checks above.

Write these files, each complete in one go, each under 18,000 bytes:

1. src/core/sim_analysis.cpp: sweepValues (the rules of the header; Decade/Octave value k is start * ratio^(k / points), computed with pow from k, never by repeated multiplying), Dataset::find, magnitudeDb, phaseDeg, run().
   run(): check the request first (sweep, part, parameter, source, tstep, tstop, the save names against the nodes and parts of the System) and throw before solving anything.
   Signals: one per saved name, sorted by name; x per point; units "V", "A", the swept parameter's unit; xName "V1.offset".
   Cancel and progress: look at the flag after every point and in the transient at least every 1000 steps, then throw Cancelled; progress = points done / points in all, and 1 at the end.
2. src/core/sim_analysis_dc.cpp: OP (operatingPoint, then voltages and System::current per part) and the DC sweep (a copy of the circuit with the parameter set, checkComponent on it, a System per value is simplest and fine; start each from the previous solution x when the System has the same unknowns, else from scratch).
3. src/core/sim_analysis_ac.cpp: the AC sweep as solveAC does it, currents through Device::currentAC with AcLoad::source set. Let solveAC use the same code, so that there is one AC implementation.
4. src/core/sim_analysis_tran.cpp: the transient with the method of Simulator (trapezoidal, backward Euler first, 8 then 64 substeps on failure). uic: exactly Simulator's start. Otherwise operatingPoint, then System::startTransient(x, true), and the first step is backward Euler as well.
   Share the stepping code with Simulator instead of copying it: move it into an own header (sim_stepper.h) used by both.
5. src/core/sim_spice.cpp (split into sim_spice_*.cpp when big): readSpice, exactly the subset of spice.h. One pass over logical lines (continuations joined, comments removed, lower case), elements and dot lines collected, then .model lines resolved, then the AC source and .dc source checked, so that the order of lines does not matter. Line numbers in messages are those of the first physical line.
   SPICE numbers have their own parser here (M is milli, MEG mega, mil 25.4e-6); do not use parseValue.

Then run the two checks and fix what fails, one test at a time. The tests are right.
Finished means: both filtered checks pass, `cmd /c check.cmd sim` still passes, no warnings, and every comment in analysis.h and spice.h is true of your code.
