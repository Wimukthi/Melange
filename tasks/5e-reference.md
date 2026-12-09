Phase 0, task 5e: Melange agrees with ngspice.  Check: `cmd /c check.cmd analysis`.

Read SPEC.md (section "Checking against ngspice"), tests/test_reference.cpp and every tests/reference/*.cir. The .csv files are ngspice's results and are right; they were made by tools/make_reference.py, which you cannot run.
Everything in src/core may change in this task, but nothing in the fixed headers, and every other check (`sparse`, `sim`, `sch`, `logic`, `ui`) must keep passing.

For each failing deck the test prints the signal, how many points are outside the tolerance, and the worst point with both values.
Work out the cause on paper for that small circuit before editing. Causes found in other simulators when they were first compared with SPICE:
- A model equation that differs from SPICE's (the Ebers-Moll transport form, the level-1 MOS triode region, the diode below zero volts): compare with the SPICE equations for the parameters the subset allows; with those parameters SPICE's Gummel-Poon reduces to Ebers-Moll and its diode and level-1 MOS to the ones in circuit.h.
- gmin: SPICE puts gmin across every junction, Melange from every node to ground. At these tolerances both are invisible; if a deck shows a difference of about 1e-12 A per volt, that is the cause and the tolerance stays.
- Transient: the point at t = 0, the first step after the operating point, and the interpolation at the reference times.
- AC: a sign of the current, the phase wrap at +-180 degrees.
Do not loosen a tolerance and do not special-case a deck. If a deck seems wrong, stop and say why instead of changing the code to match it.

Finished means: `cmd /c check.cmd all` passes without warnings.
