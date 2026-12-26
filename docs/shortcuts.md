# Keyboard and mouse

[Documentation](README.md) › Keyboard and mouse

**Help › Keys** shows these in the program too.

## Files and editing

| Keys | Does |
|---|---|
| Ctrl+N | new circuit |
| Ctrl+O | open (also `.kicad_sch`, `.asc`, `.cir`, `.net`, `.sp`, `.spi`) |
| Ctrl+S, Ctrl+Shift+S | save, save as |
| Ctrl+P | print the circuit |
| Ctrl+Z, Ctrl+Y | undo, redo |
| Ctrl+C, Ctrl+V, Ctrl+D | copy, paste, duplicate |
| Ctrl+A | select everything |
| Del | delete the selection |
| Ctrl+R | rotate the selection, or the part being placed |
| Ctrl+M | mirror the selection, or the part being placed |
| Ctrl+E | browse the examples |
| Ctrl+L | the parts explorer: browse all parts |
| Ctrl+F or / | find a part or a ready-made block |
| Ctrl+. | what is wrong with the marked part, and its fixes ([drawing assistant](assistant.md)) |
| Ctrl+Space | what can come next at the pin under the mouse |
| Tab | take the suggestion that is shown |
| Esc | back to Select; closes menus and the settings in the right panel; in a window such as Settings or Examples: closes it |
| Enter | go into the selected sheet block |
| Backspace | come out of a sheet |
| Menu key, Shift+F10 | the context menu |

## Placing parts

| Key | Part | Key | Part |
|---|---|---|---|
| R | resistor | N | NPN transistor |
| C | capacitor | P | PNP transistor |
| L | inductor | M | N-channel MOSFET |
| V | voltage source | K | P-channel MOSFET |
| I | current source | J | N-channel JFET |
| D | diode | O | op-amp |
| S | switch | U | subcircuit |
| E | VCVS | H | CCVS |
| B | behavioural source | X | inductor coupling |
| G | ground | T | probe |
| A | net label | Z | port |
| Q | text note | | |
| W | wire | Y | bus |

## View and simulation

| Keys | Does |
|---|---|
| F | fit the circuit in the window |
| Space | pause the scope (hold and drag: pan the drawing or a plot) |
| F5 | run the analysis shown again; with the live view, start the circuit again |
| , and . | slower and faster ([speed](live-simulation.md#speed)) |
| Arrow keys | move the selection |
| + and − | zoom the drawing |

## Mouse on the drawing

| Do | Does |
|---|---|
| Click | select; with a tool, place or draw |
| Ctrl+click, Shift+click | add to or take from the selection |
| Drag on empty sheet | box selection |
| Drag a part | move the selection; attached wires follow |
| Double-click a switch | open or close it, also while running |
| Double-click a source | the waveform editor |
| Double-click a semiconductor or chip | the model picker |
| Double-click a sheet block | go inside |
| Right click | context menu; while placing, turn the part; while wiring, flip the corner |
| Wheel | zoom at the mouse |
| Middle drag | pan |
| Wheel over a value in the properties | step it (E12 for R, C and L; 10 % otherwise) |

## Mouse on the live scope

| Do | Does |
|---|---|
| Click a trace, a box, a marker or a value | its settings on the right; Esc closes them |
| Click the dot in a box | hide or show the trace |
| Wheel over the scope | change the time base; on a paused scope, zoom about the mouse |
| Wheel over a box | volts per division |
| Drag a triangle at an edge | move the trace, the trigger level or the trigger position; double-click puts it back |
| Drag a cursor line | move it |
| Drag on a paused scope | pan through the memory |
| Right click | a short menu of the same settings |

## Mouse on an analysis's plot

| Do | Does |
|---|---|
| Click a trace or its box | its settings on the right |
| Click the empty plot | the analysis's settings |
| Wheel | zoom x about the mouse |
| Ctrl+wheel | zoom the pane's y |
| Shift+wheel | move along x |
| Left drag | box zoom |
| Middle or right drag | pan |
| Double-click | fit |
| Click (cursors on) | put cursor A |
| Right click | a menu, also to put cursor A or B there |

## In text boxes

| Keys | Does |
|---|---|
| Enter | keep the value (stays open with the reason if it cannot be read) |
| Esc | cancel |
| Tab, Shift+Tab | next or previous box |
