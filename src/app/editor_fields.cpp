// src/app/editor_fields.cpp - the properties of a part: fields, setField, stepField, toggleSwitch.
#include "editor_internal.h"

#include "../core/sim_devices.h"  // the simulator's own component validation

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace ohm {

namespace {

const char* waveName(Wave::Type t) {
    switch (t) {
        case Wave::Type::DC: return "DC";
        case Wave::Type::Sine: return "Sine";
        case Wave::Type::Square: return "Square";
        case Wave::Type::Triangle: return "Triangle";
    }
    return "DC";
}

Wave::Type nextWaveType(Wave::Type t) {
    switch (t) {
        case Wave::Type::DC: return Wave::Type::Sine;
        case Wave::Type::Sine: return Wave::Type::Square;
        case Wave::Type::Square: return Wave::Type::Triangle;
        case Wave::Type::Triangle: return Wave::Type::DC;
    }
    return Wave::Type::DC;
}

Wave::Type prevWaveType(Wave::Type t) {
    switch (t) {
        case Wave::Type::DC: return Wave::Type::Triangle;
        case Wave::Type::Sine: return Wave::Type::DC;
        case Wave::Type::Square: return Wave::Type::Sine;
        case Wave::Type::Triangle: return Wave::Type::Square;
    }
    return Wave::Type::DC;
}

bool parseWaveText(const std::string& text, Wave::Type& out) {
    for (Wave::Type t : {Wave::Type::DC, Wave::Type::Sine, Wave::Type::Square, Wave::Type::Triangle}) {
        std::string lower;
        for (char c : std::string(waveName(t))) lower += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        std::string in;
        for (char c : text) in += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (lower == in) {
            out = t;
            return true;
        }
    }
    return false;
}

/// The editable number of a part that a field key names, or null when the key does not apply to
/// this part's kind and waveform.
double* fieldSlot(Part& q, const std::string& key) {
    if (q.type != Part::Type::Component) return nullptr;
    Component& c = q.comp;
    const bool source = c.kind == Kind::V || c.kind == Kind::I;
    if (key == "value") return (c.kind == Kind::R || c.kind == Kind::C || c.kind == Kind::L) ? &c.value : nullptr;
    if (key == "ic") return (c.kind == Kind::C || c.kind == Kind::L) ? &c.ic : nullptr;
    if (key == "offset") return source ? &c.wave.offset : nullptr;
    if (key == "amplitude") return source && c.wave.type != Wave::Type::DC ? &c.wave.amplitude : nullptr;
    if (key == "freq") return source && c.wave.type != Wave::Type::DC ? &c.wave.freq : nullptr;
    if (key == "phaseDeg")
        return source && (c.wave.type == Wave::Type::Sine || c.wave.type == Wave::Type::Triangle) ? &c.wave.phaseDeg
                                                                                                  : nullptr;
    if (key == "duty") return source && c.wave.type == Wave::Type::Square ? &c.wave.duty : nullptr;
    if (key == "is") return (c.kind == Kind::D || c.kind == Kind::NPN || c.kind == Kind::PNP) ? &c.is : nullptr;
    if (key == "n") return c.kind == Kind::D ? &c.n : nullptr;
    if (key == "beta") return (c.kind == Kind::NPN || c.kind == Kind::PNP) ? &c.beta : nullptr;
    if (key == "betaR") return (c.kind == Kind::NPN || c.kind == Kind::PNP) ? &c.betaR : nullptr;
    if (key == "vth") return c.kind == Kind::NMOS ? &c.vth : nullptr;
    if (key == "kp") return c.kind == Kind::NMOS ? &c.kp : nullptr;
    if (key == "gain") return c.kind == Kind::OpAmp ? &c.gain : nullptr;
    if (key == "vmax") return c.kind == Kind::OpAmp ? &c.vmax : nullptr;
    if (key == "vmin") return c.kind == Kind::OpAmp ? &c.vmin : nullptr;
    return nullptr;
}

/// The E12 series; steps move from one value to the next, decade by decade.
double stepE12(double v, int steps) {
    static const double kSeries[12] = {1, 1.2, 1.5, 1.8, 2.2, 2.7, 3.3, 3.9, 4.7, 5.6, 6.8, 8.2};
    const int dir = steps > 0 ? 1 : -1;
    for (int s = 0; s < std::abs(steps); ++s) {
        if (!(v > 0)) break;
        const int d = static_cast<int>(std::floor(std::log10(v)));
        const double scale = std::pow(10.0, d);
        const double m = v / scale;  // in [1, 10)
        bool moved = false;
        if (dir > 0) {
            for (int i = 0; i < 12; ++i)
                if (kSeries[i] > m + 1e-6) {
                    v = kSeries[i] * scale;
                    moved = true;
                    break;
                }
            if (!moved) v = scale * 10;
        } else {
            for (int i = 11; i >= 0; --i)
                if (kSeries[i] < m - 1e-6) {
                    v = kSeries[i] * scale;
                    moved = true;
                    break;
                }
            if (!moved) v = scale / 10 * 8.2;
        }
    }
    return v;
}

Field makeField(const std::string& key, const std::string& label, const std::string& unit,
                const std::string& text, bool choice) {
    Field f;
    f.key = key;
    f.label = label;
    f.unit = unit;
    f.text = text;
    f.choice = choice;
    return f;
}

}  // namespace

std::vector<Field> Editor::fields(int part) const {
    std::vector<Field> out;
    if (part < 0 || part >= static_cast<int>(p->doc.parts.size())) return out;
    const Part& q = p->doc.parts[part];
    out.push_back(makeField("id", "Name", "", q.comp.id, false));
    if (q.type != Part::Type::Component) return out;
    const Component& c = q.comp;
    auto num = [&](const char* key, const char* label, const char* unit, double v) {
        out.push_back(makeField(key, label, unit, formatValue(v), false));
    };
    switch (c.kind) {
        case Kind::R:
            num("value", "Resistance", "Ohm", c.value);
            break;
        case Kind::C:
            num("value", "Capacitance", "F", c.value);
            num("ic", "Initial voltage", "V", c.ic);
            break;
        case Kind::L:
            num("value", "Inductance", "H", c.value);
            num("ic", "Initial current", "A", c.ic);
            break;
        case Kind::V:
        case Kind::I:
            out.push_back(makeField("wave", "Waveform", "", waveName(c.wave.type), true));
            num("offset", "Offset", "V", c.wave.offset);
            if (c.wave.type != Wave::Type::DC) {
                num("amplitude", "Amplitude", "V", c.wave.amplitude);
                num("freq", "Frequency", "Hz", c.wave.freq);
                if (c.wave.type == Wave::Type::Sine || c.wave.type == Wave::Type::Triangle)
                    num("phaseDeg", "Phase", "deg", c.wave.phaseDeg);
                if (c.wave.type == Wave::Type::Square) num("duty", "Duty", "%", c.wave.duty * 100);
            }
            break;
        case Kind::D:
            num("is", "Saturation current", "A", c.is);
            num("n", "Emission coefficient", "", c.n);
            break;
        case Kind::NPN:
        case Kind::PNP:
            num("is", "Saturation current", "A", c.is);
            num("beta", "Current gain", "", c.beta);
            num("betaR", "Reverse current gain", "", c.betaR);
            break;
        case Kind::NMOS:
            num("vth", "Threshold voltage", "V", c.vth);
            num("kp", "Transconductance", "S", c.kp);
            break;
        case Kind::OpAmp:
            num("gain", "Open-loop gain", "", c.gain);
            num("vmax", "Output maximum", "V", c.vmax);
            num("vmin", "Output minimum", "V", c.vmin);
            break;
        case Kind::Switch:
            out.push_back(makeField("closed", "State", "", c.closed ? "Closed" : "Open", true));
            break;
    }
    return out;
}

bool Editor::setField(int part, const std::string& key, const std::string& text, std::string& error) {
    Impl& I = *p;
    if (part < 0 || part >= static_cast<int>(I.doc.parts.size())) {
        error = "There is no part " + std::to_string(part);
        return false;
    }
    Part& q = I.doc.parts[part];
    if (key == "id") {
        if (text.empty()) {
            error = "The name is empty";
            return false;
        }
        for (const Part& other : I.doc.parts)
            if (&other != &q && other.comp.id == text) {
                error = "Another part is already named " + text;
                return false;
            }
        if (q.comp.id == text) return true;  // nothing changes
        I.preEdit = I.doc;
        q.comp.id = text;
        ++I.structureRev;  // node names are built from ids, so the simulation must restart
        I.pushUndo();
        return true;
    }
    if (key == "wave" || key == "closed") {
        Component& c = q.comp;
        if (key == "wave") {
            if (q.type != Part::Type::Component || (c.kind != Kind::V && c.kind != Kind::I)) {
                error = "This part has no waveform";
                return false;
            }
            Wave::Type next = c.wave.type;
            if (text.empty()) next = nextWaveType(c.wave.type);
            else if (!parseWaveText(text, next)) {
                error = "Unknown waveform: " + text;
                return false;
            }
            if (next == c.wave.type) return true;  // nothing changes
            I.preEdit = I.doc;
            c.wave.type = next;
            ++I.valueRev;
            I.pushUndo();
            return true;
        }
        if (q.type != Part::Type::Component || c.kind != Kind::Switch) {
            error = "This part is not a switch";
            return false;
        }
        bool next = c.closed;
        if (text.empty()) next = !c.closed;
        else if (text == "closed" || text == "Closed" || text == "1") next = true;
        else if (text == "open" || text == "Open" || text == "0") next = false;
        else {
            error = "Unknown state: " + text;
            return false;
        }
        if (next == c.closed) return true;  // nothing changes
        I.preEdit = I.doc;
        c.closed = next;
        ++I.valueRev;
        I.pushUndo();
        return true;
    }
    double* slot = fieldSlot(q, key);
    if (!slot) {
        error = "This part has no field named " + key;
        return false;
    }
    if (text == formatValue(key == "duty" ? *slot * 100 : *slot)) return true;  // untouched text must not round the value
    double v = 0;
    if (!parseValue(text, v)) {
        error = "Not a value: " + text;
        return false;
    }
    if (key == "duty") {
        if (!(v >= 0 && v <= 100)) {
            error = "Duty must be between 0 and 100 %";
            return false;
        }
        v /= 100;
    }
    if (key == "freq" && !(v > 0)) {
        error = "The frequency must be greater than 0";
        return false;
    }
    if (v == *slot) return true;  // nothing changes
    I.preEdit = I.doc;
    const Component backup = q.comp;
    *slot = v;
    // The very checks the simulator makes on every component.
    Component trial = q.comp;
    trial.nodes.assign(static_cast<size_t>(ed::pinCount(q)), "x");
    try {
        sim::validateComponent(trial);
    } catch (const CircuitError& e) {
        q.comp = backup;
        error = e.what();
        return false;
    }
    ++I.valueRev;
    I.pushUndo();
    return true;
}

void Editor::stepField(int part, const std::string& key, int steps) {
    Impl& I = *p;
    if (steps == 0 || part < 0 || part >= static_cast<int>(I.doc.parts.size())) return;
    Part& q = I.doc.parts[part];
    if (q.type != Part::Type::Component) return;
    Component& c = q.comp;
    if (key == "wave" && (c.kind == Kind::V || c.kind == Kind::I)) {
        I.preEdit = I.doc;
        for (int s = 0; s < steps; ++s) c.wave.type = nextWaveType(c.wave.type);
        for (int s = 0; s < -steps; ++s) c.wave.type = prevWaveType(c.wave.type);
        ++I.valueRev;
        I.pushUndo();
        return;
    }
    if (key == "closed" && c.kind == Kind::Switch) {
        I.preEdit = I.doc;
        for (int s = 0; s < steps; ++s) c.closed = !c.closed;
        for (int s = 0; s < -steps; ++s) c.closed = !c.closed;
        ++I.valueRev;
        I.pushUndo();
        return;
    }
    double* slot = fieldSlot(q, key);
    if (!slot) return;
    const double old = *slot;
    double v = old;
    if (key == "duty")
        v = std::clamp(old * 100 + 5.0 * steps, 0.0, 100.0) / 100.0;
    else if (key == "value")
        v = stepE12(old, steps);
    else
        v = old * std::pow(1.1, steps);  // the others by 10 % per step
    if (v == old) return;  // nothing changed
    I.preEdit = I.doc;
    *slot = v;
    ++I.valueRev;
    I.pushUndo();
}

void Editor::toggleSwitch(int part) {
    Impl& I = *p;
    if (part < 0 || part >= static_cast<int>(I.doc.parts.size())) return;
    Part& q = I.doc.parts[part];
    if (q.type != Part::Type::Component || q.comp.kind != Kind::Switch) return;
    I.preEdit = I.doc;
    q.comp.closed = !q.comp.closed;
    ++I.valueRev;
    I.pushUndo();
}

}  // namespace ohm