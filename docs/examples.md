# Examples

[Documentation](README.md) › Examples

Every example is an ordinary `.ohm` file in the `examples` folder, opened from the **Examples** menu. Each one runs
live as soon as it opens, and its description in the right panel says what to look at and what to change.

To add your own, save `.ohm` files in `Documents\Melange\Examples`; they appear under *My examples*, or under a
group of their own in a subfolder. A file with the same name as a built-in example takes its place.

## Basic

### RC charging

![RC charging](images/examples/01-rc-charge.png)

A square wave charges and discharges the capacitor through the resistor - the probe shows the exponential curves. Change R1 or C1 to change the time constant.

File: `examples/01-Basic/01-rc-charge.ohm`

### RLC ringing

![RLC ringing](images/examples/02-rlc-ringing.png)

Press Run: the 10 V step rings the series RLC circuit and the probe shows the damped oscillation on the capacitor. Change R1 to change the damping, or L1 and C1 the frequency.

File: `examples/01-Basic/02-rlc-ringing.ohm`

### Half-wave rectifier

![Half-wave rectifier](images/examples/03-half-wave.png)

The diode passes only the positive half-cycles: the probe shows the rectified voltage across R1. Change the source frequency or R1 to see what happens.

File: `examples/01-Basic/03-half-wave.ohm`

### Bridge rectifier

![Bridge rectifier](images/examples/04-bridge.png)

Four diodes steer both half-cycles through the load: the probe shows the rectified output. Change the source frequency or R1 to see the effect.

File: `examples/01-Basic/04-bridge.ohm`

### Inverting amplifier

![Inverting amplifier](images/examples/05-inverting-amp.png)

The op-amp inverts and doubles the input: the probe shows the output. Change R1 or R2 to change the gain, or the source frequency to see it.

File: `examples/01-Basic/05-inverting-amp.ohm`

### Common-emitter amplifier

![Common-emitter amplifier](images/examples/06-ce-amp.png)

Q1 amplifies the small input signal: the probe shows the inverted, enlarged output. Change R3 to change the gain, or R1 and R2 to move the bias point.

File: `examples/01-Basic/06-ce-amp.ohm`

### Astable multivibrator

![Astable multivibrator](images/examples/07-astable.png)

Two transistors take turns switching on and off: the probe shows one collector jumping between the rails. Change C1, C2, R3 or R4 to change the speed.

File: `examples/01-Basic/07-astable.ohm`

### Buck converter

![Buck converter](images/examples/08-buck.png)

The transistor switches the 12 V supply into the LC filter: the probe shows the smoothed output near 6 V. Change the duty or the frequency of V2 to see the output follow.

File: `examples/01-Basic/08-buck.ohm`

### Sallen-Key low-pass

![Sallen-Key low-pass](images/examples/09-sallen-key.png)

The op-amp buffers an RC ladder: frequencies above about 1.1 kHz are attenuated. Change R1, R2, C1 or C2 to change the cutoff frequency.

File: `examples/01-Basic/09-sallen-key.ohm`

### Diode clipper

![Diode clipper](images/examples/10-diode-clipper.png)

The two diodes clip the sine at about 0.7 V: the probe shows the flattened tops. Change R1 to change the current, or the source frequency to see it.

File: `examples/01-Basic/10-diode-clipper.ohm`

### Binary counter

![Binary counter](images/examples/11-counter.png)

Three flip-flops divide a 10 kHz clock by 2, 4 and 8. Each one feeds its own inverted output back to D and clocks the next. Change F3's clock edge, or add a gate that resets the counter at 5.

File: `examples/01-Basic/11-counter.ohm`

### Schmitt-trigger oscillator

![Schmitt-trigger oscillator](images/examples/12-schmitt.png)

A Schmitt inverter charges and discharges C1 between its two thresholds, a relaxation oscillator. A second inverter squares it up and drives an RC low-pass. Change R1, C1 or the hysteresis of U1.

File: `examples/01-Basic/12-schmitt.ohm`

### Power MOSFET switch

![Power MOSFET switch](images/examples/13-mosfet-switch.png)

A pulse of 10 V switches an IRF540N with a 10 ohm load. While the drain (P1) falls, the gate (P2) stops on the way up: the Miller plateau, the gate charge it takes to swing the drain. Make RG larger to see the switching slow down, or give M1 another model.

File: `examples/01-Basic/13-mosfet-switch.ohm`

### Microcontroller: blink, button and PWM

![Microcontroller: blink, button and PWM](images/examples/14-microcontroller.png)

U1 runs its program 10,000 times a second. out1 blinks at 500 Hz (P1); close S1 (double-click it) and it stays on. out2 is a PWM output whose duty follows the voltage at in4 from R1 and R2 (P2); R4 and C1 smooth it into a steady voltage (P3). Click U1 to read and change its program, or change R2 to turn the knob.

