Write everything the user sees in OhmBench: layout, symbols, drawing, oscilloscope, Bode plot, and the offscreen screenshot mode. The window itself comes later.

Read SPEC.md (section "The app"), src/app/ui.h (the contract), src/app/editor.h, src/app/engine.h, src/core/schematic.h and tools/shots.py (the check takes these pictures). Everything else is finished and read-only.
Direct2D and DirectWrite through ID2D1RenderTarget only, Microsoft::WRL::ComPtr for every COM object, HRESULTs checked. The same code draws to the screen and to a WIC bitmap.

Files, each complete in one go and under 18,000 bytes:
1. src/app/theme.h: colours, sizes and font sizes as constants. A calm dark theme: background #14171C, panels #1B1F26, lines #2C323C, text #D7DCE4, dim text #8A93A2, accent #4CB4FF, error #FF6B6B.
   Trace colours in probe order: #FFD24A #4CD7FF #7CFF8A #FF8AD8 #FFA25C #B49CFF. Voltage colours of wires: grey #7A828E at 0 V, towards #4ADE80 for positive and #F87171 for negative, full colour at the largest voltage in the circuit.
2. src/app/layout.cpp: layoutUi, fitView, describeHover. Toolbar 44 high, palette 150 wide, properties 240 wide, status bar 24 high. Small windows (from 900x600) must still work.
   Palette: Select, Wire, then every part kind, Ground and Probe, two columns, each with symbol, name and key. Properties: title (kind and name), one row of 34 for each Editor::fields entry, label left, value right; nothing selected: a short help text with the most useful keys.
3. src/app/symbols.cpp with symbols.h: one function that draws a part symbol at any position, scale, rotation and colour, used by the canvas, the palette and the placing ghost. Textbook shapes drawn to the exact pin offsets of schematic.h:
   leads end exactly at the pins; zigzag resistor; two-plate capacitor; coil of four arcs; V source circle with + and - or its waveform inside; I source circle with arrow; diode triangle with bar; NPN and PNP with a circle and the correct arrow; NMOS with gate, channel and arrow;
   op-amp triangle with + at in+ and - at in- (the signs never rotate upside down); switch open or closed; ground; probe as a small flag with its name in its trace colour. Line width grows gently with zoom, from 1.5 to 2.5.
4. src/app/render.cpp (Renderer, panels, buttons, status bar) and render_canvas.cpp: dot grid (fades out when dense), wires, joint dots (where three or more wire ends or pins meet, or a wire end or pin touches the middle of a wire; never at a plain crossing),
   parts, labels, selection, the pin under the mouse, the placing ghost, the wire being drawn, the selection box. Labels: id and main value beside the symbol: above and below a horizontal part, to the right of a vertical one; if that would cover a wire or another part, try the other sides.
   Running: wires coloured by voltage and small dots that move along the two-terminal parts in the direction of the current, speed by the logarithm of the current.
5. src/app/render_scope.cpp: the scope (10 x 8 grid, each Curve as a filled lo..hi band at least 1.5 wide so that fast signals look solid, zero markers at the left edge, a coloured readout row per probe: V/div, min, max, p-p, mean, frequency; time base in the header; values at the mouse)
   and the Bode plot (decades on the x axis, dB left, degrees right, gain solid, phase dashed, -3 dB point marked when there is one). Without data: a short friendly text instead.
6. src/app/screenshot.cpp: runScreenshot: parses the options of SPEC.md strictly, WIC bitmap (32bppPBGRA), software render target with the DPI of --scale, restarts the engine, simulates --run seconds (default: 25 divisions), fits the view, draws, writes the PNG.
7. src/app/main.cpp: wWinMain; sets per-monitor DPI awareness; with --screenshot calls runScreenshot and returns its code; otherwise, for now, returns 0. app.rc and app.manifest (common controls v6, per-monitor v2, UTF-8 code page).

Text is never cut off or drawn over other text: measure it with DirectWrite. Use formatValue for numbers.
You cannot see the pictures, so be exact: compute positions, do not guess. Finished means: the check passes without warnings and every point above is done.
