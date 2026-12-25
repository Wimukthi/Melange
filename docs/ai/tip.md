# Teach Melange a tip

[Documentation](../README.md) › [Working with an AI](../ai.md) › Teach Melange a tip

The [drawing assistant](../assistant.md) works from rules, without an AI. Here an AI writes a new rule for it from your words. Once you keep
it, the tip belongs to Melange: it works at once, offline and for free, in every circuit you draw.

![A new tip, and what Melange found when it tried it](../images/ai-tip.png)

## How to

1. Draw the case the tip is for, if you can. Then Melange can show it at work.
2. Open **AI › Teach Melange a tip…**, click the box and say what Melange should know. Examples appear beside it:
   - a warning: *warn when an LED gets more than 20 mA*
   - an explanation: *explain a resistor and a capacitor in series across a switch*
   - a suggestion: *after a bridge rectifier suggest a 1000u capacitor*
3. Press **Write the tip**. Before anything leaves your computer, Melange shows where it goes and asks for your yes.
4. Read what came back and what **Melange found**.
5. Press **Keep this tip**, or say what should be different and press **Change it**.

## What Melange checks

- **It must read**, as every rule in the files does, and have a name that is not taken.
- **It must not cry wolf.** The rule runs on all of Melange's examples. If it marks a part of a good circuit, it is refused.
- **Its fixes must help.** Each is tried on a copy of your circuit: the trouble must be gone and nothing new wrong.

When something fails, Melange tells the AI why, by itself: up to **three questions** for one wish, and your yes covers all three.

**The words are not checked.** Only you can judge whether an explanation is true, and an AI can be wrong in a formula too. Read the tip
before you keep it.

## Good to know

- When your sheet does not have the case, the page says that it finds nothing there. The tip may still be right, but nobody has seen it work.
- A kept tip is a text file in `Documents\Melange\Hints`. Change it with any editor; delete the file to take the tip away.
- The words the AI gets are a file, `lib\AI tip.txt` beside `Melange.exe`. You can change it.

**What is sent:** your words, the circuit's parts, values and readings, and the description of the rule language. No file names, and nothing else about you.
