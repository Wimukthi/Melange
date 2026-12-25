# Draw a circuit from words

[Documentation](../README.md) › [Working with an AI](../ai.md) › Draw a circuit from words

Say what you want ("a blinker with two transistors and an LED"), and an AI designs the circuit. Melange draws it, runs
it out of sight and measures it. You see the result before anything is opened, and nothing touches your drawing until
you press a button.

You need an AI that is set up in the settings: a service with a key, or a model on your own PC.

![A blinker drawn from a sentence, open and running](../images/ai-draw.png)

## Asking for a circuit

1. Choose **AI › Draw a circuit from words…**.
2. Click the box under **What should it do?** and describe the circuit, in any language. Click an example if you want a
   start. Voltages, frequencies and part names help: "for 12 V", "about once a second", "with an NE555".
3. Under **Build it**, choose **Simple** for few parts and an easy circuit, or **As an engineer would** for one with
   proper bias, protection and decoupling.
4. Press **Draw it**. With a service on the internet, the page says first who gets the question and asks you to agree.

What is sent is your wish and a list of the parts that Melange has. The drawing on your sheet is not sent.

## What Melange does with the answer

The AI answers with a netlist: the circuit as a list of parts. Melange checks every line, draws the circuit and runs it
in the background until its values settle, for a few seconds at most. The AI has also said what it expects at the probes, and Melange compares.

If the circuit cannot be read, does not run, or does something else than expected, the reasons go back to the AI by
themselves. That makes **at most three questions** for one wish, and each costs about the same at a paid service. The
page shows which question is under way. **Stop** ends it; a question that was already sent may still be charged.
An answer can take from ten seconds to two minutes.

## Looking at the result

The page shows a small picture, what the circuit does, how many parts it has, and:

- **Measured by Melange**: the voltages and currents at the probes. These come from the simulation, not from the AI.
- What is not as the AI expected, if anything. The circuit can still be opened.
- A line that says so when the values are only approximate: the circuit had not settled when Melange stopped measuring,
  or it changes very fast for its time base.
- **Guessed, or left out**: what the AI assumed, and which models Melange took from its library.

"It runs, and does what was expected" means that the values are close to those the AI named. It does not prove that the
design is good or safe to build: check ratings, and take care with mains voltage.

## Taking it

- **Open it as a new circuit** opens it with its probes and time base set. If your drawing has changes that are not
  saved, Melange asks about them first. The new circuit is not saved yet.
- **Add it to this drawing** puts it in a free place beside your circuit. Parts and nets whose names are already used get
  new ones, so the two are not connected by accident. One undo takes it away again.
- **Change it**: write what should be different ("make it 24 V", "twice as fast", "fewer parts") and press **Draw it
  changed**. The AI gets its own circuit back with your words. Changes that you made by hand after opening are not sent.

Some circuits have capacitors that need a long time to charge. Melange then gives them a start voltage, so that you see
the circuit in normal running at once; the notes say so. To watch it start up, set the start voltages (**ic**) to 0.

## When it does not work out

- Ask for something smaller, or name the parts: "an amplifier with one BC547".
- Give the numbers that matter: supply, frequency, load.
- A circuit has at most 90 parts, and only parts that Melange knows. The AI is told to take the closest one and say so.
- Large circuits come out correct but not always pretty. Move the parts as you like; their wires come along.

What the AI is told is in the file `AI draw.txt` in Melange's `lib` folder. You can change it.
