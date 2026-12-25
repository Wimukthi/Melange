// src/app/help_text.cpp - the sentences that explain the palette, the property boxes and the tools.
#include "help_text.h"

#include <map>

namespace ohm {

namespace {

const std::string kPrefixes = " Short forms: k = 1000, M = million, m = thousandth, u = millionth, n, p.";

}  // namespace

std::string fieldHint(const std::string& key, const std::string& unit, const std::string& type) {
    if (key == "id") return "The name of this part in the circuit. No two parts may have the same.";
    if (key == "net") return "Every label with the same name is connected, without a wire between them.";
    if (key == "model") return "The type of the real part. Click to choose one from the library.";
    if (key == "sheet") return "The sheet this block stands for.";
    if (key == "text" && type.empty()) return "Any text; it changes nothing in the circuit.";
    if (key == "expr" && type == "MCU")
        return "What it does at every tick: statements such as out1 = in1 or n = n + 1, apart by ';'. It reads in1..in4 (0 or 1), "
               "vin1..vin4 (volts) and time; it sets out1..out4, or pwm1..pwm4 (0 to 1) for a PWM output.";
    if (key == "rate") return "How many times a second the program runs: once per tick." + kPrefixes;
    if (key == "pwmfreq") return "The frequency of an output the program sets with pwm1..pwm4." + kPrefixes;
    if (key == "high" && type != "Logic")
        return "Its high level while its + and - pins are open. Wire them to a supply and it switches between those instead.";
    if (key == "td" && type != "T") return "How long it stays low before the first period." + kPrefixes;
    if (key == "expr" && type == "B") return "A formula. V(name) is the voltage of a net or probe, I(R1) the current of a part, time the time in seconds.";
    if (key == "expr" && type == "Laplace")
        return "The gain from input to output, as a ratio of powers of s. 1/(1+s*T) is a low-pass with the time constant T, s*T/(1+s*T) a high-pass, 1/s an integrator, exp(-s*T) a delay of T.";
    if (key == "z0") return "The impedance a wave meets in the line: 50 or 75 ohms for coax, about 100 for a twisted pair. A load of the same value sends nothing back.";
    if (key == "td" && type == "T") return "How long a signal takes from one end to the other: about 5 ns for each metre of cable." + kPrefixes;
    if (key == "r" && type == "T") return "The resistance of the conductor from end to end. 0: no losses." + kPrefixes;
    if (key == "expr") return "The corners of the waveform: a time, its value, the next time, its value, and so on.";
    if (key.rfind("ref", 0) == 0) return type == "K" ? "The name of one of the two coupled inductors." : "The name of the voltage source whose current controls this.";
    if (key == "source") return "The name of the source that is varied.";
    if (key == "output" || key == "outputRef")
        return key == "output" ? "The name of the probe or net to look at." : "The net it is measured against. Empty: ground.";
    if (key == "part") return "The name of the part that is varied.";
    if (key == "param") return "Which of its values is varied. Empty: the main one, such as the resistance.";
    if (key == "step") return "Runs the analysis once for each of several values of this part and draws the curves together. temp steps the temperature.";
    if (key == "stepParam") return "Which of the part's values is stepped. Empty: the main one.";
    if (key == "stepList") return "The values, with a space between them." + kPrefixes;
    if (key == "stepFrom") return "The first value." + kPrefixes;
    if (key == "stepTo") return "The last value." + kPrefixes;
    if (key == "stepRuns") return "How many values, both ends included: 2 to 200.";
    if (key == "tolPick")
        return "Random: many builds, any value within its tolerance as likely (Monte Carlo). Bell curve: most values near the middle, the tolerance is 3 sigma. "
               "Worst case: the values at the ends of their tolerances.";
    if (key == "tolBuilds") return "How many circuits are built and run: 2 to 1000. More show the rare ones.";
    if (key == "tolR" || key == "tolC" || key == "tolL")
        return std::string("How far every ") + (key == "tolR" ? "resistor" : key == "tolC" ? "capacitor" : "inductor") + " may be from its value, up or down, in percent. 0: exact.";
    if (key == "tolOwn") return "Parts with a tolerance of their own, in percent, with commas between: any part, also a source or a transistor.";
    if (key == "points") return "How many points are computed. More are smoother, and slower.";
    if (key == "tstop") return "How much time is simulated." + kPrefixes;
    if (key == "tstep") return "The time between two points of the result." + kPrefixes;
    if (key == "tmax") return "The largest step of the computation. 0: chosen for you.";
    if (type == "ac" || type == "noise") {
        if (key == "start") return "The lowest frequency." + kPrefixes;
        if (key == "stop") return "The highest frequency." + kPrefixes;
    }
    if (key == "ic") return "What it holds at the start." + kPrefixes;
    if (key == "freq") return "How many times a second it repeats." + kPrefixes;
    if (key == "amplitude") return "From the middle to the peak." + kPrefixes;
    if (key == "offset") return "The steady part; for DC, the value itself." + kPrefixes;
    if (key == "duty") return "How much of each period it is high.";
    if (unit == "Ohm") return "In ohms; the sign is not needed." + kPrefixes;
    if (unit == "F") return "In farads: most capacitors are in p, n or u." + kPrefixes;
    if (unit == "H") return "In henries." + kPrefixes;
    if (unit == "V") return "In volts." + kPrefixes;
    if (unit == "A") return "In amperes." + kPrefixes;
    if (unit == "Hz") return "In hertz." + kPrefixes;
    if (unit == "s") return "In seconds." + kPrefixes;
    return "A number." + kPrefixes;
}

std::vector<EditHelp::Example> fieldExamples(const std::string& key, const std::string& unit, const std::string& type) {
    if (key == "net") return { { "Vcc", "A supply" }, { "out", "The output" } };
    if (key == "expr" && type == "MCU")
        return { { "out1 = in1 && in2", "out1 is high while in1 and in2 are" },
                 { "n = n + 1; if (n >= 5000) n = 0; out1 = n < 2500", "Blinks out1: on for 2500 ticks, off for 2500" },
                 { "pwm1 = vin1 / 5", "out1 is PWM; its duty follows the voltage at in1" },
                 { "if (in1 && !last) count = count + 1; last = in1; out2 = count >= 3", "Counts the rising edges at in1" } };
    if (key == "expr" && type == "B")
        return { { "2 * V(in)", "Twice the voltage of the net in" }, { "sin(2*pi*1000*time)", "A 1 kHz sine" }, { "V(a) > V(b) ? 5 : 0", "A comparator: 5 V or 0 V" } };
    if (key == "expr" && type == "Laplace")
        return { { "1/(1+s*1m)", "Low-pass, 159 Hz: like 1 k and 1 uF" }, { "1/(1+s*0.2m+(s*0.2m)^2)", "Second-order low-pass, 796 Hz" }, { "s*1m/(1+s*1m)", "High-pass, 159 Hz" },
                 { "2+100/s", "A controller: proportional 2, integral 100" }, { "exp(-s*1m)", "A delay of 1 ms" } };
    if (key == "z0") return { { "50", "Coax, instruments" }, { "75", "Television coax" }, { "100", "Twisted pair" } };
    if (key == "td" && type == "T") return { { "5n", "1 m of cable" }, { "500n", "100 m of cable" }, { "150p", "2 cm of track" } };
    if (key == "expr") return { { "0 0 1m 5 2m 0", "Up to 5 in 1 ms, down again by 2 ms" }, { "0 0 1m 0 1m 5", "A step to 5 after 1 ms" } };
    if (key == "stepList") return { { "1k 2.2k 4.7k 10k", "Four resistances" }, { "10n 100n 1u", "Three capacitances" }, { "4.5 5 5.5", "A 5 V supply and 10 % either way" } };
    if (key == "stepRuns") return { { "5", "A few curves" }, { "20", "A dense family" } };
    if (key == "tolBuilds") return { { "100", "The usual spread" }, { "1000", "The rare ones too" } };
    if (key == "tolOwn") return { { "R1 0.1", "R1 is a 0.1 % part" }, { "V1 5, Q1 beta 50", "A 5 V supply that may be 5 % off, a transistor's gain 50 %" } };
    if (key == "tolR") return { { "1", "Metal film" }, { "5", "Carbon film" }, { "0.1", "Precision" } };
    if (key == "tolC") return { { "5", "Film, C0G" }, { "10", "Ceramic X7R" }, { "20", "Electrolytic" } };
    if (key == "tolL") return { { "10", "Usual" }, { "20", "Power inductors" } };
    if (key == "points") return { { "10", "Quick" }, { "50", "Smooth" } };
    if (key == "duty") return { { "50", "As long high as low" }, { "10", "Short pulses" } };
    if (unit == "Ohm") return { { "220", "220 ohms" }, { "4.7k", "4700 ohms" }, { "1M", "1 million ohms" } };
    if (unit == "F") return { { "22p", "22 picofarads" }, { "100n", "100 nanofarads = 0.1 uF" }, { "10u", "10 microfarads" } };
    if (unit == "H") return { { "10u", "10 microhenries" }, { "1m", "1 millihenry" } };
    if (unit == "V") return { { "5", "5 volts" }, { "100m", "0.1 volt" } };
    if (unit == "A") return { { "20m", "20 milliamperes" }, { "1", "1 ampere" } };
    if (unit == "Hz") return { { "50", "50 hertz" }, { "1k", "1000 hertz" }, { "1M", "1 million hertz" } };
    if (unit == "s") return { { "10u", "10 microseconds" }, { "1m", "1 millisecond" }, { "2", "2 seconds" } };
    return {};
}

std::string placeTip(Act act, const std::string& kind) {
    switch (act) {
        case Act::Select: return "Select, move and change parts";
        case Act::Wire: return "Draw wires: click a pin, then another pin";
        case Act::WireBus: return "Draw a bus: one thick line for many nets";
        case Act::PlaceGround: return "Ground, 0 V: every circuit needs at least one";
        case Act::PlaceProbe: return "Probe: shows the voltage of a point on the scope";
        case Act::PlaceLabel: return "Net label: labels of the same name are connected without a wire";
        case Act::PlaceNote: return "Text: a remark on the drawing";
        case Act::FindPart: return "More microcontrollers: every chip and board you can program in C";
        case Act::NewComponent: return "New part: make a component of your own from its SPICE model";
        case Act::PlaceSheet: return "Sheet: a block with a circuit of its own inside";
        case Act::PlacePort: return "Port: a pin of the block, placed inside its sheet";
        default: break;
    }
    static const std::map<std::string, const char*> kTips = {
        { "R", "Resistor: limits the current" },
        { "C", "Capacitor: stores charge; passes AC, blocks DC" },
        { "L", "Inductor: a coil; resists changes of the current" },
        { "V", "Voltage source: a battery, a supply or a signal generator" },
        { "I", "Current source: a fixed current whatever the voltage" },
        { "D", "Diode: current flows one way only; Zeners and LEDs too" },
        { "LED", "LED: a diode that lights up with its current; give it a resistor" },
        { "NPN", "NPN transistor: a small base current switches a large one" },
        { "PNP", "PNP transistor: as NPN, with the opposite polarity" },
        { "NMOS", "N-channel MOSFET: a switch the gate voltage closes" },
        { "PMOS", "P-channel MOSFET: closes when the gate is below the source" },
        { "NVDMOS", "N-channel power MOSFET: a switch for large currents, with its body diode" },
        { "PVDMOS", "P-channel power MOSFET: as the N-channel one, upside down" },
        { "NJFET", "N-channel JFET: on until the gate goes negative" },
        { "PJFET", "P-channel JFET: on until the gate goes positive" },
        { "E", "Ideal amplifier: output voltage = gain x input voltage" },
        { "G", "Voltage-controlled current: output current = gm x input voltage" },
        { "F", "Current-controlled current: output = gain x a source's current" },
        { "H", "Current-controlled voltage: output = r x a source's current" },
        { "K", "Coupling: makes a transformer of two inductors" },
        { "B", "Formula source: its voltage or current is a formula you type" },
        { "T", "Transmission line: a cable, with its delay and reflections" },
        { "Laplace", "Transfer function: a filter or controller given by its formula in s" },
        { "OpAmp", "Op-amp: amplifies the difference of its two inputs" },
        { "Switch", "Switch: double-click it to open or close it" },
        { "Gate", "Logic gate: AND, OR, NAND, NOR, XOR or XNOR, chosen in its properties" },
        { "Inverter", "Inverter: high in gives low out" },
        { "DFF", "D flip-flop: keeps its input at each clock edge" },
        { "JKFF", "JK flip-flop: set, reset or toggle at each clock edge" },
        { "Clock", "Clock: a digital square wave that drives counters and flip-flops" },
        { "PWM", "PWM generator: pulses whose width follows the input voltage" },
        { "MCU", "Simple microcontroller: a few statements you type decide its outputs" },
        { "Micro", "Arduino Uno: a microcontroller board that runs the C program you write" },
        { "X", "Subcircuit: a chip or a module from the library" },
    };
    const auto it = kTips.find(kind);
    if (it != kTips.end()) return it->second;
    const TypeInfo* t = findType(kind);
    return t == nullptr ? std::string() : t->title;
}

std::string toolHint(const UiState& s) {
    if (s.mode == Mode::Wire)
        return s.wireStarted ? "Click a pin or a wire to finish, an empty point to turn a corner.   Right click: other way round   Esc: stop"
                             : "Click where the wire starts.   Esc: back to Select";
    if (s.mode == Mode::Place && s.placeModel == kPlaceBlock) return "Click to put the block down.   Esc: back to Select";
    if (s.mode == Mode::Place) return "Click to place it.   Right click: turn it   Esc: back to Select";
    if (s.view.probing) return "Click a wire for its voltage or a part for its current.   Esc: done";
    return {};
}

}  // namespace ohm
