# Making your own component

[Documentation](README.md) › Making your own component

Is the part you need not in the library? There are four ways to make it, and the result is a part like any other: found by
the part search, placed with a click, simulated live.

- **From its datasheet**: say what it is, an op-amp, a transistor, a logic chip, and copy a few figures from the datasheet.
  Melange writes the model and measures whether it does what the datasheet says.
- **With an AI chat**: Claude, ChatGPT, Gemini or any other reads the datasheet and fills in the same form for you.
- **From a drawing**: draw what is inside it, or select parts you have drawn already, and make them one part.
- **From a SPICE model**: a short text that says how the part behaves. Most makers offer it for free on the part's web page.

Is there a SPICE model from the maker? It is usually the more exact way. Is there none, or does it not work? Use the datasheet.
A circuit of your own that you use again and again is best made from its drawing.

## From its datasheet

1. Open the window: **New part…** in the palette under *Analog ICs*, or **Edit › New component…**.
2. **Choose what it is.** Point at a button to read what it is for.

   ![The kinds of components to choose from](images/component-kinds.png)

3. **Enter what you find in the datasheet**, in the unit shown. Point at a line and the text below says what the datasheet
   calls it and where it usually is. `500k` or `500 kHz` works in a box for MHz too. Take the *typical* column.
   What you do not find you can leave empty: the dim number, typical of such parts, is used then.
4. **Look at the column The model.** After each change Melange builds small test circuits around the part, measures it and
   shows what came out: ✓ when it fits, ✗ when it does not. Point at a number there to read how it is measured.
5. **Name it** and press **Save and place it**.

![An op-amp made from eight figures of its datasheet, each measured on the model](images/component-values.png)

**Page** is for the page of the datasheet a value comes from. It may stay empty; it helps when you or somebody else checks
the part later. **Tab** goes to the next value.

A ✗ means that the values do not go together in one model, mostly because one of them is still a typical value that does
not suit this part. When values contradict each other, the window says which, and what to enter: an op-amp for 2.5 V, for example,
needs its own *Output stops below V+ by*.

| What it is | What the model leaves out |
|---|---|
| Op-amp | supply and common-mode rejection, the allowed input range, current noise, distortion |
| Comparator | hysteresis, the allowed input range, a delay that changes with the overdrive |
| Voltage regulator, Adjustable regulator | start-up, stability with the output capacitor, ripple rejection |
| Diode | leakage below the breakdown, soft or hard recovery |
| Zener diode, LED | temperature; the light of the LED |
| Transistor | storage time, low gain at very small currents, breakdown |
| MOSFET | avalanche energy, gate charge as a value of its own, leakage |
| Logic chip | outputs that can be switched off (three-state), setup and hold times, a delay that differs between outputs or with the supply |
| Optocoupler | a ratio that changes with the LED current, the base pin |

None of them gets warm, and the window shows the list of the kind you chose. When such a thing matters in your circuit,
look for the maker's SPICE model.

**A SPICE model** at the top shows the text Melange wrote. You can change it there; the values are then no longer
what makes the part, and **Its datasheet** makes the model from them again.

## With an AI chat

