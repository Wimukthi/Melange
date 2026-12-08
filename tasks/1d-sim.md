Fix the weaknesses that a review found in the finished simulator core. Keep everything that already works; the structure is good.

Read src/core/sim_system.h (Pass has a new field snapOpAmps), tests/test_robust.cpp, and the sim_*.cpp files involved. The test names that start with hard_ are new; some fail now.

1. parseValue (sim_wave.cpp): "1F" gives 1e-15 and "100mF" gives 1e-4. An upper-case F is always the unit farad; "m" is always milli, so remove the "mfd" and "mf" special cases.
   "2k2 Ohm" and "4n7F" must work: after the digits behind the prefix an optional unit may follow. Simplify while you are there: number, prefix, optional digits, optional unit.
2. Op-amps with positive feedback (comparators, relaxation oscillators): near the switching point Newton jumps for ever between the linear region and a limit.
   In System::newton: when the normal iterations fail and the circuit has an op-amp, try again from the starting x with snapOpAmps = true, where stamp() sets vout to vmax if in+ - in- > 0 and to vmin otherwise.
   Accept the result only if it is a true solution: every op-amp at vmax has gain*(in+ - in-) >= vmax, and every one at vmin has gain*(in+ - in-) <= vmin. No allocation in newton(): keep the starting x in a preallocated member-free way
   (the header is fixed, so reuse what the callers already save, or do the retry in the callers: Simulator's step and operatingPoint).
3. validateComponent: every number a part uses must be finite (also ic, vth, is, n, beta, betaR, kp, gain), and an op-amp needs vmin < vmax and gain > 0.
4. operatingPoint: gmin stepping is not really stepping. From the first gmin that converges, go down decade by decade, each time starting from the last solution (x and junction voltages), until kGmin.
5. Simulator: after a successful step the internal time must be stepCount*dt, not a sum of small numbers. save/restore must include the junction voltages. If a step fails for good, restore the state before throwing.
6. Every file ends with a newline.

Finished means: the check passes with all old and new tests, without warnings.
