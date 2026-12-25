# Ask about this circuit

[Documentation](../README.md) › [Working with an AI](../ai.md) › Ask about this circuit

A talk with an AI about the circuit on the sheet: how it works, what a part is for, why the output looks as it does,
what to change. The AI gets the circuit itself, with every part, its connections and values, and what the probes read
right now, so there is no need to describe anything.

You need an AI that is set up: a service on the internet with your own key, or a model that runs on your computer. See
**[Settings](../settings.md)**, page **AI**.

![The answer in the right panel, with the parts it names and a value to try](../images/ai-ask.png)

## Asking

1. Open **AI › Ask about this circuit…**, or click the same line in the overview on the right (when nothing is selected).
2. Click the box **Your question**, write, and press Enter. Any language will do. Or press one of the ready questions:
   **How does it work?**, **What should I try?**, **What limits it?**
3. The page says what would be sent and to whom, with an estimate of the price where one is known. Press **Send it**.
   **Send, and stop asking me** sends the next questions without this step, until you close Melange. A model on your own
   computer is asked at once.

**About one part:** select it first, then open the page. The first button is then *What does R3 do?*, and "this" in your
own question means that part.

The answer appears under the box, with your question above it. The next question goes on with the same talk: "and with
twice the load?" is enough. Older questions and answers move down, under **Before that**.

You can change the circuit during the talk. When it differs from the last question, the new one goes along with the next,
so the AI always speaks of the circuit as it is.

## With an answer you can

- **Find the parts it names.** The buttons under **Show on the drawing** (R1, C2 ...) select the part and bring it into
  view. Esc, or a click on an empty place, brings the answer back. Pressing Esc once more closes the page; the talk is still
  there when you open it again.
- **Try the values it proposes.** Under **Values to try** you see each change, from what to what. Melange simulates the
  circuit with them in the background and shows what the probes read **now** and what they would read **then**: these are
  Melange's numbers, not the AI's. **Try these values** puts them all into the circuit in one step; Ctrl+Z takes them back.
  A change that cannot be made (a part that is not there, a value that makes no sense) is named with the reason.
- **Keep it as the description.** After *How does it work?*, the answer, shortened to a few sentences, can become the
  circuit's description. It is saved with the circuit and shown in the overview. Ctrl+Z takes it back.
- **Copy the talk** to paste it into a message or a document.
- **Start a new talk.** The AI then knows nothing of the old one. Opening another circuit does the same.

When there was no answer (the service was not reached, you pressed **Stop**, or you did not send it), your question stays:
**Ask it again** sends it once more, and a click on the box lets you change it first.

## Good to know

- **An AI can be wrong.** It reasons well about common circuits and slips in the arithmetic of unusual ones. What the scope
  shows is what counts, and **Values to try** shows it before you change anything.
- **Put probes where it matters.** The AI is told what the probes show, not every waveform in the circuit. A probe on the
  output, and one on the input, make its answers much better.
- **What is sent:** your question, the talk so far (at most the last eight questions), and the circuit: its title,
  description, parts, connections, values, readings and problems. No file names and nothing else from your computer.
- **The AI's instructions are a file,** `lib\AI ask.txt` beside the program. You can read and change it, for instance to
  get longer answers.