You need a chat that can read a file, and the datasheet as a PDF. Melange itself sends nothing: only what you paste goes to the chat.
Without copying and pasting it goes [with an AI service or a model on your PC](#with-an-ai-service-or-a-model-on-your-pc).

![The page for an AI chat: name the part, copy the question, paste the answer](images/component-ask.png)

1. Open **New part…** and choose **An AI**. *Who reads the datasheet?* says **Any AI chat**.
2. Type the **part number**.
3. Press **Copy the question**. Paste it into the chat (Ctrl+V), attach the datasheet and send it.
4. Copy the chat's whole answer, come back to Melange and press **Paste the answer** (Ctrl+V).
5. **Look at the values**, then name the part and press **Save and place it**.

The answer is now in the same form you would fill in by hand, with the page of the datasheet for each value, and Melange has measured the
model against it.

![The filled-in form: pages for the values, and a red mark where the AI guessed](images/component-guess.png)

**An AI can misread a datasheet.** The ✓ says that the model does what the form says, not that the form says what the datasheet does.
So look up the values that matter for your circuit on the page given. A value the AI could not find has a red **guess** in place of
the page; put in a better one, and the mark goes.

**When something is not right**, the page *An AI* says what: a value that cannot be read, two that contradict each other, one
the model does not reach. Press **Copy a correction**, paste it into the same chat, and paste the new answer here.

**When the part is none of the kinds**, the AI writes a SPICE model instead. Melange reads it and shows its symbol, but there are
no automatic checks for it: try the part in a small circuit first.

The wording of the question is a file, `lib\AI question.txt` beside `Melange.exe`. The kinds in it are always those Melange has, your
own included.

## With an AI service, or a model on your PC

Melange can ask by itself, and put the answer into the form. Choose under *Who reads the datasheet?*:

| | Needs | Good to know |
|---|---|---|
| **Claude Opus 5.6**, **Claude Sonnet 5.6** | a key of your own from [platform.claude.com](https://platform.claude.com), and credit there | sees the PDF as it is, with tables and graphs. A subscription to the Claude chat app is another thing than this key |
| **A model on this PC** | a program such as llama.cpp, LM Studio or Ollama with its server running | nothing leaves the computer, and it costs nothing. It gets the text of the PDF without the graphs, and small models make more mistakes |

![Before anything is sent: which file, where it goes, and about what it costs](images/component-service.png)

1. Type the **part number** and press **Choose the PDF…**.
2. For a service, click the key box and paste **your key**, once. For your own model, enter **where the server is**; its program shows the address.
3. Press **Ask**. For a service, Melange first shows what it would send, where to, and about what it costs. Nothing goes out before you press **Yes, send it**.
4. The answer takes a minute or two, on your own PC perhaps longer. **Stop** breaks it off. You can close the window and go on working.
5. **Look at the values**, as with a chat, then press **Save and place it**.

When something is not right yet, **Ask to correct it** sends the datasheet again, with what is wrong. That costs about as much as the first time, and
Melange asks again before it sends.

**What is sent:** the PDF you chose and the question, nothing else about you or your circuit. The key goes only to the address it was
entered for, over an encrypted connection, and [Windows keeps it](settings.md#keys-of-ai-services), not a file of Melange's.

Anthropic keeps what is sent to Claude Opus 5.6 for 30 days. If a Claude model declines a question, Anthropic may let another Claude model answer it.

**Other services** can be added in a text file: copy `lib\AI services.txt`, which explains its lines, to `Documents\Melange\AI services.txt` and change it there. Any
service that speaks *chat completions* will do; it gets the text of the PDF.

## A logic chip

Choose **Logic chip** for anything digital: a gate, a decoder, a flip-flop, a counter, a shift register. Four lines say
what it does, and **Start from an example** fills them in for you to change: eight chips, from an inverter to a counter.

![A decoder made as a logic chip: pins, a line for each output, the function table and the figures](images/component-logic.png)

| Line | What to enter |
|---|---|
| Inputs, Outputs | the names of the pins, with spaces between: `CLK D CLR`. Leave the supply pins out; the chip gets VCC and GND by itself |
| What it does | a line for each output, as below |
| Function table | rows of the table in the datasheet, to test the chip with |

**What it does** reads like the sentences of a datasheet. The box grows while you type in it; Esc or a click beside it ends that.

| You want | You write |
|---|---|
| and, or, not | `Y = A && B`, `Y = A \|\| B`, `Y = !A` |
| exclusive or | `Y = A != B` |
| take D over when the clock rises | `if (rise(CLK)) Q = D` |
| ... when it falls | `if (fall(CLK)) Q = D` |
| a clear input that is active when low | `if (!CLR) Q = 0`, after the line with the clock |
| count to 10 and start again | `if (rise(CLK)) n = mod(n + 1, 10)` |
| the bits of that number | `Q0 = bit(n, 0)`, `Q1 = bit(n, 1)` |

A name that is not a pin, such as `n`, keeps a number from one change to the next. It starts at 0.

**Function table**: one row a line, the inputs in their order, `=`, then what the outputs must be.

| Sign | Means |
|---|---|
| `0` `1`, or `L` `H` | low and high |
| `X` | an input: either, both are tried. An output: not looked at |
| `^` `v` | the input rises or falls in this row, after the others are set |

The rows are run one after another, so a counter's table is simply what it shows after each clock. Next to the box stands how
many rows come out right, `5 of 5`, and below which one does not. For a chip without a clock and with up to 4 inputs you can leave the
table empty: the box then shows the chip's own table for you to compare.

The rest are figures of the datasheet. The delay counts from the input that changes to the slowest output halfway.

## From a drawing

![A sheet with five ports becomes a part with five pins](images/component-drawing.png)

**From parts you have drawn already:** select them, right-click and choose **Make a component of these…**. Every wire that leads
out of the selection becomes a pin. A right-click on a sheet's block has **Make a component of it…**.

**From the start:**

1. Draw what is inside the part, on a sheet of its own (**Edit › New sheet**) or in the main drawing.
2. Put a **port** (key **Z**) on every wire that is to be a pin, named as the datasheet names it. A port that points left becomes a
   pin on the left, and so on.
3. Open **New part…**, choose **A drawing**, then the drawing.
4. **Name it** and press **Save and place it**.

A ground pin needs a port too. A ground symbol inside the part ties that point to the circuit's ground, wherever the part is used.

The drawing stays as it is, and the part no longer depends on it: change the drawing, and make the part again under the same name.
Every kind of part may be in it, digital ones as well. A part with gates, flip-flops, clocks or microcontrollers inside can
only be used in Melange; one without them is ordinary SPICE text.

What is the difference to a [sheet](drawing.md#sheets-hierarchy)? A sheet belongs to one drawing and you can look into it while it runs. A
component is in the part search of every drawing.

## From a SPICE model

![The New component window with a model pasted, its name, its symbol and its pins](images/component.png)

1. Open the window: **New part…** in the palette under *Analog ICs*, or **Edit › New component…**. When the part search
   (Ctrl+F) does not find what you typed, its last row, **New component…**, opens it with that name filled in.
2. **Give it the model.** Choose **A SPICE model**, copy the text from the maker's page and press **Paste it** (Ctrl+V), or press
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

The same entry opens a component you made before, with its datasheet values when it was made from them. Saving it under the same name replaces it, also where the open
drawing uses it (one Ctrl+Z takes that back); the version before stays beside it as `NAME.lib.old`.

## When it does not work

| Melange says | What to do |
|---|---|
| That is the question | The clipboard still has the question. Copy the chat's answer first |
| There is no filled-in form in this text | Copy the whole answer, from MELANGE COMPONENT to END. If the chat asked for the datasheet, attach it |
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

It is ordinary SPICE text that other simulators read as well, unless there are digital parts in it. One line is Melange's own, a comment to the others, and
says how the part is drawn, its pins in the order of the `.subckt` line:

```spice
* Audio power amplifier, 68 W, with mute
.subckt LM3886 vp vn gnd mute inn inp out
*.drawing shape=box place=T0,B1,B0,L2,L1,L0,R0 labels=V+,V-,GND,MUTE,IN-,IN+,OUT numbers=1/5,4,7,8,9,10,3
```

`place` is the side (Left, Right, Top, Bottom) and the position on it from the top or the left, starting at 0;
`shape=opamp` draws the triangle. The line above `.subckt` is the description the part search shows.

A component made from its datasheet keeps the values at the top of its file, with the page or the word *guess* or *typical* for each.

## A kind of your own

What the window asks, the model and the measurements are not part of the program: each kind is a text file in the folder
`kinds` beside `Melange.exe`. To add one, copy the file that is nearest to `Documents\Melange\Kinds`, change it and start
Melange again. A file there with the same `name=` as one of Melange's replaces it.

```ini
[Kind]
name=Thermistor
about=An NTC resistor at a fixed temperature.
order=80
note=NTC, {r25}
missing=everything but its resistance

[Value r25]
ask=Resistance at 25 °C
unit=kΩ
typical=10
range=0.001..10000
look="Zero-power resistance" (R25), in the first table.

[Model]
.subckt NAME a b
R1 a b {r25}
.ends NAME

[Check r25]
how=The voltage at 1 µA.
within=1%
I1 0 a 1u
X1 a 0 NAME
.dc I1 1u 1u 1
.meas dc v MAX v(a)
.meas dc result PARAM='v/1u'
```

| Section | What is in it |
|---|---|
| `[Kind]` | `name`, `about` (the tip of its button), `order` (its place in the list), `note` (the description it gives the part), `missing` (what the model leaves out), and `must=a > b; Sentence` (or `a > b + c`) for values that have to be in that order |
| `[Value key]` | one line of the form: `ask`, `unit`, `typical`, `range`, `look` (where to find it). `choices=NPN:1, PNP:-1` makes a list instead of a box; `text=names`, `text=program` or `text=table` a box for words, `lines` high |
| `[Model]` | the SPICE text of a part called `NAME`. Every value is a parameter, in V, A, s, Hz, F and Ω whatever its unit in the form: `{r25}` is 10000 here. `[key]` in square brackets is the word of a choice |
| `[Example name]` | what **Start from an example** fills in: `key=value` for each, ` \ ` between the lines of a text |
| `[Check key]` | how that value is measured: a circuit with the part in it, an analysis and `.meas … result`. `within=5% 0.1` allows 5 % or 0.1 of its unit, whichever is more |

`kinds\Logic chip.txt` shows how a kind with pins of the person's own choice is made.

A mistake in such a file is written in the **Messages** tab, with its line, and the kind is left out.
