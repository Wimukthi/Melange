# Reach a goal

[Documentation](../README.md) › [Working with an AI](../ai.md) › Reach a goal

*Cut off at 2 kHz. Blink once a second. 3.3 V at the output with 1 A.* You say what the circuit should do, an AI proposes
values, and Melange measures whether they do it. If they miss, the AI gets the measured numbers and tries again. What counts
is always Melange's measurement, not what the AI says.

You need an AI that is set up (**Settings › AI**) and a circuit that runs.

![The goal, the measured result and the values](../images/ai-goal.png)

## Finding values

1. Open **AI › Reach a goal**.
2. Click the box and type the goal. A number helps: *gain of 20*, *less than 50 mV of ripple at P1*. The box shows a few goals that
   fit your circuit; a click takes one.
3. Under **Parts that may change**, click the parts that must stay as they are. Sources stay unless you click them, because the
   input is usually given.
4. Press **Find values**.

Before anything is sent, the page says what goes to whom. One yes is for the whole search, at most 4 questions. **Stop** ends it
at any time and keeps the best values so far.

## Reading the result

Each part of the goal has a line with what is wanted, and below it the number as the circuit is drawn, the number with the new
values, and **reached** or **missed**. Look at the line itself: it shows how the AI understood you.

| Button | Does |
|---|---|
| **Use these values** | puts them into the circuit, in one undo step. The scope's time base changes along with them when the result needs it, and Ctrl+Z takes both back |
| **Nearest E12**, **Nearest E24** | rounds the changed resistors, capacitors and coils to values you can buy and measures again. No AI is asked. If the nearest ones miss, Melange tries the neighbour of one part at a time |
| **Exact** | back to the values as the AI gave them |
| **Let V2 change too** | shows when the goal needs a part that had to stay as it is |
| **Measure again** | shows when you changed the circuit in the meantime |

Not what you want? Type a wish under **Try something else**, such as *but keep C1*, and the AI looks for other values.

If this circuit cannot reach the goal, the page says why and shows the best that was found. A bridge rectifier without a
capacitor, for example, has ripple whatever its resistor is.

## What Melange can measure

| | |
|---|---|
| Once the circuit has settled | mean, minimum, maximum, peak to peak, RMS, frequency, period, duty, high and low time, rise and fall time |
| Just after switching on | maximum, minimum, overshoot, rise time, frequency, and the time until it stays within 2 % |
| Over frequency | gain, phase, cutoff (3 dB down), both ends of a band, bandwidth, the strongest frequency and its gain |

It measures at a probe, at any net, or the current through a part. For a slow circuit it simulates longer, until the numbers stop
changing, for about ten seconds of computing at most; if they still move then, a note says so.

A gain is measured with a very small signal. When the source in the drawing is a sine at that frequency, Melange also looks at the
live wave: if that is clipped, the goal counts as missed.

Good to know:

- When the AI changes a setting of a transistor, diode or op-amp, a note says so: you would need another part.
- The measurement uses the drawing as it is, ideal or real. It does not try the tolerances; for that, see
  [Monte Carlo and worst case](../analyses.md#tolerances-monte-carlo-and-worst-case).
- It does not measure a delay between two probes, noise or efficiency.
- What the AI is told is in the file `lib\AI goal.txt`, which you can change.
