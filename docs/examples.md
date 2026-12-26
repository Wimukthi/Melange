# Examples

[Documentation](README.md) › Examples

120 circuits from all areas of electronics. Every example is an ordinary `.ohm` file in the `examples` folder, opened
from the examples browser: press **Ctrl+E**, or choose an area in the **Examples** menu. Each one runs live as soon as it
opens, and its description in the right panel says what to look at and what to change.

![The examples browser: areas on the left, a card with its drawing for each circuit](images/examples-browser.png)

Type to search all of them at once, by title, by what they are about or by a part in them: `amplifier`, `555`, `2N3904`.
The line below the cards says what the chosen circuit shows. The arrow keys choose, **Enter** or a click opens it, **Tab**
goes to the next area and **Esc** closes the browser.

To add your own, save `.ohm` files in `Documents\Melange\Examples`; they appear under *My examples*, or under a
group of their own in a subfolder. A file with the same name as a built-in example takes its place.

- [Coils and capacitors](#coils-and-capacitors): 5
- [LEDs and light](#leds-and-light): 9
- [Power supplies](#power-supplies): 13
- [Amplifiers and audio](#amplifiers-and-audio): 15
- [Op-amp circuits](#op-amp-circuits): 9
- [Filters](#filters): 9
- [Oscillators and timers](#oscillators-and-timers): 9
- [Digital logic](#digital-logic): 10
- [Sensors and measurement](#sensors-and-measurement): 6
- [Motors and switching](#motors-and-switching): 7
- [Radio and signals](#radio-and-signals): 8
- [Protection](#protection): 5
- [Microcontroller and control](#microcontroller-and-control): 15

## Coils and capacitors

### RC charging

![RC charging](images/examples/rc-charge.png)

A square wave charges and discharges the capacitor through the resistor - the probe shows the exponential curves. Change R1 or C1 to change the time constant.

File: `examples/01-Coils and capacitors/01-rc-charge.ohm`

### RLC ringing

![RLC ringing](images/examples/rlc-ringing.png)

Press Run: the 10 V step rings the series RLC circuit and the probe shows the damped oscillation on the capacitor. Change R1 to change the damping, or L1 and C1 the frequency.

File: `examples/01-Coils and capacitors/02-rlc-ringing.ohm`

### Stepping a value

![Stepping a value](images/examples/step-values.png)

The series RLC circuit with five values of R1 at once. Click a tab beside Live: the transient and the AC sweep each run once for 20, 50, 100, 200 and 500 Ohm. Below 200 Ohm the capacitor's voltage overshoots and the gain peaks; above it is slow. Choose an analysis to see its settings on the right, and change the list of values or step C1 instead.

File: `examples/01-Coils and capacitors/03-step-values.ohm`

### Tolerance spread

![Tolerance spread](images/examples/tolerance-spread.png)

Real mode with Real builds on: besides the real trace, the scope shows eight faint builds of the same circuit, each with R1 and C1 somewhere within their tolerances (1 % for the metal film resistor, 20 % for the electrolytic). The band they make is the spread a batch of real boards would have. Choose a C0G capacitor for C1 in its properties and the band narrows; the Ghosts button above the scope turns them off.

File: `examples/01-Coils and capacitors/04-tolerance-spread.ohm`

### Inductor saturation

![Inductor saturation](images/examples/saturation.png)

Real mode makes some parts nonlinear. The same 100 uH twice, each fed through 1 Ohm from a 5 V pulse: L2 has an air core and its current (P3) rises along the usual exponential curve. L1 is a ferrite power inductor that saturates at 1 A: past that its inductance collapses and its current (P2) shoots up, as a switching supply's inductor does when it is too small. Real mode also makes ceramic capacitors lose capacitance with DC bias and bench supplies limit their current.

File: `examples/01-Coils and capacitors/05-saturation.ohm`

## LEDs and light

### An LED and its resistor

![An LED and its resistor](images/examples/led-resistor.png)

The first circuit of every hobbyist: a 9 V battery, a switch and an LED that shines. The LED keeps about 1.9 V, R1 takes the other 7.1 V and so sets the current: 7.1 V / 470 Ohm = 15 mA (P1). Click the switch S1 and press Space on the keyboard, or change R1 to 2k: the light gets dimmer.

File: `examples/02-LEDs and light/01-led-resistor.ohm`

### LEDs in five colours

![LEDs in five colours](images/examples/led-colours.png)

Every colour of LED keeps another voltage: red about 1.9 V, blue and white about 3 V. Each one has its own resistor on the same 5 V, chosen for 10 mA, so all five are equally bright. P1 to P3 are the voltages of red, green and blue. Change V1 to 3 V: red still glows, blue and white hardly do.

File: `examples/02-LEDs and light/02-led-colours.ohm`

### LED dimmer with PWM

![LED dimmer with PWM](images/examples/led-dimmer.png)

A dimmer that wastes no power: M1 switches the LED fully on and off 1000 times a second and the eye sees the average. Turn the knob X1: change its pos from 0.3 to 0.9 and the LED is on for longer (P1 is the gate, P2 the current of the LED). The brightness follows the duty, not the voltage.

File: `examples/02-LEDs and light/03-led-dimmer.ohm`

### Breathing LED

![Breathing LED](images/examples/breathing-led.png)

The soft light of a sleeping laptop. U1 is a slow oscillator; its capacitor C1 charges and discharges between two levels (P1), and Q1 passes that voltage on with enough current for the LED. P2 is the current of the LED, one breath takes about two seconds. Change C1 to breathe faster.

File: `examples/02-LEDs and light/04-breathing-led.ohm`

### Running light with a 555 and a CD4017

![Running light with a 555 and a CD4017](images/examples/led-chaser.png)

The 555 timer ticks about ten times a second (P1) and every tick moves the CD4017 one output further, so one LED after another lights up. The sixth output resets the counter and the light starts again. Only one LED is lit at a time, so one resistor serves all five. P2 and P3 are the first two outputs. Change C1 to change the speed: ten times smaller is ten times faster.

File: `examples/02-LEDs and light/05-led-chaser.ohm`

### Night light with a light sensor

![Night light with a light sensor](images/examples/night-light.png)

The lamp that turns itself on in the dark. X1 is a light-dependent resistor: in daylight it is small and holds the base of Q1 low; in the dark it grows and Q1 turns the LED on. Change lux of X1 from 5 (evening) to 100 (daylight) and watch the LED go out. P1 is the base voltage, P2 the current of the LED. R1 sets how dark it has to be.

File: `examples/02-LEDs and light/06-night-light.ohm`

### Constant current for a power LED

![Constant current for a power LED](images/examples/led-constant-current.png)

A power LED wants a steady current, not a steady voltage. R2 measures the current of D1; when its voltage reaches the 0.65 V of Q2's base, Q2 takes the drive of M1 away. The current settles at 0.65 V / 2.2 Ohm = 0.3 A (P1). Change V1 from 9 V to 14 V: the current hardly moves. P2 is the voltage at the drain, the rest that M1 turns into heat.

File: `examples/02-LEDs and light/07-led-constant-current.ohm`

### Optocoupler: a signal across a gap

![Optocoupler: a signal across a gap](images/examples/optocoupler.png)

The two sides of this circuit share no wire for the signal: the input lights a small LED inside X1 and a phototransistor on the other side sees it. That is how a 5 V computer talks safely to mains or motor circuits. P1 is the input, P2 the output, upside down and a little late. Change R2 to 10k: more swing is easy, but the edges get slower.

File: `examples/02-LEDs and light/08-optocoupler.ohm`

### Magic smoke

![Magic smoke](images/examples/magic-smoke.png)

Real mode: every part has its ratings. The red LED gets 90 mA through 33 Ohm, three times its 30 mA, and burns out after a moment; R2 takes 0.37 W in a 1/4 W resistor and glows. The Messages tab says what happened. Change R1 to 150 Ohm and choose Replace in D1's menu (or press Restart).

File: `examples/02-LEDs and light/09-magic-smoke.ohm`

## Power supplies

### Half-wave rectifier

![Half-wave rectifier](images/examples/half-wave.png)

The diode passes only the positive half-cycles: the probe shows the rectified voltage across R1. Change the source frequency or R1 to see what happens.

File: `examples/03-Power supplies/01-half-wave.ohm`

### Bridge rectifier

![Bridge rectifier](images/examples/bridge.png)

Four diodes steer both half-cycles through the load: the probe shows the rectified output. Change the source frequency or R1 to see the effect.

File: `examples/03-Power supplies/02-bridge.ohm`

### Zener regulator

![Zener regulator](images/examples/zener-regulator.png)

The simplest voltage regulator: the zener diode D1 lets just enough current through to hold about 5.2 V (P2), although the input swings between 10 V and 14 V (P1). R1 takes the difference. Change R2 to 200: the load now takes all the current there is, the zener gets none and the voltage falls.

File: `examples/03-Power supplies/03-zener-regulator.ohm`

### Mains supply with a 7805

![Mains supply with a 7805](images/examples/mains-supply.png)

The classic 5 V supply: the transformer brings 230 V down to 12 V, the bridge X2 turns both half-waves the same way round, C1 fills the gaps and the 7805 takes the ripple off. P1 is the voltage on C1 with its ripple, P2 the clean 5 V. Change C1 to 470u: the ripple grows until the regulator can no longer hold 5 V. Never build the mains side without someone who knows the rules for it.

File: `examples/03-Power supplies/04-mains-supply.ohm`

### Adjustable supply with the LM317

![Adjustable supply with the LM317](images/examples/lm317-adjustable.png)

The LM317 keeps 1.25 V between its output and its ADJ pin. That voltage sets the current of R1, and the same current through R2 lifts the output: 1.25 V x (1 + R2 / R1) + 50 uA x R2 = 9.1 V (P1). Change R2 between 240 and 2.2k to go from 2.5 V to 12.7 V. P2 is the ripple of the input.

File: `examples/03-Power supplies/05-lm317-adjustable.ohm`

### Voltage doubler

![Voltage doubler](images/examples/voltage-doubler.png)

Two diodes and two capacitors make a DC voltage twice as high as the peak of the AC. In the negative half-wave C1 charges through D1; in the positive half-wave it sits on top of the source and fills C2 through D2. From 10 V peak come 20 V less two diode drops (P2). Change R1 to 1k: a doubler gives little current, and the voltage sags.

File: `examples/03-Power supplies/06-voltage-doubler.ohm`

### Negative voltage from a 555

![Negative voltage from a 555](images/examples/negative-voltage.png)

An op-amp often needs a small negative supply. The 555 swings C2 up and down 57,000 times a second; D1 pins its upper end to ground, so the other end swings below ground and D2 collects that on C3. P1 is the output of the 555, P2 the negative voltage. Change R3 to 220 to see how little current such a pump gives.

File: `examples/03-Power supplies/07-negative-voltage.ohm`

### Flyback converter

![Flyback converter](images/examples/flyback.png)

The circuit inside most phone chargers. While M1 is on, the primary of X1 stores energy in its core; when M1 switches off, the secondary turns positive and hands that energy to C1 through D1. Input and output share no current path. The output is about 12 V x duty / (1 - duty) = 8 V (P2). Change the duty of V2 from 0.4 to 0.5. P1 is the drain of M1: 12 V plus the reflected output, and a spike that R2, C2 and D2 catch.

File: `examples/03-Power supplies/08-flyback.ohm`

### Linear regulator from parts

![Linear regulator from parts](images/examples/linear-regulator.png)

What is inside every regulator chip. U1 compares a part of the output with the steady 5.1 V of the zener D1 and drives Q1 until they agree: 5.1 V x (1 + R3 / R4) = 10.2 V (P2). The input swings from 14 V to 18 V (P1) and the output hardly notices. Q1 turns the difference into heat. Change R3 to 5k for 7.6 V.

File: `examples/03-Power supplies/09-linear-regulator.ohm`

### Solar panel: the point of most power

![Solar panel: the point of most power](images/examples/solar-cell.png)

A solar panel gives most of its power at one certain voltage. V1 slowly pulls the panel X1 from 0 V to 21 V: P1 is that voltage, P2 the current through V1 and P3 the power, 1 V for every watt. The power rises, peaks at 4.9 W near 17 V and falls away steeply. A solar charger hunts for that peak all day. Change sun of X1 to 0.5 for a cloudy sky.

File: `examples/03-Power supplies/10-solar-cell.ohm`

### Buck converter

![Buck converter](images/examples/buck.png)

The transistor switches the 12 V supply into the LC filter: the probe shows the smoothed output near 6 V. Change the duty or the frequency of V2 to see the output follow.

File: `examples/03-Power supplies/11-buck.ohm`

### Step-down supply with an LM2596

![Step-down supply with an LM2596](images/examples/lm2596.png)

A 12 V to 5 V supply with the LM2596-5, as in its datasheet: a coil, a diode and two capacitors. Watch it start: the output P1 rises with the chip's soft start, then holds 5 V while the load I1 jumps between 0.5 A and 2 A. P2 is the switch node, 150 kHz. Click L1 to see its current as a triangle. Double-click L1 or C2 to try other values, or V1 to change the input from 7 V to 40 V.

File: `examples/03-Power supplies/12-lm2596.ohm`

### Boost regulator, closed loop

![Boost regulator, closed loop](images/examples/boost-regulator.png)

A 12 V to 24 V boost converter that regulates itself: the error amplifier U1 compares the divided output with a reference that rises slowly (soft start), and the comparator U2 turns its output into a 50 kHz PWM signal against the triangle V3. Probe P1 is the output; change RLOAD and watch the loop hold 24 V.

File: `examples/03-Power supplies/13-boost-regulator.ohm`

## Amplifiers and audio

### Common-emitter amplifier

![Common-emitter amplifier](images/examples/ce-amp.png)

Q1 amplifies the small input signal: the probe shows the inverted, enlarged output. Change R3 to change the gain, or R1 and R2 to move the bias point.

File: `examples/04-Amplifiers and audio/01-ce-amp.ohm`

### Emitter follower

![Emitter follower](images/examples/emitter-follower.png)

This stage does not make a signal bigger, it makes it stronger. A source with 10k in series (R1) could never drive the 1k load R4: only a tenth would be left. Q1 passes the voltage on, nearly unchanged, with a current about 200 times larger. P1 is the signal, P2 the load, 0.65 V lower and just as big. Change R4 to 100 to see where even the follower gives in.

File: `examples/04-Amplifiers and audio/02-emitter-follower.ohm`

### Differential pair

![Differential pair](images/examples/differential-pair.png)

The input of every op-amp: Q1 and Q2 share the 1 mA of I1. What both bases have in common changes nothing; the smallest difference moves the current from one side to the other. V1 gives 10 mV to one side only, and the outputs P2 and P3 swing 0.87 V in opposite directions: a gain of 87 each. Change the amplitude of V1 to 100m and see the pair run into its limits.

File: `examples/04-Amplifiers and audio/03-differential-pair.ohm`

### Current mirror

![Current mirror](images/examples/current-mirror.png)

Q1 is wired as a diode: R1 sets its current, (12 V - 0.65 V) / 11k = 1 mA (P1). Q2 has the same base voltage, so it takes the same current, whatever its load (P2). Chips are full of these mirrors. Turn the load R2 from 1k to 5k: the current barely moves. At 20k it must fall, because 12 V cannot push 1 mA through it. The mirror gives a little more than it gets: Q2 has more volts across it.

File: `examples/04-Amplifiers and audio/04-current-mirror.ohm`

### JFET preamp for a guitar

![JFET preamp for a guitar](images/examples/jfet-preamp.png)

A guitar pickup must not be loaded, and the gate of a JFET takes no current at all: the input is R1, 1 megohm. R3 lifts the source, so the gate sits below it and M1 biases itself. The signal of 100 mV comes out nine times bigger and upside down (P2). C2 keeps the full gain; remove it and the gain drops, but the sound gets cleaner.

File: `examples/04-Amplifiers and audio/05-jfet-preamp.ohm`

### Tube preamp with a 12AX7

![Tube preamp with a 12AX7](images/examples/tube-preamp.png)

Half of a 12AX7, as in the first stage of nearly every guitar amplifier. The grid is held at 0 V by R1, the cathode current through R3 lifts the cathode to about 1.5 V, and that is the bias. A 200 mV signal comes out about 60 times larger (P2). Turn V1 up to 2 V and hear, or rather see, why tubes sound the way they do: one side rounds off long before the other. The 250 V in here are dangerous to touch.

File: `examples/04-Amplifiers and audio/06-tube-preamp.ohm`

### Microphone preamp

![Microphone preamp](images/examples/microphone-preamp.png)

An electret microphone needs a small supply through R1 and gives only a few millivolts (P1). U1 makes 48 times more of it: 1 + 47k / 1k (P2). R2 and R3 put the signal at half the supply, so one 5 V supply is enough, and C2 keeps that DC voltage from being amplified. Change R5 to 100k for a quieter speaker.

File: `examples/04-Amplifiers and audio/07-microphone-preamp.ohm`

### Bass and treble control

![Bass and treble control](images/examples/tone-control.png)

The tone control of a hi-fi amplifier (Baxandall). X1 is the bass knob, X2 the treble knob. In the middle (pos 0.5) the response is flat. It opens with the bass turned up and the treble turned down: look at the AC sweep, press Analyze. Then change pos of X1 and X2 between 0 and 1. The live scope shows a 100 Hz tone, raised by the bass knob.

File: `examples/04-Amplifiers and audio/08-tone-control.ohm`

### Push-pull stage and its crossover distortion

![Push-pull stage and its crossover distortion](images/examples/crossover-distortion.png)

Q1 drives the speaker in the upper half of the wave, Q2 in the lower half. Neither works until its base is 0.6 V away from its emitter, so around zero nobody works at all: P2 has a flat step at every crossing of zero. Small signals suffer most: change the amplitude of V1 from 3 to 1. The class-AB amplifier among the advanced examples shows the cure.

File: `examples/04-Amplifiers and audio/09-crossover-distortion.ohm`

### Guitar overdrive

![Guitar overdrive](images/examples/overdrive.png)

The heart of the famous green pedal. U1 would amplify the guitar 107 times, but D1 and D2 in its feedback conduct at about 0.5 V and squeeze every peak softly: the quiet end of a note stays clean, the loud start sings. P1 is the guitar, P2 the overdriven sound. Turn the amplitude of V1 from 100m down to 3m, as a fading string does, and watch the wave become round again.

File: `examples/04-Amplifiers and audio/10-overdrive.ohm`

### Three-channel mixer

![Three-channel mixer](images/examples/mixer.png)

A mixing desk in its smallest form. U1 holds its minus input at 0 V, so the three signals meet there without disturbing one another, and the output P2 is their sum, upside down. Each channel's own resistor sets how loud it is: 22k / 10k = 2.2 times. Change R2 to 100k and the second tone nearly disappears. P1 is that common point: it hardly moves.

File: `examples/04-Amplifiers and audio/11-mixer.ohm`

### Class AB power amplifier

![Class AB power amplifier](images/examples/class-ab-amp.png)

A discrete power amplifier: a long-tailed pair, a voltage amplifier stage (Q3, with its Miller capacitor), a bias spreader (Q4), drivers and complementary output transistors into an 8 ohm load, gain 23 set by Rf and Rg. Probe P1 is the output. Try a larger input, or change RA to move the output stage between class B and class A.

File: `examples/04-Amplifiers and audio/12-class-ab-amp.ohm`

### LM3886 power amplifier with mute

![LM3886 power amplifier with mute](images/examples/lm3886.png)

A 60 W audio amplifier in the LM3886's typical application: gain 21, set by RF and RG, into 4 ohm from ±28 V. P1 is the loudspeaker, P2 the input. Open S1 to mute it: the chip plays only while more than 0.5 mA flows out of pin 8. Raise V1 to 1.3 V to see it clip, lower on the negative side first, or RL to 8 ohm. The model comes from the datasheet's figures: right-click X1, Edit as my own component, to see how it was made.

File: `examples/04-Amplifiers and audio/13-lm3886.ohm`

### Thermal runaway

![Thermal runaway](images/examples/thermal-runaway.png)

Real mode with self-heating. Both BD139 transistors start near 45 mA. Q1 has a fixed base voltage: as it warms, its base-emitter voltage falls about 2 mV per degree, so it draws more current, warms more and runs away; past 150 degrees C its junction is cooked and it burns out. Q2 has a 22 Ohm emitter resistor: more current raises its emitter, which takes back the base drive, so it settles a little warm. The temperatures show under the parts, the scope rolls slowly (P3 and P4 are the currents). Choose Replace in Q1's menu to watch it again.

File: `examples/04-Amplifiers and audio/14-thermal-runaway.ohm`

### Noise floor

![Noise floor](images/examples/noise.png)

Real mode adds the noise real parts make: every resistor's thermal noise and every junction's shot noise, at their true levels. Here a 20 uV sine comes through a 100 kOhm source resistance into an amplifier with a gain of 1001. The resistor alone makes about 9 uV of noise over the 50 kHz the simulation covers, so the sine at the output (P1) is half buried. Make R1 1 kOhm and the noise falls tenfold; switch to Ideal and it is gone.

File: `examples/04-Amplifiers and audio/15-noise.ohm`

## Op-amp circuits

### Inverting amplifier

![Inverting amplifier](images/examples/inverting-amp.png)

The op-amp inverts and doubles the input: the probe shows the output. Change R1 or R2 to change the gain, or the source frequency to see it.

File: `examples/05-Op-amp circuits/01-inverting-amp.ohm`

### Non-inverting amplifier

![Non-inverting amplifier](images/examples/non-inverting-amp.png)

The op-amp does everything it can to keep both of its inputs at the same voltage. R2 and R1 bring only a tenth of the output back to the minus input, so the output has to be ten times the input: 1 + R2 / R1 = 10 (P2 against P1). Change R2 to 47k for a gain of 48: the output meets the 15 V limit of the supply and gets flat tops.

File: `examples/05-Op-amp circuits/02-non-inverting-amp.ohm`

### Difference amplifier: hum removed

![Difference amplifier: hum removed](images/examples/difference-amp.png)

A small signal often rides on a large disturbance that is the same on both wires. V2 is 2 V of mains hum on both inputs, V1 the 50 mV signal between them. P1 shows the wire as it is: nothing but hum. The amplifier takes the difference, 10 times larger, and the hum is gone (P2). That works only while the four resistors match: change R4 from 100k to 95k and the hum comes back.

File: `examples/05-Op-amp circuits/03-difference-amp.ohm`

### Integrator: square to triangle

![Integrator: square to triangle](images/examples/integrator.png)

The current through R1 can only go into C1, so the output rises and falls in straight lines: a square wave becomes a triangle. In half a period of 0.5 ms it moves by 1 V x 0.5 ms / (R1 x C1) = 5 V (P2). R2 slowly drains C1, or the tiniest offset would let the output drift into a limit. Change the frequency of V1 to 2k: the triangle is half as high.

File: `examples/05-Op-amp circuits/04-integrator.ohm`

### Window comparator

![Window comparator](images/examples/window-comparator.png)

Is the battery voltage in the good range? Two comparators watch the input: the output (P2) is high only between 2 V and 3 V, the taps of the divider R1, R2, R3. The LM393 can only pull its output down, so both outputs may share one wire and the resistor R4: either of them can say no. P1 is the input, a slow triangle. Change R2 to 3.3k for a wider window.

File: `examples/05-Op-amp circuits/05-window-comparator.ohm`

### Precision rectifier

![Precision rectifier](images/examples/precision-rectifier.png)

A diode alone loses 0.6 V, so it is blind to small signals. In the feedback of an op-amp it is nearly perfect: U1 gives whatever is needed to make P2 follow the positive half of P1, upside down and exact to a millivolt. The second op-amp adds the input to it with half the weight, and P3 is the full absolute value of a 200 mV signal. Set the amplitude of V1 to 10m: it still works.

File: `examples/05-Op-amp circuits/06-precision-rectifier.ohm`

### Peak detector

![Peak detector](images/examples/peak-detector.png)

How loud was the loudest moment? U1 charges C1 through D1 up to every new peak of the signal; between the peaks D1 blocks and C1 remembers. U2 reads C1 without draining it. P1 is a tone that swells and fades, P2 the held peak. R1 lets it forget slowly: change it to 3.3meg for a longer memory, or 33k for a meter that follows the music.

File: `examples/05-Op-amp circuits/07-peak-detector.ohm`

### Voltage to current

![Voltage to current](images/examples/voltage-to-current.png)

Industry sends measurements as currents, because a current arrives unchanged however long the wire is. U1 opens M1 until the voltage on R1 equals the input, so the current is V1 / R1: 1 V to 5 V become 4 mA to 20 mA (P2). R2 is the long wire with the receiver. Change R2 from 250 to 600: the current does not care.

File: `examples/05-Op-amp circuits/08-voltage-to-current.ohm`

### Logarithmic amplifier

![Logarithmic amplifier](images/examples/log-amp.png)

Sound, light and radio signals span many powers of ten. The input (P1) climbs from 1 mV to 10 V, ten thousand times, and at the left you see nothing at all. The voltage of a transistor grows with the logarithm of its current, so the output (P2) is a straight line: 60 mV for every factor of ten. Change R1 to 1k: the line only moves by 60 mV.

File: `examples/05-Op-amp circuits/09-log-amp.ohm`

## Filters

### RC low-pass and high-pass

![RC low-pass and high-pass](images/examples/rc-filters.png)

The two simplest filters, side by side. R1 and C1 let low tones through (P1), C2 and R2 high tones (P2). Both turn at the same frequency: 1 / (2 pi R C) = 1.6 kHz, where each passes 71 %. The live scope shows them at exactly that point; the AC sweep under Analyze shows the whole picture, falling by 20 dB for every factor of ten. Change C1 to 1n to move its corner to 16 kHz.

File: `examples/06-Filters/01-rc-filters.ohm`

### Twin-T notch: away with the hum

![Twin-T notch: away with the hum](images/examples/twin-t-notch.png)

This network passes everything except one frequency, here the 50 Hz of the mains: 1 / (2 pi R C) with R = 31.8k and C = 100n. The input (P1) is a 400 Hz tone almost buried in hum, the output (P2) the tone alone. The AC sweep shows the deep hole at 50 Hz. The notch is only as deep as the parts are equal: change R1 to 30k and hum leaks through.

File: `examples/06-Filters/02-twin-t-notch.ohm`

### LC low-pass for a transmitter

![LC low-pass for a transmitter](images/examples/lc-low-pass.png)

Transmitters need such a filter to keep their harmonics off the air. Three parts, a Butterworth design for 50 Ohm lines, pass everything up to 1 MHz and then fall by 60 dB for every factor of ten. A square wave of 800 kHz goes in (P1); only its first harmonic gets through, and a clean sine comes out (P2). The AC sweep shows the curve.

File: `examples/06-Filters/03-lc-low-pass.ohm`

### Band-pass: one tone out of a square wave

![Band-pass: one tone out of a square wave](images/examples/band-pass.png)

A filter for a single tone. It passes 1 kHz with a gain of one and a bandwidth of 200 Hz (Q = 5) and weakens all the rest. The square wave P1 contains 1 kHz, 3 kHz, 5 kHz and so on; only the first gets through, so P2 is a sine, and by the rule of Fourier it is 4 / pi = 1.27 times as high as the square. Change V1 to 333 Hz: now the filter picks out the third harmonic.

File: `examples/06-Filters/04-band-pass.ohm`

### State-variable filter: three in one

![State-variable filter: three in one](images/examples/state-variable.png)

The filter of the synthesizers. Two integrators and an adder give a low-pass (P1), a band-pass (P2) and a high-pass (P3) at the same time, all at 1 kHz. R7 against R8 sets the resonance: change R7 to 100k and the peak grows. R5 and R6 together set the frequency. Run the AC sweep under Analyze to see the three curves cross.

File: `examples/06-Filters/05-state-variable.ohm`

### All-pass: only the phase moves

![All-pass: only the phase moves](images/examples/all-pass.png)

A filter that filters nothing: every frequency comes out as strong as it went in, but late. Low tones pass unchanged, high tones upside down, and at 1 / (2 pi R3 C1) = 1.6 kHz the output runs a quarter of a wave behind (P2 against P1). Phaser pedals chain four of these and sweep R3. Change R3 to 2k or 50k and watch P2 slide under P1. The AC sweep shows a flat line and the turning phase.

File: `examples/06-Filters/06-all-pass.ohm`

### Sallen-Key low-pass

![Sallen-Key low-pass](images/examples/sallen-key.png)

The op-amp buffers an RC ladder: frequencies above about 1.1 kHz are attenuated. Change R1, R2, C1 or C2 to change the cutoff frequency.

File: `examples/06-Filters/07-sallen-key.ohm`

### 3-way active crossover

![3-way active crossover](images/examples/crossover.png)

A three-way loudspeaker crossover with 24 dB/octave Linkwitz-Riley filters at 300 Hz and 3 kHz, eight Sallen-Key stages. The input mixes 150 Hz (V2), 1 kHz (V1) and 8 kHz (V3): P1 (low), P2 (mid) and P3 (high) each keep their own tone, and U9 adds the three back together (P4). Click the AC sweep tab below and press Run to see the three bands.

File: `examples/06-Filters/08-crossover.ohm`

### Monte Carlo filter

![Monte Carlo filter](images/examples/monte-carlo.png)

The Sallen-Key low-pass built 200 times, every resistor within 1 % and every capacitor within 10 % of its value. Click a tab beside Live: the band is where the curves of real boards lie, and the panel on the right gives the spread of the -3 dB frequency. Choose Histogram of a figure to see how many builds land where, set Builds to Worst case for the outermost corners, or type 5 for the capacitors and see the band narrow.

File: `examples/06-Filters/09-monte-carlo.ohm`

## Oscillators and timers

### Astable multivibrator

![Astable multivibrator](images/examples/astable.png)

Two transistors take turns switching on and off: the probe shows one collector jumping between the rails. Change C1, C2, R3 or R4 to change the speed.

File: `examples/07-Oscillators and timers/01-astable.ohm`

### Schmitt-trigger oscillator

![Schmitt-trigger oscillator](images/examples/schmitt.png)

A Schmitt inverter charges and discharges C1 between its two thresholds, a relaxation oscillator. A second inverter squares it up and drives an RC low-pass. Change R1, C1 or the hysteresis of U1.

File: `examples/07-Oscillators and timers/02-schmitt.ohm`

### One pulse from a push: the 555 as a timer

![One pulse from a push: the 555 as a timer](images/examples/555-monostable.png)

A short push starts a pulse of exact length, as in a staircase light. The trigger P1 goes low for a moment, the output P2 jumps up and C1 charges through R1 (P3). When it reaches two thirds of the supply the pulse ends, 1.1 x R1 x C1 = 110 ms later, however short the push was. Change R1 to 47k to halve the time.

File: `examples/07-Oscillators and timers/03-555-monostable.ohm`

### Two-tone siren with two 555s

![Two-tone siren with two 555s](images/examples/siren.png)

X1 is a slow oscillator, about six times a second. Its output pulls at the CTRL pin of X2, a fast oscillator, and so shifts the pitch of the tone: high, low, high, low. P1 is the slow output, P2 the voltage at the speaker, whose pulses get wider and narrower. Change C1 to 1u for a nervous alarm or to 10u for a slow one, C3 to change the pitch.

File: `examples/07-Oscillators and timers/04-siren.ohm`

### Phase-shift oscillator

![Phase-shift oscillator](images/examples/phase-shift.png)

Three CR links turn the signal by 60 degrees each, together 180, and the inverting amplifier adds the other half of the circle: the signal arrives in step with itself and keeps going. That happens at one frequency only, 1 / (2 pi x 2.45 x R x C) = 650 Hz. The links weaken the signal 29 times, so the amplifier needs a gain above 29: change R4 to 270k and the tone dies away.

File: `examples/07-Oscillators and timers/05-phase-shift.ohm`

### Colpitts oscillator

![Colpitts oscillator](images/examples/colpitts.png)

The oscillator of small radio transmitters. L1 swings with C1 and C2 in series; Q1 gives a little push through the tap between them in every cycle. The frequency is 1 / (2 pi x sqrt(L1 x C)) with C1, C2 and C3 in series: about 730 kHz. Set the starting voltages of C1 to C3 to 0 and press Restart to see it grow out of nothing. Change L1 to 47u to go up to 1 MHz.

File: `examples/07-Oscillators and timers/06-colpitts.ohm`

### Function generator: square and triangle

![Function generator: square and triangle](images/examples/function-generator.png)

Two op-amps chase each other. U1 is a switch that knows only +10 V and -10 V (P1); U2 turns that into a ramp (P2). When the ramp reaches 5 V, U1 flips and the ramp turns round. The frequency is R2 / (4 x R1 x R3 x C1) = 1.06 kHz. Turn R3 to change the pitch, R1 the height of the triangle.

File: `examples/07-Oscillators and timers/07-function-generator.ohm`

### Ring oscillator

![Ring oscillator](images/examples/ring-oscillator.png)

Three inverters in a ring can never agree: whatever the first one says, it hears the opposite a moment later. The ring turns as fast as the gates allow, one round being 6 gate delays: about 1 / (6 x 11 ns) = 15 MHz. Chip makers measure the speed of a new process this way. Change delay of U2 to 40n and the ring slows down to 8 MHz.

File: `examples/07-Oscillators and timers/08-ring-oscillator.ohm`

### Wien bridge oscillator with AGC

![Wien bridge oscillator with AGC](images/examples/wien-agc.png)

A 1 kHz Wien bridge oscillator whose amplitude holds itself steady: D1 rectifies the negative peaks onto C3, and the JFET J1, used as a resistor that the gate voltage controls, trims the gain to exactly 3. P1 shows the sine growing from nothing and settling; P2 the control voltage. Change R1 and R2 together to change the frequency.

File: `examples/07-Oscillators and timers/09-wien-agc.ohm`

## Digital logic

### Binary counter

![Binary counter](images/examples/counter.png)

Three flip-flops divide a 10 kHz clock by 2, 4 and 8. Each one feeds its own inverted output back to D and clocks the next. Change F3's clock edge, or add a gate that resets the counter at 5.

File: `examples/08-Digital logic/01-counter.ohm`

### Full adder

![Full adder](images/examples/full-adder.png)

The brick all arithmetic is built from. It adds three bits: A, B and the carry C of the digit before. P4 is the sum digit, P5 the carry to the next digit. The three clocks run through all eight cases: with A = B = C = 1 the answer is 3, in binary 11, so both outputs are high. A 64-bit adder is 64 of these in a row.

File: `examples/08-Digital logic/02-full-adder.ohm`

### Debouncing a button with a latch

![Debouncing a button with a latch](images/examples/debounce.png)

A mechanical contact bounces: for a few milliseconds a push looks like many pushes (P1, and P2 for the other contact of the same button). A counter would count them all. The latch of two NAND gates listens only to the first touch of either contact and ignores the rest, so its output is one clean step (P3). B1 and B2 play the button, pressed 25 times a second.

File: `examples/08-Digital logic/03-debounce.ohm`

### Three phases from three flip-flops

![Three phases from three flip-flops](images/examples/three-phase.png)

A ring of three flip-flops whose last output returns upside down (a Johnson counter). A clock of 6 kHz (P1) goes in, and three square waves of 1 kHz come out, each a third of a turn after another: the pattern that drives a three-phase motor. Watch the state walk through the ring: P2, P3, P4 follow one another by one clock. Change the frequency of K1 to change the speed of the motor.

File: `examples/08-Digital logic/04-three-phase.ohm`

### Counter and decoder: one of eight

![Counter and decoder: one of eight](images/examples/counter-decoder.png)

X1 counts the clock P1 in binary. X2 reads the three lowest digits and pulls exactly one of its eight outputs low: this is how a computer picks one memory chip, or a display one digit. P2, P3 and P4 are the outputs 0, 1 and 7. The three LEDs show outputs 0, 1 and 2. Slow K1 down to 4 to follow it by eye.

File: `examples/08-Digital logic/05-counter-decoder.ohm`

### PWM from a counter and a comparator

![PWM from a counter and a comparator](images/examples/digital-pwm.png)

How a microcontroller dims a lamp. X1 counts from 0 to 15 again and again; X2 compares the count with a fixed number and its output P1 is high while the count is smaller. The number 5 (binary 0101) gives a duty of 5/16. R1 and C1 smooth it to 5 V x 5/16 = 1.56 V (P2): four bits have become a voltage. Move the wire of input b3 from ground to V5 for 13/16.

File: `examples/08-Digital logic/06-digital-pwm.ohm`

### Edge detector and frequency doubler

![Edge detector and frequency doubler](images/examples/edge-detector.png)

The XOR gate is high while its inputs differ. One input gets the clock at once, the other through the delay of R1 and C1 (P2), so after every edge, up or down, there is a short pulse at the output (P3), about 0.7 x R1 x C1 = 0.7 us long. Two pulses for every clock cycle: the frequency has doubled. Change C1 to 330p for longer pulses.

File: `examples/08-Digital logic/07-edge-detector.ohm`

### 12 V CMOS logic: an oscillator and a divider

![12 V CMOS logic: an oscillator and a divider](images/examples/cmos-12v.png)

Two inverters, R1 and C1 make a square-wave oscillator of about 400 Hz (P1); the D flip-flop U3, its d fed from its qn, divides it by two (P2). All three run from the 12 V supply: their + pins are on VDD and their - pins on ground, so their outputs swing from 0 to 12 V and their inputs switch at half of it, 6 V. Change V1 to 5 V and everything follows; leave a part's + and - open and it falls back to its High voltage setting.

File: `examples/08-Digital logic/08-cmos-12v.ohm`

### 4-bit R-2R DAC (sheet and bus)

![4-bit R-2R DAC (sheet and bus)](images/examples/r2r-dac.png)

A counter of four sources on a bus drives a D/A converter that is a sheet of its own: double-click the block X1 to look inside, press Backspace to come back.  P1 is the staircase, P2 the same after a low-pass filter.

File: `examples/08-Digital logic/09-r2r-dac.ohm`

### Sampling: an ADC and a DAC

![Sampling: an ADC and a DAC](images/examples/sampling.png)

A 500 Hz sine (P1) goes into ADC8, which converts it at each rising edge of K1, 20,000 times a second. DAC8 turns the eight bits back into a voltage: the steps of P2. R1 and C1 smooth the steps into a sine again (P3), a little late. Lower K1's frequency to see the steps grow, or feed the DAC from a counter.

File: `examples/08-Digital logic/10-sampling.ohm`

## Sensors and measurement

### Wheatstone bridge with a platinum sensor

![Wheatstone bridge with a platinum sensor](images/examples/wheatstone-bridge.png)

How precise thermometers work. X1 is a PT1000: 1000 Ohm at 0 degrees, 3.9 Ohm more for every degree. The bridge compares it with three fixed resistors, so only the change remains, and U1 makes it ten times larger. At 25 degrees the two sides (P1, P2) differ by 0.116 V and P3 gives 1.1 V. Change tc of X1 to 0 and to 100. Changing V1 moves everything, which is why bridges need a steady supply.

File: `examples/09-Sensors and measurement/01-wheatstone-bridge.ohm`

### Frost alarm

![Frost alarm](images/examples/frost-alarm.png)

X1 is a thermistor: 10k at 25 degrees, and larger the colder it gets. When its voltage P1 rises above the reference P2, the comparator U1 lets go of its output and the LED lights up. R5 gives a little hysteresis, so the lamp does not flicker around the limit. At 25 degrees it is off. Change tc of X1 to 0 or less: frost.

File: `examples/09-Sensors and measurement/02-frost-alarm.ohm`

### Photodiode amplifier

![Photodiode amplifier](images/examples/photodiode-amp.png)

A photodiode gives a tiny current that follows the light. I1 plays the light of a remote control, 10 uA in pulses, and D1 the capacitance of the diode. U1 holds the diode at 0 V and sends the current through R1: 10 uA x 100k = 1 V (P1). C1 keeps the circuit calm but slows the edges. Change C1 to 1n to see the pulses melt, or R1 to 1meg for more sensitivity.

File: `examples/09-Sensors and measurement/03-photodiode-amp.ohm`

### Touch sensor

![Touch sensor](images/examples/touch-sensor.png)

U1 has a wide gap between its two switching levels, so R1 and C1 make it oscillate at about 60 kHz. A finger is a small capacitor to ground: S1 adds it as C2, 22 pF next to the 10 pF of the metal pad. The oscillation becomes three times slower and a microcontroller counts that. Close S1: select it and press Space. P1 is the pad, P2 the output.

File: `examples/09-Sensors and measurement/04-touch-sensor.ohm`

### Four-wire measurement of a small resistance

![Four-wire measurement of a small resistance](images/examples/four-wire.png)

Measuring 50 milliohms with an ordinary meter shows mostly the wires. I1 sends 1 A through the leads R1 and R2, 0.2 Ohm each. The voltage at the meter (P1) says 0.45 Ohm, nine times too much. Two more wires, R3 and R4, tap the resistor itself; they carry no current, so nothing is lost on them, and P2 says 50 mV: exactly 0.05 Ohm. Change R1 to 1: P1 grows, P2 stays.

File: `examples/09-Sensors and measurement/05-four-wire.ohm`

### Instrumentation amplifier and precision rectifier

![Instrumentation amplifier and precision rectifier](images/examples/ina-rectifier.png)

A 10 mV, 1 kHz sensor signal rides on 2 V of 50 Hz hum common to both wires (P4 shows one wire). The three op-amp instrumentation amplifier (U1-U3, gain 100 set by RG) keeps the signal and rejects the hum (P1); the precision full-wave rectifier U4, U5 folds it without the diodes' 0.6 V loss (P2), and R10, C4 take its mean (P3).

File: `examples/09-Sensors and measurement/06-ina-rectifier.ohm`

## Motors and switching

### Power MOSFET switch

![Power MOSFET switch](images/examples/mosfet-switch.png)

A pulse of 10 V switches an IRF540N with a 10 ohm load. While the drain (P1) falls, the gate (P2) stops on the way up: the Miller plateau, the gate charge it takes to swing the drain. Make RG larger to see the switching slow down, or give M1 another model.

File: `examples/10-Motors and switching/01-mosfet-switch.ohm`

### Motor with PWM speed control

![Motor with PWM speed control](images/examples/motor-pwm.png)

M1 connects the motor to 12 V five thousand times a second and disconnects it again. The winding does not let its current stop, so D1 must carry it while M1 is off; without D1 the drain would shoot up to hundreds of volts. The current P2 hardly ripples, and the speed follows the duty. P1 is the drain of M1. Change the duty of V2 from 0.6 to 0.3, or load of X1 to 0.03 to put a hand on the shaft.

File: `examples/10-Motors and switching/02-motor-pwm.ohm`

### H-bridge: forwards and backwards

![H-bridge: forwards and backwards](images/examples/h-bridge.png)

Four switches around a motor let it turn both ways. The drivers X1 and X2 get opposite signals: when M1 and M4 conduct, the current flows from left to right, then M2 and M3 turn it round (P3). P1 and P2 are the two ends of the motor. The current needs a moment to reverse: that is the inductance of the winding. Change the frequency of V2 and V3 to 5 so the motor has time to spin up.

File: `examples/10-Motors and switching/03-h-bridge.ohm`

### Relay driver

![Relay driver](images/examples/relay-driver.png)

A small transistor switches a relay, and the relay switches whatever you like. A few milliamperes into the base of Q1 (P1) are enough for the coil of X1. When Q1 turns off, the coil insists on its current; D1 gives it a way round and keeps the collector (P2) from flying up. P3 is the switched load R2; while the relay rests, R3 gets the power instead. Delete D1 and look at P2 again, then undo.

File: `examples/10-Motors and switching/04-relay-driver.ohm`

### Thyristor: a switch that remembers

![Thyristor: a switch that remembers](images/examples/scr-latch.png)

One short pulse at its gate and the thyristor X1 stays on by itself, even when the pulse is long over: that is how simple alarms remember. It lets go only when its current stops, here when the slow supply V1 falls to zero. P1 is the gate pulse, P2 the voltage across the lamp X2. Move the pulse with td of V2: the lamp burns from the pulse to the end of the hump.

File: `examples/10-Motors and switching/05-scr-latch.ohm`

### Lamp dimmer with a triac

![Lamp dimmer with a triac](images/examples/triac-dimmer.png)

The dimmer in the wall. In every half-wave C1 charges through R1; at about 32 V the diac X3 breaks through and fires the triac X1, which then conducts to the end of the half-wave. The later it fires, the less of the wave P1 reaches the lamp (P2). Change R1 from 150k to 47k for bright, 270k for dim. Mains voltage is deadly: study it here, not on the bench.

File: `examples/10-Motors and switching/06-triac-dimmer.ohm`

### High-side switch

![High-side switch](images/examples/high-side-switch.png)

Cars and robots switch the plus wire and leave the minus on the chassis. The gate of M1 must go below its source to turn it on, more than a 5 V signal can do at 12 V, so Q1 pulls it down. R1 brings the gate back up when the signal ends, and that is the slow edge. P1 is the 5 V signal, P2 the gate, P3 the load. Change R1 to 1k to switch off faster.

File: `examples/10-Motors and switching/07-high-side-switch.ohm`

## Radio and signals

### AM radio: getting the sound out

![AM radio: getting the sound out](images/examples/am-detector.png)

A medium-wave station changes the strength of its carrier in step with the sound (P1). D1 passes only the upper halves, C1 fills the gaps between the peaks of the 500 kHz carrier but follows the slow sound: P2 is the 1 kHz tone again. A germanium diode is used because it conducts from 0.2 V. Make C1 ten times larger and it can no longer follow the falling side.

File: `examples/11-Radio and signals/01-am-detector.ohm`

### Tuning with a voltage

![Tuning with a voltage](images/examples/varactor-tuning.png)

How a modern radio finds its station without a turning capacitor. D1 is a varactor: a diode whose capacitance shrinks when more reverse voltage is applied. Together with L1 it forms the tuned circuit, and V2 is the tuning knob. At 4 V the peak of the AC sweep lies near 1 MHz. Change V2 to 1 V and to 9 V, and the peak wanders across the medium-wave band.

File: `examples/11-Radio and signals/02-varactor-tuning.ohm`

### Mixer of a superhet radio

![Mixer of a superhet radio](images/examples/superhet-mixer.png)

Nearly every radio shifts the station to one fixed frequency before it filters. B1 multiplies the station at 1 MHz (P1) by an oscillator at 1.455 MHz. The product holds the sum and the difference, and the tuned circuit L1, C1 keeps only the difference: 455 kHz (P2). Tune V2 to 1.6 MHz instead: the difference misses the filter and the station is gone.

File: `examples/11-Radio and signals/03-superhet-mixer.ohm`

### Class-C transmitter stage

![Class-C transmitter stage](images/examples/class-c.png)

Q1 conducts only for a short moment in every cycle, just enough to push the swing of L1 and C2, as you push a child. The tuned circuit makes a clean sine of it (P2), up to twice the supply, and little power is lost in Q1. P1 is the base, below zero most of the time. Change C2 to 1n: out of tune, the stage gives almost nothing and gets hot.

File: `examples/11-Radio and signals/04-class-c.ohm`

### Matching an antenna

![Matching an antenna](images/examples/antenna-match.png)

A transmitter gives its full power only into 50 Ohm, but this wire antenna R2 has 800 Ohm at 7 MHz. L1 and C1 make each side see what it wants. Without them only 0.9 V of the 1 V would arrive, 0.6 mW; with them the antenna gets 2 V (P2), the whole 2.5 mW. The AC sweep shows how narrow the match is. Change L1 to 1u to lose it.

File: `examples/11-Radio and signals/05-antenna-match.ohm`

### Phase-locked loop

![Phase-locked loop](images/examples/pll.png)

A phase-locked loop that pulls its oscillator onto the 1 kHz reference: B1 multiplies the two (the phase detector), U1 filters the product (a PI loop filter, C4 takes out most of the ripple), and B2, B3 with C2, C3 form a quadrature oscillator whose frequency follows the control voltage VC. It starts at 800 Hz; probe P1, the control voltage, settles when the loop has locked. Change the frequency of V1 and watch it follow.

File: `examples/11-Radio and signals/06-pll.ohm`

### Echoes in a cable

![Echoes in a cable](images/examples/cable-echoes.png)

The same 5 V square wave goes down two 4 m cables (T1, T2) to a load that hardly draws current. The upper driver has 10 Ohm: every edge comes back from the far end, returns from the driver, and P1 rings to more than 8 V. The lower one has 50 Ohm, the impedance of the cable, and P2 is clean. Change R2 to see the ringing return, or R3 to 50 Ohm to stop the echo at the far end instead.

File: `examples/11-Radio and signals/07-cable-echoes.ohm`

### Stereo FM radio with transistors

![Stereo FM radio with transistors](images/examples/stereo-fm-radio.png)

A complete FM stereo receiver from 31 transistors, on 9 V. The sources at the top left are the radio station: the left speaker plays 1 kHz (VL), the right one 2 kHz (VR). P1 is the left ear of the headphones, P2 the right one: each has its own tone, so the decoder really separates them. The red LED is the stereo lamp. Turn RV1 to tune away from the station, or set VR to 0 V to hear the left side alone. The parts are real types with their library models, and the radio also plays with Real switched on: air-core coils, C0G capacitors and a 9 V battery. The radio half is scaled down so that it can be simulated: the carrier is 720 kHz instead of about 100 MHz and swings by 10 kHz instead of 75 kHz, so built like this it would not receive a real station. The 19 kHz pilot, the 38 kHz stereo signal and the sound are those of a real one. It is the heaviest example here: give it some time to fill the screen.

File: `examples/11-Radio and signals/08-stereo-fm-radio.ohm`

## Protection

### Diode clipper

![Diode clipper](images/examples/diode-clipper.png)

The two diodes clip the sine at about 0.7 V: the probe shows the flattened tops. Change R1 to change the current, or the source frequency to see it.

File: `examples/12-Protection/01-diode-clipper.ohm`

### Protection against a battery put in backwards

![Protection against a battery put in backwards](images/examples/reverse-polarity.png)

A diode would protect too, but waste 0.7 V all the time. M1 does it for a few millivolts: with the battery the right way round its gate is below its source and it conducts; the wrong way round it blocks. V1 swings from +12 V to -12 V (P1) and the load never sees a negative voltage (P2). D1 keeps the gate voltage within what M1 stands. Swap M1 for a wire to see what the load is spared.

File: `examples/12-Protection/02-reverse-polarity.ohm`

### Surge protection with a TVS diode

![Surge protection with a TVS diode](images/examples/surge-clamp.png)

When a big load is switched off in a car, the 12 V supply jumps for a moment. V2 adds such a surge of 60 V. D1 does nothing at 12 V, breaks through above its rating and takes the surge upon itself, with R1, the resistance of the wiring, holding back the rest: P1 is what comes in, P2 what the electronics get. P3 is the current D1 has to stand, 27 A for a moment, below zero because it flows backwards through the diode. Change R1 to 1.

File: `examples/12-Protection/03-surge-clamp.ohm`

### Crowbar: better a blown fuse than a dead computer

![Crowbar: better a blown fuse than a dead computer](images/examples/crowbar.png)

If a 5 V supply fails, it can climb and destroy everything it feeds. V1 plays the failure and rises to 12 V (P1). When the output passes about 6 V, the zener D1 conducts and fires the thyristor X1, which shorts the supply. The output (P2) drops to one volt and stays there, and in a real supply the fuse F blows, here the 1 Ohm R1. Change D1 to a 1N4738A for a limit near 9 V.

File: `examples/12-Protection/04-crowbar.ohm`

### Soft start

![Soft start](images/examples/soft-start.png)

A large empty capacitor is a short circuit at the moment of switching on: straight at the supply, C2 would draw 60 A for an instant. The darlington X1 follows the voltage of C1, and that climbs slowly through R1. So the output rises gently (P2), and the current stays below 0.2 A (P3). D1 keeps C2 from emptying itself back into the supply. P1 is the supply, switched on four times a second. Change C1 to 100n to see the peak come back.

File: `examples/12-Protection/05-soft-start.ohm`

## Microcontroller and control

### Arduino: blink, button and knob

![Arduino: blink, button and knob](images/examples/microcontroller.png)

An Arduino Uno with the three things most projects begin with. Double-click U1 to read its program, written in C: it blinks the LED on the board ten times a second (P1), keeps it on while the button S1 is closed (double-click S1), and sets the brightness of D1 with the knob X1, by PWM (P2). R2 and C1 smooth the PWM into a steady voltage (P3). Turn the knob: change the pos of X1. Then change a number in the program and press Upload.

File: `examples/13-Microcontroller and control/01-microcontroller.ohm`

### One button: push on, push off

![One button: push on, push off](images/examples/push-on-push-off.png)

What a microcontroller does best: logic that would take a handful of chips. U1 is an ATtiny85, a whole computer with eight pins. Its program looks for the moment the button goes down and turns the LED over: first push on, next push off. V2 presses the button four times a second (P1); P2 is the output. Double-click U1 to read the program, then change it: let the LED light only at every third push.

File: `examples/13-Microcontroller and control/02-push-on-push-off.ohm`

### A sine from a digital pin

![A sine from a digital pin](images/examples/sine-from-pwm.png)

A digital pin knows only on and off, yet it can sing. The program in U1, an ATtiny412, sets the duty of a 20 kHz PWM anew 20,000 times a second, from a table with one period of a sine (P1). The two RC filters leave only the average: a 1 kHz wave with a little of the PWM left on it (P2). Music from cheap toys is made this way. Change steps in the program to 40 for a tone an octave lower, or make C1 and C2 smaller to see more of the PWM shine through.

File: `examples/13-Microcontroller and control/03-sine-from-pwm.ohm`

### Heater held at 60 degrees

![Heater held at 60 degrees](images/examples/heater-control.png)

A 3D printer keeps its bed warm like this. B1, R1 and C1 are the bed: B1 is the power of the heater flowing in, R1 the loss to the room, C1 the heat it stores, with 1 V standing for 100 degrees (P1). The program in U1, the chip of the Arduino Uno, compares that with 0.6 V, 60 degrees, and sets the duty of the heater (P2): proportional for speed, plus a sum that removes the last error. Twice a second B2 opens a window for a quarter of a second; watch the controller answer.

File: `examples/13-Microcontroller and control/04-heater-control.ohm`

### Traffic light

![Traffic light](images/examples/traffic-light.png)

Three LEDs and an Arduino Nano: the program walks through the four phases of a traffic light, a list of what is on and for how long. P1 is red, P2 yellow and P3 green. Real lights take half a minute; this one is in a hurry, so that you can see it on the scope. Double-click U1 and change the times in the list.

File: `examples/13-Microcontroller and control/05-traffic-light.ohm`

### Thermometer that sends text

![Thermometer that sends text](images/examples/thermometer.png)

The LM35 gives 10 mV for each degree (P1). An Arduino Uno measures it, works out the temperature and sends it as text by Serial. Double-click U1: the text appears below the program, on the tab Serial. The LED warns above 30 degrees (P2), and P3 is the text on its way as bits, at the pin D1. Warm the sensor up: change the tc of X1 from 25 to 35.

File: `examples/13-Microcontroller and control/06-thermometer.ohm`

### Night light that dims itself

![Night light that dims itself](images/examples/dimming-lamp.png)

The darker the room, the brighter the lamp. X1 is a light sensor whose resistance falls as light falls on it; with R1 it makes a voltage (P1) that the ATtiny85 measures. The program turns that around and sets the brightness of a white LED through M1 (P2 is the current of the LED). Change the lux of X1: 1 is candle light, 10 a dim room, 300 an office, where the lamp stays off.

File: `examples/13-Microcontroller and control/07-dimming-lamp.ohm`

### Running light with a PIC

![Running light with a PIC](images/examples/running-light-pic.png)

A PIC16F628A, programmed the way PIC people do it: with the registers TRISB, which says what is an output, and PORTB, whose eight bits are eight pins. One bit is set, and it is moved a place to the left each tenth of a second. P1 and P2 are the first and the last LED. Double-click U1 and let the light run back again too.

File: `examples/13-Microcontroller and control/08-running-light-pic.ohm`

### Waves from four pins

![Waves from four pins](images/examples/waves-from-pins.png)

Resistors turn numbers into voltages. The program in U1, an STM32 on a Blue Pill board, writes a number from 0 to 15 to four pins at once, with one register, and the ladder of R and 2R makes 16 steps of it (P1). The table in the program holds a sine; C1 rounds off the steps. Double-click U1, write other numbers into the table and draw a wave of your own.

File: `examples/13-Microcontroller and control/09-waves-from-pins.ohm`

### Eight LEDs on three pins

![Eight LEDs on three pins](images/examples/shift-register.png)

When the pins run out, a shift register helps. shiftOut() sends a number bit by bit to the 74HC595: P1 is the data, P2 the clock, and a pulse on P3 shows all eight bits at once. The program counts in binary; P4 is the lowest bit. Double-click U1 and let it show something else: a running light, or a bar that grows. A second 74HC595 at QHS makes it sixteen LEDs, still on three pins.

File: `examples/13-Microcontroller and control/10-shift-register.ohm`

### Two boards talk

![Two boards talk](images/examples/two-boards-talk.png)

An Arduino Uno and an ESP32 talk by a single wire. The Uno sends a letter each 50 ms, H or L, bit by bit at 9600 baud (P1); the ESP32 reads it and switches its LED (P3). The Uno works with 5 V and the ESP32 with 3.3 V, so R1 and R2 make the signal smaller (P2): without them the ESP32 would be damaged. Zoom in to 200 us a division to read the bits. Double-click U1 or U2 for their programs.

File: `examples/13-Microcontroller and control/11-two-boards-talk.ohm`

### Binary counter with an 8051

![Binary counter with an 8051](images/examples/binary-counter-8051.png)

The 8051 of 1980 is still built, here as an AT89S51. Its pins pull strongly to ground but only weakly to the supply, so the LEDs go from the supply to the pins, and a 0 lights them. The program counts, turns all bits over with ~ and writes them to the port P1. The probe P1 shows the fastest bit, P2 the slowest. Double-click U1 and let it count down.

File: `examples/13-Microcontroller and control/12-binary-counter-8051.ohm`

### Breathing light

![Breathing light](images/examples/breathing-light.png)

A Raspberry Pi Pico fades two LEDs into each other: while one gets brighter the other gets darker. The eye sees the average of a fast PWM, and it sees small steps of a dark light much better than those of a bright one, so the program squares the level. R3 with C1 and R4 with C2 show the average on the scope (P1 and P2). Double-click U1 and leave out the squaring to see the difference.

File: `examples/13-Microcontroller and control/13-breathing-light.ohm`

### Speed of a fan

![Speed of a fan](images/examples/fan-speed.png)

A fan of a computer gives two pulses for each turn (P1). They call a function of the program at once, whatever it is doing: an interrupt. Ten times a second the program works out the speed from the count, sends it by Serial and moves the pointer of a meter by PWM: P2 is the voltage there, and 3.3 V stand for 6000 turns a minute. U1 is a CH32V003, a 32-bit chip for ten cents. Change the frequency of V2 from 100 Hz to 150 Hz: that is 4500 turns a minute.

File: `examples/13-Microcontroller and control/14-fan-speed.ohm`

### Control loop from transfer functions

![Control loop from transfer functions](images/examples/control-loop.png)

A loop drawn as its formulas. H2 is the thing to control, slow (1 ms) and late (0.2 ms): exp(-s*0.2m)/(1+s*1m). H1 compares it with the wanted value P1 and is a PI controller, 2+2000/s; P3 is what it orders. P2 follows without overshoot. Select H1 and try 7+7000/s, close to the limit, which rings, or 2 alone, which stops at two thirds. The AC sweep shows the closed loop.

File: `examples/13-Microcontroller and control/15-control-loop.ohm`
