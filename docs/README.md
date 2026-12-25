# Melange documentation

A native Windows circuit simulator: draw a circuit, press Run, and watch it work.

![Melange](images/window.png)

## Learn

1. **[Getting started](getting-started.md)**: install Melange, build a first circuit, read the scope.
2. **[A tour of the window](tour.md)**: what each part of the window does.
3. **[Drawing circuits](drawing.md)**: parts, wires, net labels, buses, sheets, notes, the part search.
4. **[The drawing assistant](assistant.md)**: tips, fixes, what comes next and ready-made blocks while you draw, without any AI.
5. **[Live simulation](live-simulation.md)**: running, the scope and its tools, the Bode plot, changing values while it runs.
6. **[Analyses](analyses.md)**: operating point, transient, AC, DC sweep, noise, transfer function, sensitivity,
   and the waveform viewer.
7. **[Digital parts](digital.md)**: gates, flip-flops, clocks, PWM, logic chips.
8. **[Microcontrollers in C](microcontrollers.md)**: Arduino, AVR, PIC, STM32, ESP32 and more, their programs and the program editor.
9. **[Working with an AI](ai.md)**: ask about a circuit, [fix a problem](ai/fix.md), [reach a goal](ai/goal.md),
   [draw from words](ai/draw.md), [write formulas and programs](ai/write.md), [teach Melange a tip](ai/tip.md).

## Reference

- **[Parts and libraries](parts.md)**: every part type and its settings, the library files, switching supplies, your own models.
- **[Making your own component](components.md)**: a part that is not in the library, from its datasheet (by hand or with an AI), a drawing or its maker's SPICE model.
- **[Real parts](real-parts.md)**: Real mode, with capacitors' ESR and ESL, inductors' winding resistance, sources' internal resistance, ratings (overloaded parts glow and burn out), self-heating, noise, nonlinear capacitors, inductors and supplies, and real builds on the scope.
- **[Import and export](import-export.md)**: KiCad, LTspice and SPICE files in; SPICE, PDF, SVG and print out.
- **[Settings and colour schemes](settings.md)**: every setting and where it is kept.
- **[Keyboard and mouse](shortcuts.md)**: every shortcut.
- **[Examples](examples.md)**: the circuits that come with Melange.
- **[The .ohm file format](file-format.md)**: Melange's circuit files.
- **[Command line](command-line.md)**: opening files and making pictures from scripts.

## Inside

- **[How the engine works](engine.md)**: the simulator's methods and how it is checked against ngspice.
- **[Building from source](building.md)**: toolchain, tests, project layout, code rules.
- **[SPEC.md](../SPEC.md)**: the complete technical specification.
- **[ROADMAP.md](../ROADMAP.md)**: what was built, phase by phase.
