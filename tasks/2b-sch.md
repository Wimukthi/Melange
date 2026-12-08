Finish the schematic part of OhmBench. Most of it works; a review left a short list.

Background: the astable failed because the simulator could not follow a circuit that flips suddenly. That was a fault in the simulator and is fixed now, so use normal textbook values again.
Read src/core/schematic.h, tests/test_schematic.cpp (new: sch_examples_are_tidy and sch_odd_input), src/core/sch_layout.h, then the sch_*.cpp files you change. Run the check first; its messages name each wire and part.

1. Remove all debug code from sch_examples_b.cpp (debugTrace, printf, cstdio).
2. sch_file.cpp: ids with blanks must survive saving and loading (the line is split at blanks before the escapes are read; write a blank as \s instead). Save and load rot for ground and probe as well. dt and div must be greater than 0.
3. sch_net.cpp: buildNetlist must clear comp.nodes before filling it.
4. Examples: redraw ce-amp, astable, buck and inverting-amp so that no wire runs through a symbol and no two wires lie on top of each other. Do not patch single wires: plan each drawing on a grid first, as a comment-free sketch in your head:
   supply rail on top, ground rail at the bottom, signal from left to right, at least 4 units between part centres, then list every pin position, then wire pin to pin.
   A vertical part at (x, y) with rot 1 has its pins at (x, y-2) and (x, y+2) and covers x-1..x+1; leave its pins upwards and downwards. A transistor at (x, y) has C (x+1, y-2), B (x-2, y), E (x+1, y+2).
   astable: symmetric, both emitters on the ground rail, RC = 1k to 2.2k, RB = 47k, C = 100n, dt = 1e-6, one capacitor with ic = 1. The two base-to-collector connections may cross in the middle, which is how textbooks draw it.
   buck: dt at most 1/100 of the switching period; drive the gate from a source between gate and switch node, so that the NMOS really turns on; a diode from ground to the switch node.
5. Every file ends with a newline.

Finished means: the check passes without warnings and all ten drawings would look right in a textbook.