File: `examples/01-Basic/14-microcontroller.ohm`

### 12 V CMOS logic: an oscillator and a divider

![12 V CMOS logic: an oscillator and a divider](images/examples/15-cmos-12v.png)

Two inverters, R1 and C1 make a square-wave oscillator of about 400 Hz (P1); the D flip-flop U3, its d fed from its qn, divides it by two (P2). All three run from the 12 V supply: their + pins are on VDD and their - pins on ground, so their outputs swing from 0 to 12 V and their inputs switch at half of it, 6 V. Change V1 to 5 V and everything follows; leave a part's + and - open and it falls back to its High voltage setting.

File: `examples/01-Basic/15-cmos-12v.ohm`

## Advanced

### Class AB power amplifier

![Class AB power amplifier](images/examples/11-class-ab-amp.png)

A discrete power amplifier: a long-tailed pair, a voltage amplifier stage (Q3, with its Miller capacitor), a bias spreader (Q4), drivers and complementary output transistors into an 8 ohm load, gain 23 set by Rf and Rg. Probe P1 is the output. Try a larger input, or change RA to move the output stage between class B and class A.

File: `examples/02-Advanced/11-class-ab-amp.ohm`

### Boost regulator, closed loop

![Boost regulator, closed loop](images/examples/12-boost-regulator.png)

A 12 V to 24 V boost converter that regulates itself: the error amplifier U1 compares the divided output with a reference that rises slowly (soft start), and the comparator U2 turns its output into a 50 kHz PWM signal against the triangle V3. Probe P1 is the output; change RLOAD and watch the loop hold 24 V.

File: `examples/02-Advanced/12-boost-regulator.ohm`

### Phase-locked loop

![Phase-locked loop](images/examples/13-pll.png)

A phase-locked loop that pulls its oscillator onto the 1 kHz reference: B1 multiplies the two (the phase detector), U1 filters the product (a PI loop filter, C4 takes out most of the ripple), and B2, B3 with C2, C3 form a quadrature oscillator whose frequency follows the control voltage VC. It starts at 800 Hz; probe P1, the control voltage, settles when the loop has locked. Change the frequency of V1 and watch it follow.

File: `examples/02-Advanced/13-pll.ohm`

### 3-way active crossover

![3-way active crossover](images/examples/14-crossover.png)

A three-way loudspeaker crossover with 24 dB/octave Linkwitz-Riley filters at 300 Hz and 3 kHz, eight Sallen-Key stages. The input mixes 150 Hz (V2), 1 kHz (V1) and 8 kHz (V3): P1 (low), P2 (mid) and P3 (high) each keep their own tone, and U9 adds the three back together (P4). Run the AC sweep in the Results tab to see the three bands.

File: `examples/02-Advanced/14-crossover.ohm`

### Wien bridge oscillator with AGC

![Wien bridge oscillator with AGC](images/examples/15-wien-agc.png)

A 1 kHz Wien bridge oscillator whose amplitude holds itself steady: D1 rectifies the negative peaks onto C3, and the JFET J1, used as a resistor that the gate voltage controls, trims the gain to exactly 3. P1 shows the sine growing from nothing and settling; P2 the control voltage. Change R1 and R2 together to change the frequency.

File: `examples/02-Advanced/15-wien-agc.ohm`

### Instrumentation amplifier and precision rectifier

![Instrumentation amplifier and precision rectifier](images/examples/16-ina-rectifier.png)

A 10 mV, 1 kHz sensor signal rides on 2 V of 50 Hz hum common to both wires (P4 shows one wire). The three op-amp instrumentation amplifier (U1-U3, gain 100 set by RG) keeps the signal and rejects the hum (P1); the precision full-wave rectifier U4, U5 folds it without the diodes' 0.6 V loss (P2), and R10, C4 take its mean (P3).

File: `examples/02-Advanced/16-ina-rectifier.ohm`

### 4-bit R-2R DAC (sheet and bus)

![4-bit R-2R DAC (sheet and bus)](images/examples/17-r2r-dac.png)

A counter of four sources on a bus drives a D/A converter that is a sheet of its own: double-click the block X1 to look inside, press Backspace to come back.  P1 is the staircase, P2 the same after a low-pass filter.

File: `examples/02-Advanced/17-r2r-dac.ohm`

### Sampling: an ADC and a DAC

![Sampling: an ADC and a DAC](images/examples/18-sampling.png)

A 500 Hz sine (P1) goes into ADC8, which converts it at each rising edge of K1, 20,000 times a second. DAC8 turns the eight bits back into a voltage: the steps of P2. R1 and C1 smooth the steps into a sine again (P3), a little late. Lower K1's frequency to see the steps grow, or feed the DAC from a counter.

File: `examples/02-Advanced/18-sampling.ohm`
