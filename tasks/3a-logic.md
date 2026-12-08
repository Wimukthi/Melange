Write the inner parts of the OhmBench app: the editor (the document and everything that edits it) and the engine (the live simulation and the scope data). No Windows code yet.

Read SPEC.md (section "The app"), src/app/editor.h and src/app/engine.h (the contracts, their comments are the specification), tests/test_app.cpp, src/core/schematic.h and src/core/circuit.h. The core is finished and read-only.

Write these files, each complete in one go, each under 18,000 bytes:
1. src/app/editor_internal.h: Editor::Impl, shared by the editor files.
2. src/app/editor.cpp: document, undo and redo (snapshots of the whole Schematic, 200 levels), dirty flag (compare saveSchematic text, or a saved snapshot id, so that undo back to the saved state is clean), revisions, selection, hit testing, partBox.
3. src/app/editor_edit.cpp: place, wires, delete, move, rotate, copy, paste.
   Moving: keep the document of beginMove; every moveBy starts again from that copy, so errors never add up. For each wire that is not selected: an end that touches a pin of a moved part moves with it. The other end stays, unless it touches a moved pin too.
   If the wire is now diagonal, replace it with two wires and a corner. If a moved pin touches the MIDDLE of a wire, or an unmoved pin directly (pin on pin), add a new wire from the old place to the new one, so that the connection is kept. The same for a selected wire that moves away from something unselected it was connected to.
   A new corner must not join wires that were not joined: if it would, take the other corner; if both would, go round by one more grid unit. Zero-length wires are removed.
   Rotating a group: positions and wire ends (dx, dy) -> (-dy, dx) about the group's centre, and rot + 1 for each part. Rotating one part: its attached wires stay where they are.
4. src/app/editor_fields.cpp: fields, setField, stepField, toggleSwitch. Labels in plain English with units. Duty is shown and typed in percent. Values are checked the same way the simulator checks them.
5. src/app/engine.cpp: Engine. One history per probe: slices with the lowest and highest voltage, about 2000 slices per screen and 3 screens long, in a ring buffer allocated once. A simulator error stops the run and sets error().
   Read voltages through indices or pointers prepared in restart(), not through maps in the step loop. Check the clock every few steps, so that advance() keeps its budget.
6. src/app/engine_scope.cpp: scope() with trigger and measurements (frequency from rising crossings of the middle level with 10 % hysteresis, interpolated), and computeBode.

Then run the check and fix what fails, one test at a time. The tests are right; work out why before editing.
Finished means: the check passes, there are no warnings, and every comment in the two headers is true.
