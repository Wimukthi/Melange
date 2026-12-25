# Fix a problem with an AI

[Documentation](../README.md) › [Working with an AI](../ai.md) › Fix a problem

Something is wrong with your circuit and you do not see what. An AI looks for the cause and proposes a repair. Melange
does the repair on a copy, runs both, and shows you what came of it. Your drawing changes only when you say so.

You need an AI that is set up (Settings › AI).

![The cause, the repair, and what the output reads before and after](../images/ai-fix.png)

## Asking

Open it in one of these ways:

- **AI › Fix a problem…** in the menu.
- The overview on the right, when Melange itself has found something wrong.
- A right click on a warning or an error in the **Messages** tab, then **Fix it with the AI…**

The page lists what Melange sees: a missing ground, a pin that is connected to nothing, a circuit that cannot be
computed, an analysis that failed, and in [Real mode](../real-parts.md) parts over their rating or burnt. Pick one, or all of them.

When none of these is it, pick **Something else is wrong** and say it in your own words and in any language: what
happens, and what should happen. "The output is far too small, it should be about 5 V" is better than "it does not work".

**Find out why** asks. Before the first question Melange shows where it is sent and asks for your yes. One press sends two
questions at most: the second one only when Melange tried the first repair and it did not work.

## The answer

| On the page | Meaning |
|---|---|
| **What the AI says** | the cause, and the steps of the repair in words |
| **The repair** | what Melange would really change; *Left out* are lines that cannot be done, with the reason |
| **Melange tried it** | what is *Gone*, *Still there* or *New*, and what the probes read *Before* and *After* |

The words are the AI's, and it can be mistaken. The part below **Melange tried it** is not: it comes from the simulation.
When you described the problem yourself, Melange cannot know whether it is solved. Compare the readings then. A probe at
the place that matters, put there before you ask, helps you and the AI.

- **Make this repair** changes your drawing. One Undo (**Ctrl+Z**) takes all of it back. It is called **Make it anyway**
  when the trial shows that something is still wrong.
- **Show me where** selects the parts it is about. **Esc** goes back to the answer.
- **Not this one, think again** asks for another repair and tells the AI what came of this one.
- **Another problem** goes back to the start.

When nothing is wrong, or the AI cannot tell, it says so and there is no button for a repair.

If you change the circuit after asking, the answer may no longer fit, so the repair cannot be made. Undo your change, or ask again.

## The lines of a repair

The AI writes its repair in lines that Melange reads. It can do nothing else to your circuit.

| Line | What it does |
|---|---|
| `SET R1 value = 4.7k` | changes a setting of a part |
| `GROUND V1.b` | connects a pin to ground |
| `CONNECT R1.b to Q1.base` | connects two pins, or a pin and a net |
| `DISCONNECT C1.a` | takes one pin off everything it is connected to |
| `ADD R 10k between U1.out and U1.in-` | puts in a new R, C, L, D, V or I |
| `INSERT R 330 at D1.anode` | puts a new R, C or L in series with a pin |
| `REMOVE V2` | deletes a part |
| `SWAP D1`, `SWAP U1.in+ and U1.in-` | turns a part with two pins around, or lets two pins change places |
| `PROBE Q1.collector` | adds a probe |

A new part goes to a free place near its pins. Where no short wire fits, two net labels of the same name connect it.
At most 24 lines are done.

What the AI is told is in `lib/AI fix.txt` beside Melange: a text file that you can read and change.
