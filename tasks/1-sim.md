Implement the simulator core of OhmBench.

Read SPEC.md, then src/core/circuit.h (the contract) and tests/test_circuit.cpp (the acceptance tests, all expected values are from textbook formulas and are correct).
Write src/core/sim_*.cpp and one or more own headers src/core/sim_*.h. A sensible split: waveforms and value text; validation and index building; dense LU; the device models and their stamps;
the operating point; the transient; the AC sweep.

Work in small steps: start with linear DC, run the check, then add devices, transient and AC. Use run_check with a test name to run only the tests whose name contains it.
Think about signs carefully: the header defines every current direction.
Finished means: the check passes, no warnings, SPEC.md is followed, and the code would also be right for circuits that are not in the tests.
