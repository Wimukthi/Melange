# Live simulation

[Documentation](README.md) › Live simulation

Live mode is Melange's signature: the circuit runs continuously, like a circuit on a bench with a scope attached, and
responds the moment you change something.

## Running

Press **Run** in the toolbar. **Stop** stops it, **Restart** starts again from t = 0. A circuit runs as soon as it is
opened unless you turn that off (Settings › Simulation › Run at once).

Simulated time advances so that the scope sweeps a screen in about two seconds at most, whatever the time base. A
1 µs/div circuit and a 100 ms/div circuit both look like a real scope.

The status bar shows the simulated time `t` and the time `step`. Each circuit keeps its own step and time base in its
file. A new circuit starts with the ones in Settings › Simulation.

## Probes and the scope

Place a **probe** (key **T**) on any net; each probe gets its own colour and its own trace.

![The scope with three probes on a microcontroller circuit](images/mcu.png)

| Feature | How |
|---|---|
| Time base | the − and + buttons, or the wheel over the scope (1-2-5 steps) |
| Volts per division | chosen for each trace automatically, shown by its name |
| Trigger | on the first probe's rising edge, so periodic signals stand still |
| Readouts | min, max, peak-to-peak, mean and frequency of every trace |
| Cursor readout | hover the scope to read time and voltage under the mouse |
| Pause | the Pause button or **Space**: freezes the picture, the circuit keeps running |

## Seeing the circuit work

While it runs:

- **Wires are coloured by voltage**: green for positive, grey near zero, red for negative, brighter for larger.
- **Current dots** move through two-terminal parts at a speed that follows the current.
- **Hover** a wire to read its voltage, or a part to read its current (and for two-terminal parts the voltage across
  it), in the status bar.
- **Hover a pin** for its name, net and voltage in a tag beside it.
- The right panel lists every probe's present reading.

Each of these can be turned off or tuned in Settings › Drawing.

## Changing things while it runs

Every edit goes into the running simulation.

- **Values**: click a part and type a new value, or turn the wheel over a field. The simulation goes on from where
  it was, with the new value.
- **Switches**: double-click to open or close them.
- **Structure**: adding, removing or rewiring parts restarts the simulation with the new circuit, keeping the time
  base.

This is the quickest way to get a feel for a circuit: turn a resistor and watch the gain, the bias point or the
oscillation frequency move.

## The Bode plot

The **Bode** tab shows the gain (dB) and phase of every probe from 10 Hz to 1 MHz, 200 points, driven by the first
source that is not DC. It is computed in the background after every change of the circuit, so the window never waits
for it; until the new result is ready the old curves stay.

![The Bode plot of the Sallen-Key low-pass filter](images/bode.png)

For a sweep with your own range, source or output, use an [AC analysis](analyses.md#ac-sweep).

## When something goes wrong

A circuit that cannot be solved (a node connected to nothing that sets its voltage, two voltage sources in parallel, a
loop of inductors and sources) stops the run with a message in plain words in the status bar and the Messages tab,
naming the node or part when it can. Melange never crashes because of a circuit.

Half-drawn circuits still solve: every node has a tiny conductance (1 pS) to ground, so a part with an open pin does
not stop the simulation.
