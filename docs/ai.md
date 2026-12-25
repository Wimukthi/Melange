# Working with an AI

[Documentation](README.md) › Working with an AI

Melange can put an AI to work on your circuit. You choose which one: a service on the internet with your own key, or a
model that runs on your computer. Nothing in Melange needs one; without it everything else works the same.

![An AI explains a part, and Melange tries the value it proposes](images/ai-ask.png)

## What it can do

All of it is in the **AI** menu, and in the overview on the right when nothing is selected.

| | You say | You get |
|---|---|---|
| **[Ask about this circuit](ai/ask.md)** | *Why is the output clipped?* | an answer about your circuit, with its parts and readings, and values to try |
| **[Fix a problem](ai/fix.md)** | *It should oscillate but does not* | the cause, and a repair that Melange has tried on a copy |
| **[Reach a goal](ai/goal.md)** | *3.3 V at the output with 1 A* | values, measured against the goal |
| **[Draw a circuit](ai/draw.md)** | *A blinker with two transistors and an LED* | a circuit, drawn and running |
| **[Write a formula or program](ai/write.md)** | *Blink the LED at pin 9 while the button at pin 2 is pressed* | a scope formula, a microcontroller's program in C, an expression or a waveform |
| **[Teach Melange a tip](ai/tip.md)** | *Warn when an LED gets more than 20 mA* | a new tip for the [drawing assistant](assistant.md), which works without an AI from then on |

The [drawing assistant](assistant.md) itself needs no AI. With one set up, its cards have a button **Ask the AI…**

An AI can also [fill in a new component from its datasheet](components.md#with-an-ai-service-or-a-model-on-your-pc).

## Setting one up

Open **AI › Set up the AI…**, choose a provider, paste your key and press **Test it**. That is all, and it is done once. See
[Settings](settings.md#ai) for each step, what it costs, and where the key is kept.

## The AI proposes, Melange measures, you decide

An AI can be wrong, and it sounds just as sure when it is. So the work is shared:

- **Melange tries it.** Values, repairs, circuits and programs run on a copy of your circuit first. The page shows what the
  probes read before and after: these numbers come from the simulation, not from the AI.
- **You take it, or not.** Your drawing changes only when you press the button, and one **Ctrl+Z** takes it all back.
- **The words are the AI's.** An explanation cannot be measured. Compare it with what the scope shows.

## What is sent

Before a question goes to a service on the internet, the page shows who gets it, about how much it is, and what it costs when
the price is known. **Send it** sends this one. **Send, and stop asking me** also sends the next ones to the same service, until you
close Melange. A model on your own computer is asked at once. Some features ask again by themselves when the first answer does not work; the page
says beforehand how many questions there can be, and **Stop** ends it.

A question has your words and the circuit: its title, description, notes, parts, connections, values and readings. File names and other files are
not sent. If a circuit must stay secret, use a model on your own computer.

## Changing what the AI is told

The instructions are text files in the `lib` folder beside `Melange.exe`: `AI about.txt` for all, and one each for `AI ask.txt`, `AI fix.txt`,
`AI goal.txt`, `AI draw.txt`, `AI write.txt` and `AI tip.txt`. You can read and change them. An update puts its own in their place, so keep a copy of yours.
