# Write it for me

[Documentation](../README.md) › [Working with an AI](../ai.md) › Write it for me

Some things in Melange are typed in a language of their own: a formula on the scope, the C program of a microcontroller, the
expression of a source B, the corners of a waveform. You can say in your own words what you want instead. The AI you have
[set up](../settings.md#ai) writes the text, Melange tries it out, and you decide whether to use it.

![A program for the microcontroller, and what it does on a copy of the circuit](../images/ai-write.png)

## How to

1. **Click the part it is for**, then open **AI › Write a formula or program…**. A microcontroller gets a program, a source B an
   expression, a source V or I a waveform. With nothing selected it is a formula for the scope. The buttons at the top of the
   page change that, and choose the part when there are several.
2. Click the box **What it should do** and say it. Examples to pick from appear beside it.
3. Press **Write it**. Before anything leaves your computer, Melange shows where it goes and asks for your yes.
4. Look at what came back: the text, a sentence on what it does, and under **What Melange measured** what it really gives.
5. Press **Use it**, or say what should be different under **Not quite right?** and press **Change it**.

Shorter ways to the same page: a right click on a microcontroller or a source B, and **Write it for me** on the page of a new
formula (**+ Add › Math…**).

| What to write | Say, for example | Where it goes |
|---|---|---|
| **Formula** | the power in R1; the difference of P1 and P2 in dB | a new trace on the scope |
| **Program** | blink the LED at pin 9 while the button at pin 2 is pressed | the microcontroller's program, in C |
| **Expression** | a rectified 50 Hz sine of 10 V that fades within 100 ms | the source B's Expression |
| **Waveform** | ramp to 5 V in 2 ms, hold 3 ms, then drop to 0 | the source's Points; its waveform becomes PWL |

Say the numbers that matter: volts, times, how often, which pin, which probe.

## What Melange checks

- **It must read.** The text goes through the same reader as one you type, a program through the same C compiler.
- **It must run.** A program, an expression or a waveform is put into a copy of your circuit, which runs from its start. You see what
  the part gives and what your probes show, and what they showed before.
- **A formula** is worked out on what the scope shows now: its lowest, highest and mean value.

If the text does not read or stops the simulation, Melange tells the AI why, by itself. That makes up to **three questions** for one
wish; your yes covers all three, and each costs about as much as the first. **Stop** ends it at any time.

Melange cannot know whether it is what you *meant*. Compare the numbers with your wish: a lamp that should blink twice a second
reads 2 Hz. When a program waits for an input that is connected to nothing, the page says so.

## Good to know

- Your circuit changes only when you press **Use it**, and **Ctrl+Z** takes that back in one step. A formula is removed on its own page.
- The AI is told which chip it is, which pins it has and what is connected to them. A program it wrote opens in the
  [program editor](../microcontrollers.md#the-program-editor) like your own.
- A formula and an expression know only the present moment. An average, an RMS value or a frequency is a job for **Measure**; the AI
  says so instead of writing something wrong.
- A formula can only use what is on the scope. Put a probe where you need one.
- Small and cheap models do well with short wishes. Ask for one thing, then **Change it** step by step.

**What is sent:** your words, and the circuit's parts, values and readings. No file names, and nothing else about you.

The words the AI gets are a file, `lib\AI write.txt` beside `Melange.exe`, with a description of each language. You can change it.

The languages themselves: [formulas](../live-simulation.md#math-and-fft), [programs](../microcontrollers.md#what-a-program-can-use),
[sources](../parts.md).
