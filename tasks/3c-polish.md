The drawing code works. I looked at the pictures and found the points below. Correct every one of them in src/app/layout.cpp, symbols.*, render*.*, theme.h. Keep everything else as it is; change the existing files with small edits, do not rewrite them.
Read ui.h, editor.h, engine.h and the files you change first. Coordinates below are grid units at rot 0, y down, as in symbols.cpp. You cannot see the pictures: compute, do not guess.

**symbols.cpp**
1. Every stroked path geometry (coil, triangle) needs a stroke style with round joins and round caps: the coil has spikes now, because of the default miter joins. Create the stroke style once per drawSymbol call at most, only for the symbols that need it.
2. Resistor: even zigzag through (-1,0) (-5/6,-0.5) (-3/6,0.5) (-1/6,-0.5) (1/6,0.5) (3/6,-0.5) (5/6,0.5) (1,0).
3. NPN and PNP look like a MOSFET now. Base lead (-2,0)-(-0.6,0). Base bar (-0.6,-1)-(-0.6,1), 1.6 times the normal width. Collector (-0.6,-0.4)-(1,-1.4)-(1,-2). Emitter (-0.6,0.4)-(1,1.4)-(1,2). Circle centre (0.2,0), radius 1.6.
   The arrow lies exactly ON the slanted emitter line: NPN tip (0.68,1.2) direction (1.6,1); PNP tip (-0.28,0.6) direction (-1.6,-1); length 0.5.
4. The waveform inside a V or I source is always upright on the screen, whatever the rotation: use the rotated centre and unrotated screen offsets. One full period each: sine; square = low, up, high, down, low; triangle. The + and - of a DC source stay where they are (at their pins).
   An I source that is not DC shows its arrow only.

**Labels on the canvas (render_canvas.cpp)**
5. Ground: no label. Probe: its name once, in the trace colour, beside the flag; not a second white one. Draw it through the label code so that it avoids wires and parts; remove the text code from symbols.cpp.
6. The value in the label is not fields()[1]. Make one function `std::wstring mainValue(const Component&)`, declared in render_internal.h:
   R, C, L: the value. V, I: DC "12 V"; other waveforms: amplitude and frequency, "20 mV 1 kHz". D, NPN, PNP, NMOS, OpAmp: empty, the id alone is enough. Switch: "open" or "closed".
   describeHover uses mainValue as well.
7. Vertical parts: id on the first line, value below it, left-aligned at the right side of the part (right-aligned when the label goes to the left side). Horizontal parts: one line above or below. The id in theme::kText, the value in theme::kDim. Labels must also avoid the labels already placed in this frame, and they are drawn after all parts. The order of the sides to try stays as it is.
8. Numbers: `num()` gets a space between number and unit and the proper signs: "1.5 kΩ", "100 µF", "20 mV", "1 kHz", "2 µs". formatValue returns "1.5kOhm", "100uF": convert its text (u to µ, Ohm to Ω, a space after the digits). Use it everywhere a number is shown, also in the properties panel (text + unit of the Field: "68 kΩ", "50 %") and in describeHover.
   A voltage below 1e-9 V or a current below 1e-12 A is shown as 0. In the scope readout also any value smaller than 1e-5 of the peak-to-peak value.

**Colours and dots (render_canvas.cpp)**
9. The wire colours jump, because the scale is the largest voltage at this moment. The scale is the largest of: |offset| + |amplitude| over all V sources (DC: |offset|), and the present largest node voltage. Without any V source at least 1 V.
10. Current dots: not inside the circle of a V or I source (closer than 1.25 to the centre), not between the plates of a capacitor (closer than 0.3), not on the triangle of a diode (closer than 0.6). They are drawn below the labels. No dots below 1 nA.

**Toolbar, palette, properties, status bar (layout.cpp, render.cpp)**
11. The shortcut text is drawn over the labels of the toolbar buttons. Do not draw shortcuts in the toolbar at all; give every toolbar button a `tip` ("Save the circuit") and keep `shortcut`. When the mouse is over any button with a tip, the status bar shows the tip and the shortcut in brackets: "Save the circuit (Ctrl+S)". A button under the mouse is drawn a little lighter (toolbar, palette, properties, scope controls).
12. Properties: label and value vertically centred in the row. The help text is made of separate lines with two spaces as "columns" that do not line up: draw the key at x+10 and its meaning at x+80, one key per line: W wire, F fit the view, Space pause the scope, Ctrl+R rotate, Del delete, Ctrl+Z undo, Ctrl+Y redo, Esc select. "pass a part" was a typing error; one last line: "Letters in the palette place parts."
13. Status bar: right-aligned, dim: "t = 25 ms   step 2 µs" while there is a simulation, and "stopped" when it is not running. It must not overlap the message on the left.

**Scope (layout.cpp, render_scope.cpp)**
14. The plot uses only a third of the width. The readouts get a column of 230 on the right, the plot takes all the rest of the width and the full height: 10 x 8 divisions that need not be square. (Narrower than 560 in total: column 170.)
15. Readouts: one block per probe, three lines: "P1   1 V/div" in the trace colour, then "min -2.44 V   max 1.52 V", then "p-p 3.96 V   1 kHz", the last two in theme::kText. mean goes after max when there is room. Blocks that do not fit into the height: one line per probe with name, V/div and p-p.
16. Time base controls: "+" is Act::Slower, more seconds per division, tip "More time per division"; "-" is Act::Faster, tip "Less time per division". (They are the other way round now.) The scope header shows "PAUSED" in the accent colour while s.scopePaused.
17. A curve is a polygon, not a row of rectangles: connect the points with straight lines, so that few points do not look like a staircase. Fill the area between the hi line and the lo line in one path geometry and stroke its outline 1.5 wide with round joins; clip to the plot rectangle (PushAxisAlignedClip).

Finished means: check.cmd app passes without warnings, and each of the 17 points is done. Go through the list once more at the end and read your code for each point.
