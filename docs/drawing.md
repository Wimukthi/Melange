# Drawing circuits

[Documentation](README.md) › Drawing circuits

## Placing parts

Click a part in the palette, or press its key, then click on the sheet to place it. The part stays on the mouse so
you can place another; **Esc** goes back to Select. (To go back to Select after every part instead, turn on
Settings › Editing › One part at a time.)

| Key | Part | Key | Part |
|---|---|---|---|
| **R** | resistor | **N** | NPN transistor |
| **C** | capacitor | **P** | PNP transistor |
| **L** | inductor | **M** | N-channel MOSFET |
| **V** | voltage source | **K** | P-channel MOSFET |
| **I** | current source | **J** | N-channel JFET |
| **D** | diode | **O** | op-amp |
| **S** | switch | **U** | subcircuit (a library chip) |
| **E** | voltage-controlled voltage source | **H** | current-controlled voltage source |
| **B** | behavioural source | **X** | inductor coupling (a transformer) |
| **G** | ground | **T** | probe |
| **A** | net label | **Z** | port (a pin of a sheet) |
| **Q** | text note | **W** / **Y** | wire / bus |

While placing, **Ctrl+R** or the right mouse button turns the part a quarter, and **Ctrl+M** mirrors it.

### Finding any part

**Ctrl+F**, **/** or the toolbar's **Find part** searches every part type (including those not in the palette, such
as MOSFETs with a bulk pin and power MOSFETs), the markers, and every model and chip in the library. Type a few words;
every word must match. Enter or a click places the part, with its model.

![The part search](images/find-part.png)

To look through all parts by their kind, or to find one by its figures (`npn >60V`), open the
[parts explorer](parts.md#the-parts-explorer) with **Ctrl+L**.

It also finds **ready-made blocks**: type `divider 12V 5V`, `low-pass 1 kHz` or `555 blinker 2 Hz`, and Melange places the wired circuit with
its values worked out. See [the drawing assistant](assistant.md#ready-made-blocks).

### Choosing a model

Diodes, transistors, JFETs, MOSFETs and subcircuits have a **Model** field. Double-click the part, click its Model
field, or choose *Choose a model* from its context menu to pick one of the library's models of that kind; turning the
wheel over the field steps through them. "No model" keeps the values you set yourself. See
[Parts and libraries](parts.md). A part that is not there you can [make yourself](components.md).

## Wiring

Press **W** (or click Wire), click a pin or any point to start, and click again to end the wire.

- A wire has at most one corner. The right mouse button flips which way the corner goes.
- Each click adds a wire and starts the next one from there. A click on a pin or another wire ends the run.
- Wires that meet at a joint get a dot. Wires that only cross do not connect.
- Moving a part drags the wires attached to its pins along.

## Selecting and editing

| Do | How |
|---|---|
| Select | click a part or wire; drag a box over empty sheet for several |
| Add to the selection | Ctrl+click or Shift+click |
| Move | drag the selection |
| Rotate, mirror | Ctrl+R, Ctrl+M |
| Copy, paste, duplicate | Ctrl+C, Ctrl+V, Ctrl+D |
| Delete | Del |
| Select everything | Ctrl+A |
| Undo, redo | Ctrl+Z, Ctrl+Y (200 steps) |
| Toggle a switch | double-click it, also while running |
| Edit a source's waveform | double-click it |

Values take the usual prefixes and may carry a unit: `f p n u µ m k meg g t`, so `100n`, `0.1 uF`, `2.2meg` and
`4k7` (4.7 k) all work. One difference from SPICE: an upper-case `M` means mega and a lower-case `m` milli.

## Net labels

A **net label** (key **A**) names a net. Every net with a label of the same name is one net, wherever it is on the
sheet, so labels save long wires across the drawing. The name is what results call the net (`V(OUT)`). A label named
`0` is ground.

Labels point away from the pin they sit on; **Ctrl+R** turns them. A name has letters, digits, `_`, `+` and `-`, up
to 40 characters.

## Text notes

A **text note** (key **Q**) is one line of text on the sheet, up to 500 characters, for explaining what a part of the
circuit does. It is not part of the circuit.

## Renumbering

**Edit › Renumber parts** renames parts that are a prefix and a number (R7, C12, GND3) so they count in reading order,
top to bottom and left to right. Names you chose yourself, such as `Rload`, are kept. References follow: a
current-controlled source's controlling part, a coupling's inductors and an analysis's parts and outputs.

## Sheets (hierarchy)

A **sheet** is a circuit drawn once and used as a block in another drawing, like a subcircuit you can see into.

- **Edit › New sheet**, the palette's Sheet, or the part search makes one.
- **Make a sheet of the selection** turns selected parts into a sheet. Ports and labels are added wherever the
  selection was connected to the rest.
- **Ports** (key **Z**) inside a sheet become the block's pins: ports pointing left on the block's left side, the
  others on its right, top to bottom.
- **Double-click** a block or press **Enter** to go in; **Backspace** or the buttons above the drawing go back out.
- Names inside a sheet are its own: part R1 inside block X1 is `X1.R1` in the results. Ground is the same everywhere.
- One sheet can be used by several blocks.
- To use it in other drawings too, right-click its block and choose **Make a component of it…**: see
  [From a drawing](components.md#from-a-drawing).

Live values, probes and current dots work inside sheets too.

![Inside the D/A converter's sheet of the R-2R example](images/sheet-inside.png)

## Buses

Press **Y** to draw a **bus**, a thick wire that carries several nets. A label such as `D[0..3]` on a bus names its
nets D0, D1, D2 and D3. A plain wire that ends on a bus says with a label which of its nets it is. Buses join blocks
through ports with bus names, net by net. Melange warns about buses of different widths and taps without labels.

## Checks while you draw

Melange checks the circuit as you work: pins left open, a part that cannot be solved, a missing ground, unknown models.
The current problems are listed in the Messages tab and in the right panel's overview, and they leave by themselves
once fixed. Click one to see the part it is about.
