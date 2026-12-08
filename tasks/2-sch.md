Implement the schematic part of OhmBench: pins, netlist, file format and the ten built-in example circuits.

Read SPEC.md, then src/core/schematic.h (the contract), src/core/circuit.h and tests/test_schematic.cpp. The simulator in src/core/sim_*.cpp is finished; do not change it.
Write src/core/sch_*.cpp and own headers src/core/sch_*.h. A sensible split: pins and netlist; save and load; the examples in two or three files.

Notes
- saveSchematic must keep every double exactly (std::to_chars shortest form, std::from_chars to read) and every character of the title and ids.
- loadSchematic must never crash or hang on damaged input. Limit the number of parts and the coordinate range.
- The examples are the first thing a user sees. Draw each one like a page in a good textbook: signal flows left to right, supply at the top, ground at the bottom, short straight wires,
  no wire running through a part or across another part's pin, at least 4 grid units between part centres. Small helper functions that place a part and route between pins keep this readable and correct.
- Work out every pin position with pinPositions before placing wires. Part ids: R1, C1, Q1 and so on, probes P1, P2. The first probe in id order shows the interesting output; a second probe on the input is welcome where it helps.
- The astable (two NPN transistors) must start by itself: make it unsymmetrical with an initial capacitor voltage. Choose real-world values everywhere (E12 series) and a dt of 1/100 of the fastest period or finer.
- Each description says in one or two plain sentences what to look at and which value to change to see an effect.

Finished means: the check passes, no warnings, and the drawings are tidy.
