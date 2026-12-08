Write the solver of the OhmBench simulator from scratch, following a given design.

Read SPEC.md, src/core/circuit.h (public contract), src/core/sim_system.h (the internal design, fixed) and tests/test_circuit.cpp. Read each once, in full; do not re-read files in small pieces.
src/core/sim_wave.* has Wave::at, parseValue and formatValue; the last two still fail the test `values`: rewrite them simply if that is quicker than patching.
Write these new files in this order, each complete in one go:

1. src/core/sim_devices.h / .cpp: the nonlinear devices as plain functions, each returning currents and derivatives in a small struct. No matrix in here.
   - safeExp(x): exp(x) for x < 80, continued as a straight line above that.
   - limitJunction(vnew, vold, nVt, vcrit, limited): SPICE pnjlim, exactly this, with vcrit = nVt*ln(nVt/(sqrt(2)*Is)):
       if vnew > vcrit and |vnew - vold| > 2*nVt:  if vold > 0: arg = 1 + (vnew-vold)/nVt; vnew = arg > 0 ? vold + nVt*ln(arg) : vcrit;  else vnew = nVt*ln(vnew/nVt);  limited = true
   - diode: i = Is*(e^(v/nVt) - 1), g = di/dv.
   - BJT, Ebers-Moll transport form, NPN, junction voltages vbe, vbc:  If = Is*(e^(vbe/Vt)-1), Ir = Is*(e^(vbc/Vt)-1)
       Ic = If - Ir - Ir/betaR;   Ib = If/beta + Ir/betaR;   Ie (into the emitter) = -(Ic + Ib).   PNP: use vbe = -(Vb-Ve), vbc = -(Vb-Vc) and negate all three currents; the conductances do not change sign.
   - NMOS level 1, vgs, vds, for vds >= 0:  vov = vgs - vth;  vov <= 0: Id = 0;  vds < vov: Id = kp*(vov - vds/2)*vds;  else Id = kp/2*vov^2.  For vds < 0 swap drain and source and negate.
2. src/core/sim_system.cpp: System. Use two small helpers that ignore index -1:  add(A, row, col, g)  and  addB(b, row, i).
   - KCL row of a node: sum of currents LEAVING the node through parts = 0. A conductance g between a and b: A[a][a]+=g, A[b][b]+=g, A[a][b]-=g, A[b][a]-=g. A fixed current i flowing a -> b through a part: b[a]-=i, b[b]+=i.
   - A branch current i (a -> b through the part): A[a][br]+=1, A[b][br]-=1, plus the part's own equation in row br.
       V: va - vb = scale*wave(t).      L in DC: va - vb = 0.
       L, backward Euler: va - vb - (L/h)*i = -(L/h)*i0.      L, trapezoidal: va - vb - (2L/h)*i = -(2L/h)*i0 - v0.
       OpAmp: the branch current flows from the output node to ground INSIDE the op-amp, so only A[out][br]+=1; the reported current is -x[br]. With vd = v+ - v-: when gain*vd is between vmin and vmax: vout - gain*(v+ - v-) = 0, else vout = the limit.
   - C in DC: open. Backward Euler: g = C/h, ieq = -g*v0. Trapezoidal: g = 2C/h, ieq = -g*v0 - i0. The current is g*v + ieq; stamp g and the fixed current ieq.
   - A nonlinear device with currents I_k(v) into its pins: stamp every dI_k/dv_m into A[k][m] and move the rest to the right side: b[k] -= I_k(v*) - sum_m dI_k/dv_m * v*_m, where v* are the (limited) voltages at which the device was evaluated.
     For junction devices v* are the limited junction voltages, so work with junction voltages and their derivatives, not with node voltages.
   - Validation: pin count, a path to ground (node "0" must be used), unique ids, finite values, R, C, L > 0. Plain-English messages naming the part.
   - resetJunctions: every junction at its vcrit, which is a good starting guess.
3. src/core/sim_dc.cpp: operatingPoint (gmin 1e-2 down to 1e-12 by decades, then source scale 0 to 1 in steps that halve on failure) and solveDC.
4. src/core/sim_transient.cpp: Simulator. State starts from `ic`: C: v0 = ic, i0 = 0; L: i0 = ic, v0 = 0. x starts at zero. Step 1 and the step after update() use backward Euler, all others trapezoidal.
   After each accepted step set v0 and i0 of every C and L. If Newton fails: restore the state (preallocated copies), redo the step as 8, then 64 backward Euler substeps, then throw. time() = stepCount * dt, so no error builds up. step() allocates nothing.
   The junctions keep their voltages from the last step as a starting guess.
5. src/core/sim_ac.cpp: solveAC. Operating point first; then one stamp() at the solution in DC mode gives the Jacobian, which is already the AC matrix except for: C adds j*w*C like a conductance; row br of L gets -j*w*L in column br.
   The right side is zero except for the chosen source: V: 1 in its row br; I: -1 at a, +1 at b. Phase in degrees in (-180, 180].

Then run the check and fix what fails, one test at a time. A failing value means a wrong sign or a wrong derivative: work it out on paper for that small circuit before editing.
Finished means: the check passes and there are no warnings.
