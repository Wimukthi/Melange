Finish the simulator core of OhmBench.

Read SPEC.md, src/core/circuit.h (the contract) and tests/test_circuit.cpp (correct, from textbook formulas). src/core/sim_*.cpp holds a first version that was written while the check command was broken, so it has never been compiled or run before.
The check works now. It currently stops at the linker: parseValue and formatValue do not exist. Run the check first, then fix one problem at a time; with a test name as target only the tests whose name contains it run.
Remove all warnings too. Then read your own code once more against SPEC.md: limiting, gmin and source stepping, substeps when a step does not converge, no allocation or string lookup in step(), clear error messages.
Device equations must exist once and be shared by DC, transient and AC; if they are duplicated, merge them.
Finished means: the check passes, no warnings, SPEC.md is followed, and the code would also be right for circuits that are not in the tests.
