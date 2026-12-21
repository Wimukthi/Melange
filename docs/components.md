# Making your own component

[Documentation](README.md) › Making your own component

Is the chip you need not in the library? Give Melange its **SPICE model**, a short text that says how the part behaves,
and it becomes a part like any other: found by the part search, placed with a click, simulated live. Most makers
offer such a model for free on the part's web page.

![The New component window with a model pasted, its name, its symbol and its pins](images/component.png)

## In four steps

1. Open the window: **New part…** in the palette under *Analog ICs*, or **Edit › New component…**. When the part search
   (Ctrl+F) does not find what you typed, its last row, **New component…**, opens it with that name filled in.
2. **Give it the model.** Copy the text from the maker's page and press **Paste it** (Ctrl+V), or press
   **Open a file…**. Below the text Melange says at once whether it can simulate it, or what is wrong.
   No model at hand? **Show an example** puts in a small one with an explanation of every line, to change into your own.
3. **Check the name and the symbol.** Melange places the pins by their names: supplies on top, ground below, outputs on
   the right. Drag a pin in the picture to where you want it.
4. **Save and place it**, then click in the drawing.

The component is now a file in `Documents\Melange\Libraries`. It is there the next time you start Melange, you can send
it to a friend, and a circuit that uses it carries its own copy.

## Where to find a model

Look on the maker's page of the part for *SPICE model*, *Design files*, *Simulation models* or *Tools & software*, or
search the web for the part number and "spice model". The text has one of these two forms:

| The text has | It is | Melange makes |
|---|---|---|
| `.SUBCKT NAME pins…` down to `.ENDS` | a chip, or a detailed transistor | a new symbol with those pins |
| `.MODEL NAME NPN(…)` | a diode or transistor | a diode or transistor of that name, drawn as usual |

A file with several parts is fine: choose the one you want with the arrows below the text. What that part needs from the
rest of the file is copied with it.

## The symbol and the pins

| Column | What to put there |
|---|---|
| In the model | the pin's name in the SPICE text; it cannot be changed here |
| Shown as | what the symbol shows, best as in the datasheet: `IN+`, `MUTE` |
| Pin no. | the number on the package, so that you can build from the drawing; may stay empty |
| Where | the side of the box; click for the next side, or drag the pin in the picture |

**Op-amp** draws a triangle, for parts with two inputs and an output (3 pins), or those and two supplies (5 pins).
**Arrange by name** puts every pin back where its name says.

## Changing a part that is there already

Right-click a chip, diode or transistor in the drawing and choose **Edit as my own component…**. Its model opens under a
new name (`TL072_mine`), so the original stays as it is. After saving, the part you started from uses your version.

The same entry opens a component you made before. Saving it under the same name replaces it, also where the open
drawing uses it (one Ctrl+Z takes that back); the version before stays beside it as `NAME.lib.old`.

## When it does not work

| Melange says | What to do |
|---|---|
| There is no .SUBCKT and no .MODEL line in this text | It is not the model: a web page or a test circuit was copied. Look for the `.lib`, `.mod` or `.sub` file |
| … has no .ENDS line | The end is missing: copy the text again, to the last line |
| This model is encrypted | Only the maker's own program can read it. Ask the maker for an open one, or use a similar part |
| … is not supported | The model uses something Melange does not have. An older or simpler "PSpice" or "macro" model of the part often works |

*Good to know* under the text lists what Melange reads differently from what is written; the part still works.

A model is only as good as its author made it. Many leave out noise, temperature or what happens in an overload, so
compare the part with its datasheet in a small test circuit before you rely on it.

## A complete example: the LM3886

`lib\LM3886.lib` is a model of Texas Instruments' LM3886 audio power amplifier, written from the figures of its
datasheet. At the top it says which figure came from which page, what is a guess, and what is left out. Open it with
**Open a file…** to see how such a model is built:

![The LM3886 in the component window](images/component-lm3886.png)

| Figure | Datasheet, typical | The model |
|---|---|---|
| Output power, ±28 V, 4 Ω and 8 Ω | 68 W, 38 W | within 5 % |
| Slew rate | 19 V/µs | within 10 % |
| Output dropout at 100 mA | 1.6 V to V+, 2.5 V to V− | within 0.1 V |
| Output current limit | 11.5 A | within 0.6 A |
| Supply current without a signal | 50 mA | within 2 mA |
| Mute | plays when more than 0.5 mA flows out of pin 8 | the same |
| Too little supply | off when V− is less than 9 V below ground | off at ±6 V |

These are checked by a test at every build. Not in the model: noise, distortion below clipping, input offset, supply
ripple, heat and the chip's own protection against overheating.

The circuit is the example [LM3886 power amplifier with mute](examples.md#lm3886-power-amplifier-with-mute).

## The file

It is ordinary SPICE text that other simulators read as well. One line is Melange's own, a comment to the others, and
says how the part is drawn, its pins in the order of the `.subckt` line:

```spice
* Audio power amplifier, 68 W, with mute
.subckt LM3886 vp vn gnd mute inn inp out
*.drawing shape=box place=T0,B1,B0,L2,L1,L0,R0 labels=V+,V-,GND,MUTE,IN-,IN+,OUT numbers=1/5,4,7,8,9,10,3
```

`place` is the side (Left, Right, Top, Bottom) and the position on it from the top or the left, starting at 0;
`shape=opamp` draws the triangle. The line above `.subckt` is the description the part search shows.
