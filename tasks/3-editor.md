Write the editor logic and the drawing code of the OhmBench app, then a first running window.

Read SPEC.md (the section "The app" is the design), src/core/circuit.h and src/core/schematic.h. The core is finished and tested; do not change it.
Build in this order and run the check after each step: editor model, renderer, offscreen screenshot mode, window with input, properties panel, files and menus.
The check builds the program and runs its screenshot mode for several examples, so `--screenshot` has to exist early.
Finished means: the check passes, no warnings, and every item of "The app" works.
