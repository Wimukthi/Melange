# The drawing assistant

[Documentation](README.md) › The drawing assistant

While you draw, Melange looks over your shoulder the way a good code editor does: it suggests what comes next, underlines
what is wrong, and explains what each part is for. You can learn electronics by drawing.

**It needs no AI and no internet.** Everything it says comes from rules in text files beside the program, with your own numbers
put in, and the simulator tries its fixes before you see them. Nothing leaves your computer.

![An LED without a resistor: what is wrong, a fix that was tried, and why](images/assist-mark.png)

## Mistakes get a wavy line

A part with a wavy line below it has a problem: **red** for a mistake, **amber** for advice. Something that is only unfinished, such
as a loose pin, waits until you have stopped drawing for a few seconds.

1. **Click the light bulb** beside the part (or press **Ctrl+.**, for the part under the mouse, the selected one, or else the first that is marked).
2. Each fix shows what Melange measured with it on a copy of your circuit: *current through D1 2.3 A → 8.8 mA*. Rest on a fix
   to see it on the drawing.
3. **Click the fix.** Ctrl+Z takes it back in one step.

**Why?** explains the reason in two sentences and shows the formula with your numbers. **Leave it as it is here** hides this one
mark, **Never show this tip** turns the tip off for good.

## What comes next

Drag a wire from a part and let it go in an empty place (or click twice at its end). A list shows what people usually put there: a resistor for an LED, a capacitor to ground,
a switch, a probe. The chosen one is drawn faintly where it would go, with a value worked out for your supply.

![A wire pulled from a supply, and what can come next](images/assist-next.png)

| Key | Does |
|---|---|
| Up, Down | choose |
| Tab, Enter or a click | take it |
| Esc | take none, and go on with the wire |

With the mouse on any pin, **Ctrl+Space** asks for the same list.

## What does this part do?

Rest the mouse on a part. Melange names the small circuit it belongs to and says what the part does **here**, not in general: *R1 and
R2 divide 12 V to 4.95 V*. A right click has **What does it do here?**, which keeps the explanation open.

![What the capacitor C3 does in this amplifier](images/assist-hover.png)

## While you type a value

The box says what the value you are typing would do, before you press Enter: *D1 gets 7.2 mA*, or *the limit is 1.6 kHz*. It turns
red when the value would be a mistake.

## Ready-made blocks

Press **Ctrl+F** and type what you need instead of a part's name, with your numbers if you have some. Melange works out the values, takes ones that
shops sell, and says what they really give.

![Three filters for 1 kHz in the part search](images/assist-block.png)

| Type | You get |
|---|---|
| `divider 12V 5V` | two resistors that make 5 V from 12 V |
| `led 24V 5mA` | an LED with its resistor |
| `low-pass 1 kHz`, `high-pass 200 Hz`, `sallen-key 1 kHz` | a filter with that limit |
| `inverting 10`, `non-inverting 11` | an op-amp amplifier with that gain |
| `555 blinker 2 Hz`, `555 timer 5 s` | a 555 that blinks, or times once |
| `transistor blinker 1 Hz` | the same with two transistors |
| `npn switch`, `mosfet switch`, `relay` | a transistor that switches a load, with what protects it |
| `bridge 12V`, `half-wave`, `doubler` | a rectifier with its capacitor |
| `7805`, `lm317 9V`, `zener` | a steady supply |
| `integrator`, `summing`, `difference`, `follower`, `transistor amplifier`, `current source`, `delay`, `debounce` | what the name says |

Choose one, then click where it goes. On an empty sheet it brings a supply or a signal and a probe along, so it runs at once and the
scope is set for it. In a circuit of yours only the block itself is placed, for you to wire up. Ctrl+Z takes all of it back.

![A 555 blinker for 2 Hz, placed on an empty sheet](images/assist-blinker.png)

## How much help

**Edit › Settings › Editing › Help while drawing:**

| Level | What you see |
|---|---|
| **Learning** (at first) | everything, with the reasons. Once you have taken the same tip a few times, it becomes brief |
| **Normal** | the same without being asked for reasons: **Why?** shows them |
| **Quiet** | only the red marks, for real mistakes |

**Show every tip again**, on the same page, brings back what you turned off.

## If you want an AI too

With an AI [set up](ai.md), the cards get one more button: **Ask the AI…** It opens
[Ask about this circuit](ai/ask.md) with the question written, and shows what would be sent, and to whom, before anything is. Without a
click on it, the assistant never asks an AI.

An AI can also [write a new tip](ai/tip.md) for the assistant from your words.

## What it does not know

- It recognises common small circuits. A part in an unusual one is explained in general, or not at all.
- No mark does not mean no mistake. The [Messages](tour.md#bottom-panel) and the scope show what the circuit really does.
- Voltages in its tips come from batteries and steady sources, worked out by hand formulas. *Tested* stands only where the simulator ran.
- A fix is tried for a short moment of circuit time. Look at the scope afterwards.

## Your own tips and blocks

The rules are in `lib\Hints.txt` and the blocks in `lib\Blocks.txt`, beside `Melange.exe`. The head of each file explains how one is
written. Put your own into text files in these folders, which an update leaves alone:

- `Documents\Melange\Hints`
- `Documents\Melange\Blocks`

One with the name of a built-in one takes its place. Start Melange again to use them. A line that cannot be read is named in the Messages.

```
[my-pull-up]
name: Pull-up resistor
find: BATTERY s(p 0), R r(p a), SWITCH w(a 0)
about r: {r} holds this wire at {s.dc|V} until {w} is pressed
why: An input that is connected to nothing picks up noise. The resistor gives it a clear level.
```
