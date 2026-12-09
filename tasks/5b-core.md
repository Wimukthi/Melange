Phase 0, task 5b: the simulator core on part types, devices and the sparse solver.  Check: `cmd /c check.cmd sim`.

Read SPEC.md (sections "Rules", "Part types", "Simulator method"), src/core/circuit.h, src/core/sim_system.h, src/core/sparse.h (all fixed), tests/test_types.cpp, tests/test_circuit.cpp and tests/test_robust.cpp. Read each once, in full.
Task 5a made src/core/sim_sparse.cpp; it is finished and read-only. The schematic and the app do not build after this task; task 5c moves them. Touch only src/core/sim_*.

The old core (sim_system.cpp, sim_devices.*, sim_dc.cpp, sim_transient.cpp, sim_ac.cpp, sim_snap.*, sim_settle.*, sim_wave.*) passes the same circuit tests today. Its numerics are tuned and right: the operating point strategy, pnjlim, the op-amp snap retry, settle() for circuits that flip, the substep retries. Move them to the new design; do not invent new numerics. Read the old file before you rewrite it.

Write these files, each complete in one go, each under 18,000 bytes:

1. src/core/sim_types.cpp: partTypes(), findType(), Component::get / set / wave / setWave, checkComponent. The table, exactly (name, label, unit, default, rule, wheel; "onlyIf wave {..}" = shown only for those wave values):
   - R "Resistor" prefix R, pins a b, mainParam value: value "Resistance" Ohm 1000 Positive E12.
   - C "Capacitor" prefix C, pins a b, mainParam value: value "Capacitance" F 1e-6 Positive E12; ic "Initial voltage" V 0 Any Percent.
   - L "Inductor" prefix L, pins a b, mainParam value: value "Inductance" H 1e-3 Positive E12; ic "Initial current" A 0 Any Percent.
   - V "Voltage source" prefix V, pins a b, mainParam "": wave "Waveform" "" 0 Choice {DC, Sine, Square, Triangle} Next; offset "Offset" V 0 Any Percent;
     amplitude "Amplitude" V 0 Any Percent onlyIf wave {1,2,3}; freq "Frequency" Hz 1000 Positive Percent onlyIf wave {1,2,3};
     phase "Phase" deg 0 Any Percent onlyIf wave {1,3}; duty "Duty" % 0.5 Fraction display 100, Add 0.05, onlyIf wave {2}.
   - I "Current source" prefix I: the same parameters with A instead of V.
   - D "Diode" prefix D, pins anode cathode: is "Saturation current" A 1e-14 Positive Percent; n "Emission coefficient" "" 1 Positive Percent.
   - NPN "NPN transistor" and PNP "PNP transistor", prefix Q, pins collector base emitter: is "Saturation current" A 1e-14 Positive; beta "Current gain" "" 100 Positive; betaR "Reverse current gain" "" 1 Positive (all Percent).
   - NMOS "N-channel MOSFET" prefix M, pins drain gate source: vth "Threshold voltage" V 2 Any Percent; kp "Transconductance" "A/V²" 0.1 Positive Percent.
   - OpAmp "Op-amp" prefix U, pins out in+ in-: gain "Open-loop gain" "" 1e5 Positive Percent; vmax "Output maximum" V 15 Any Percent; vmin "Output minimum" V -15 Any Percent.
   - Switch "Switch" prefix S, pins a b: closed "State" "" 0 Flag {Open, Closed} Next.
   checkComponent messages name the part first: "R1: the resistance must be greater than 0", "U1: vmin must be below vmax", "X1: there is no part type Nope", "R1: a resistor has no parameter beta", "Q1: an NPN transistor needs 3 pins, got 2".
   Rules: Positive finite > 0; Fraction 0..1; Choice an integer 0..choices-1; Flag 0 or 1; Any finite. Plus vmin < vmax for OpAmp.
   Wave values come from the parameters; Wave::at stays as it is (sim_wave.cpp keeps it, parseValue and formatValue).
2. src/core/sim_system.cpp: System and its newton(), as sim_system.h describes. The constructor: checkComponent for each part (throw the message), duplicate ids, ground used; node numbering; makeDevice; pins and branches; read(); setup(); one diagonal slot per node (diag_) for gmin and the anchor; the SparseLU; state vectors sized; unknownNames ("node out", "the current of V1").
   load(): clear the values and rhs, gmin and anchor on the diagonal, then every device's load() with a Load that points into the System's arrays. newton(): load, factor (singular: throw naming unknownNames[singularUnknown()] when asked, else return false), solve into a copy of rhs, the convergence test of the header. No allocation: keep the work vectors as members.
3. The devices, one file per family, each a class derived from Device: sim_dev_passive.cpp (R, Switch, C, L), sim_dev_source.cpp (V, I), sim_dev_junction.cpp (D, NPN, PNP; pnjlim, safeExp, criticalVoltage, the Ebers-Moll equations of the old sim_devices.cpp), sim_dev_mos.cpp (NMOS level 1 with the drain/source swap), sim_dev_opamp.cpp (OpAmp with snapOpAmps, snaps() and snapHolds()), sim_devices.cpp (makeDevice by type name). Shared helpers in an own header sim_dev.h.
   - Two-terminal conductance g between pins a and b: four slots (a,a) (b,b) (a,b) (b,a), asked for in setup(), added in load().
   - C: two state values (charge, current). load() in transient: now[q] = C*v; i = l.integrate(q); stamp g = C*l.ag() and the current i - g*v. DC: nothing. current(): now[q+1] in transient, 0 in DC.
   - L: two state values (flux, voltage), one branch. Row br: va - vb - (L*ag)*i = vL - (L*ag)*i_guess where now[q] = L*i_guess and vL = l.integrate(q). DC: va - vb = 0.
   - Junction devices keep their limited junction voltages in `now` (two values), read the previous iteration's value from there, and set l.limited. resetGuess writes vcrit.
   - currentAC and loadAC: R and Switch (va-vb)*g; C j*omega*C*(va-vb); L and V their branch; I 1 when it is l.source, else 0; junction devices: their small-signal conductances at the operating point times the small-signal junction voltages; OpAmp -x[br].
   - exciteAC: V puts 1 in row br; I puts -1 at a and +1 at b (current a -> b through the source leaves a).
4. src/core/sim_dc.cpp (operatingPoint, solveDC), src/core/sim_snap.*, src/core/sim_settle.*: the old algorithms on the new System. Junction backups become copies of `now`.
5. src/core/sim_transient.cpp: Simulator on the new System. Save and restore = copies of x, now and prev into members sized once. Accepting a step = System::accept(). The start: System::startTransient(x, false).
6. src/core/sim_ac.cpp: solveAC: operating point, then per frequency: load() in DC mode at the solution, copy the real values into a SparseLU<std::complex<double>> made once from the same pattern, every device's loadAC, the source's exciteAC, factor, solve.
Delete the contents of old files you replace (write the new file over the old one); remove what no longer has a use from sim_devices.h.

Then run the check and fix what fails, one test at a time. The tests are right; a wrong value means a wrong sign or derivative: work it out on paper for that small circuit before editing.
Finished means: `cmd /c check.cmd sim` and `cmd /c check.cmd sparse` pass without warnings, step() and newton() allocate nothing, and every comment in sim_system.h is true of your code.
