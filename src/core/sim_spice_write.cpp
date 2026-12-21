// src/core/sim_spice_write.cpp - writeSpice (spice.h): a circuit and its analyses as a SPICE deck that ngspice runs and
// readSpice reads back.  Names become SPICE names: letters, digits, '_' and '.', starting with the element's letter,
// unique whatever their case.  Every semiconductor gets a .model line with all of its parameters.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <set>
#include "library.h"
#include "sim_spice.h"

namespace ohm {
namespace {

using Names = std::map<std::string, std::string>;

std::string clean(const std::string& s) {
    std::string out;
    for (char c : s) out += std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.' ? c : '_';
    return out.empty() ? "_" : out;
}

/// A name not yet taken in any case.
std::string unique(std::string name, std::set<std::string>& taken) {
    std::string n = name;
    for (int k = 2; taken.count(spiceLower(n)) != 0; ++k) n = name + "_" + std::to_string(k);
    taken.insert(spiceLower(n));
    return n;
}

/// The SPICE element letter of a part.
char letterOf(const Component& c) {
    const std::string& t = c.type;
    if (t == "NPN" || t == "PNP") return 'Q';
    if (t == "NMOS" || t == "PMOS" || t == "NMOS4" || t == "PMOS4" || t == "NVDMOS" || t == "PVDMOS") return 'M';
    if (t == "NJFET" || t == "PJFET") return 'J';
    if (t == "OpAmp") return 'B';   // its exact function as a behavioural source
    if (t == "Gate" || t == "Inverter") return 'B';   // its levels without its delay
    if (t == "Switch") return 'R';  // its resistance: 10 milliohm closed, 1 gigaohm open
    if (t == "Laplace") return c.get("output") != 0 ? 'G' : 'E';
    if (t == "T" && c.get("r") > 0) return 'O';
    return t[0];
}

/// v(a,b) and i(x) of an expression with the deck's names.
std::string renameExpr(const std::string& e, const Names& nodes, const Names& parts) {
    std::string out;
    for (size_t p = 0; p < e.size();) {
        const char c = static_cast<char>(std::tolower(static_cast<unsigned char>(e[p])));
        const bool call = (c == 'v' || c == 'i') && (p == 0 || !std::isalnum(static_cast<unsigned char>(e[p - 1]))) &&
                          p + 1 < e.size() && e[p + 1] == '(';
        const size_t close = call ? e.find(')', p) : std::string::npos;
        if (close == std::string::npos) {
            out += e[p++];
            continue;
        }
        std::string list;
        const std::string args = e.substr(p + 2, close - p - 2);
        for (size_t s = 0; s <= args.size();) {
            const size_t comma = std::min(args.find(',', s), args.size());
            const std::string a = spiceTrim(args.substr(s, comma - s));
            const Names& m = c == 'v' ? nodes : parts;
            const auto it = m.find(a);
            list += (list.empty() ? "" : ",") + (it != m.end() ? it->second : a);
            s = comma + 1;
        }
        out += std::string(1, c) + "(" + list + ")";
        p = close + 1;
    }
    return out;
}

/// The model line of a semiconductor: the parameters that differ from the part type's defaults under their SPICE keys,
/// and always the ones whose SPICE default differs from Melange's (a MOSFET's VTO and KP).  A default stays out
/// because some mean something else in SPICE: BV=0 is no breakdown here, breakdown at 0 V there.  W and L are
/// folded into KP; the MOS instance values go on the part's own line.
std::string modelLine(const Component& c, const std::string& name) {
    const TypeInfo* ti = findType(c.type);
    std::string kind = c.type == "D" ? "D" : c.type == "NJFET" ? "NJF" : c.type == "PJFET" ? "PJF" : c.type.substr(0, 4);
    if (c.type == "NVDMOS" || c.type == "PVDMOS") kind = c.type == "PVDMOS" ? "VDMOS(PCHAN" : "VDMOS(NCHAN";
    else if (kind == "NMOS" || kind == "PMOS") kind += "(LEVEL=1";
    else kind += "(";
    std::string line = ".model " + name + " " + kind;
    bool first = kind.back() == '(';
    for (const ParamDef& pd : ti->params) {
        if (pd.name == "parallel" || pd.name == "ad" || pd.name == "as" || pd.name == "pd" || pd.name == "ps") continue;
        const bool always = pd.name == "vth" || pd.name == "kp" || pd.name == "vto" || pd.name == "beta" || pd.name == "is";
        if (!always && c.get(pd.name) == pd.def) continue;
        std::string key = pd.name == "beta" && (c.type == "NPN" || c.type == "PNP") ? "BF" : pd.name == "betaR" ? "BR" : pd.name == "vth" ? "VTO" : pd.name;
        for (char& ch : key) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        line += (first ? "" : " ") + key + "=" + spiceFmt(c.get(pd.name));
        first = false;
    }
    return line + ")";
}

void source(std::string& line, const Component& c) {
    const Wave w = c.wave();
    const double T = w.freq > 0 ? 1 / w.freq : 1;
    switch (w.type) {
        case Wave::Type::DC: line += " DC " + spiceFmt(w.offset); break;
        case Wave::Type::Sine:
            line += " SIN(" + spiceFmt(w.offset) + " " + spiceFmt(w.amplitude) + " " + spiceFmt(w.freq) + " " + spiceFmt(w.td) + " " + spiceFmt(w.theta) + " " +
                    spiceFmt(w.phaseDeg) + ")";
            break;
        case Wave::Type::Pulse:   // a TR or TF of 0 reads back as the .tran step, as in ngspice; PER 0 is one pulse
            line += " PULSE(" + spiceFmt(w.v1) + " " + spiceFmt(w.v2) + " " + spiceFmt(w.td) + " " + spiceFmt(w.tr) + " " + spiceFmt(w.tf) + " " +
                    spiceFmt(w.pw) + " " + spiceFmt(w.per) + ")";
            break;
        case Wave::Type::Pwl:
            line += " PWL(";
            for (size_t k = 0; k < w.points.size(); ++k) line += (k ? " " : "") + spiceFmt(w.points[k].first) + " " + spiceFmt(w.points[k].second);
            line += ")";
            if (w.repeat) line += " R=0";
            if (w.td != 0) line += " TD=" + spiceFmt(w.td);
            break;
        case Wave::Type::Square: {   // high first; edges of 1e-5 of a period
            const double tr = T * 1e-5;
            line += " PULSE(" + spiceFmt(w.offset + w.amplitude) + " " + spiceFmt(w.offset - w.amplitude) + " " + spiceFmt(w.duty * T) + " " +
                    spiceFmt(tr) + " " + spiceFmt(tr) + " " + spiceFmt((1 - w.duty) * T - 2 * tr) + " " + spiceFmt(T) + ")";
            break;
        }
        case Wave::Type::Triangle: {   // one period of corners, repeated
            std::vector<double> ts = { 0, T };
            const double p0 = w.phaseDeg / 360.0 - std::floor(w.phaseDeg / 360.0);
            for (double corner : { 0.25, 0.75 }) {
                const double q = corner - p0;
                const double t = (q - std::floor(q)) * T;
                if (t > 0 && t < T) ts.push_back(t);
            }
            std::sort(ts.begin(), ts.end());
            line += " PWL(";
            for (size_t k = 0; k < ts.size(); ++k) line += (k ? " " : "") + spiceFmt(ts[k]) + " " + spiceFmt(w.at(ts[k]));
            line += ") R=0";
            break;
        }
    }
}

}  // namespace

std::string writeSpice(const Circuit& c, const std::vector<Analysis>& analyses, const std::string& title) {
    std::set<std::string> takenParts, takenNodes{ "0" };
    Names parts, nodes{ { "0", "0" } };
    for (const Component& comp : c.components) {
        const char letter = letterOf(comp);
        std::string n = clean(comp.id);
        if (std::tolower(static_cast<unsigned char>(n[0])) != std::tolower(static_cast<unsigned char>(letter))) n = std::string(1, letter) + n;
        parts[comp.id] = unique(n, takenParts);
        for (const std::string& node : comp.nodes)
            if (nodes.count(node) == 0) nodes[node] = unique(clean(node), takenNodes);
    }
    std::string acSource;
    for (const Analysis& a : analyses)
        if (a.type == Analysis::Type::AC || a.type == Analysis::Type::Noise || (a.type == Analysis::Type::Sens && a.sensAc)) acSource = a.source;

    std::string out = (title.empty() ? std::string("Melange circuit") : title) + "\n";
    std::set<std::string> defs;
    for (const Subcircuit& s : c.subckts)
        if (defs.insert(s.text).second) out += s.text + (s.text.empty() || s.text.back() == '\n' ? "" : "\n");
    std::set<std::string> takenModels;
    std::map<std::string, int> uses;   // how many pins each node has: a gate's supply pins count when others use them
    for (const Component& comp : c.components)
        for (const std::string& n : comp.nodes) ++uses[n];
    for (const Component& comp : c.components) {
        const std::string& id = parts[comp.id];
        std::string line = id;
        auto node = [&](size_t k) { return k < comp.nodes.size() ? nodes[comp.nodes[k]] : std::string("0"); };
        for (size_t k = 0; k < comp.nodes.size() && comp.type != "OpAmp" && findType(comp.type)->digital.empty(); ++k) line += " " + node(k);
        const std::string& t = comp.type;
        if (t == "R" || t == "C" || t == "L") {
            line += " " + spiceFmt(comp.get("value"));
            if (t != "R" && comp.get("ic") != 0) line += " IC=" + spiceFmt(comp.get("ic"));
            for (const char* tc : { "tc1", "tc2" })
                if (comp.get(tc) != 0) line += std::string(" ") + tc + "=" + spiceFmt(comp.get(tc));
        } else if (t == "V" || t == "I") {
            source(line, comp);
            if (comp.id == acSource) line += " AC 1";
        } else if (t == "Switch") {
            line += comp.get("closed") != 0 ? " 0.01" : " 1e9";
        } else if (t == "OpAmp") {   // out = gain (in+ - in-) within vmin..vmax
            line += " " + node(0) + " 0 V={max(min(" + spiceFmt(comp.get("gain")) + "*v(" + node(1) + "," + node(2) + ")," +
                    spiceFmt(comp.get("vmax")) + ")," + spiceFmt(comp.get("vmin")) + ")}";
        } else if (t == "Gate" || t == "Inverter") {   // through its output resistance, a smooth edge at its threshold
            const double high = comp.get("high");
            const size_t n = comp.nodes.size();
            const auto used = [&](size_t k) { return comp.nodes[k] == "0" || uses[comp.nodes[k]] > 1; };
            const bool supplied = n == findType(t)->pins.size() && used(n - 2) && used(n - 1);   // from vdd and vss
            const std::string lo = supplied ? "v(" + node(n - 1) + ")" : "0", span = supplied ? "v(" + node(n - 2) + "," + node(n - 1) + ")" : spiceFmt(high);
            const std::string middle = lo + "+" + spiceFmt(comp.get("threshold")) + "*" + span;
            auto level = [&](size_t k) { return "u(v(" + node(k) + ")-" + middle + ")"; };
            const int kind = static_cast<int>(comp.get("kind"));
            std::string on = level(1);
            if (t == "Gate" && kind / 2 == 0) on = "(" + level(1) + "*" + level(2) + ")";
            if (t == "Gate" && kind / 2 == 1) on = "u(" + level(1) + "+" + level(2) + "-0.5)";
            if (t == "Gate" && kind / 2 == 2) on = "abs(" + level(1) + "-" + level(2) + ")";
            if (t == "Gate" ? kind % 2 != 0 : kind == 0) on = "(1-" + on + ")";
            line += " " + node(0) + " 0 I={(v(" + node(0) + ")-" + lo + "-" + span + "*" + on + ")/" + spiceFmt(comp.get("rout")) + "}";
        } else if (!findType(t)->digital.empty()) {
            const std::string what = t == "Clock" ? "digital clock" : t == "PWM" ? "PWM generator" : t == "MCU" ? "microcontroller" : "flip-flop";
            throw CircuitError(comp.id + ": SPICE has no " + what + "; a circuit with one cannot be written as a SPICE deck");
        } else if (t == "E" || t == "G") {
            line += " " + spiceFmt(comp.get(t == "E" ? "gain" : "gm"));
        } else if (t == "F" || t == "H") {
            line += " " + (parts.count(comp.refs.at(0)) ? parts[comp.refs[0]] : comp.refs[0]) + " " + spiceFmt(comp.get(t == "F" ? "gain" : "r"));
        } else if (t == "T" && comp.get("r") > 0) {   // SPICE's lossy line, of length 1
            const std::string model = unique(clean("m_" + comp.id), takenModels);
            const double z0 = comp.get("z0"), td = comp.get("td");
            out += ".model " + model + " LTRA(LEN=1 R=" + spiceFmt(comp.get("r")) + " L=" + spiceFmt(z0 * td) + " G=0 C=" + spiceFmt(td / z0) + ")\n";
            line += " " + model;
        } else if (t == "T") {
            line += " Z0=" + spiceFmt(comp.get("z0")) + " TD=" + spiceFmt(comp.get("td"));
        } else if (t == "Laplace") {   // as LTspice writes it; ngspice has no such source
            line += " Laplace=" + (comp.get("gain") == 1 ? comp.expr : spiceFmt(comp.get("gain")) + "*(" + comp.expr + ")");
        } else if (t == "K") {
            line += " " + parts[comp.refs.at(0)] + " " + parts[comp.refs.at(1)] + " " + spiceFmt(comp.get("k"));
        } else if (t == "B") {
            line += std::string(comp.get("output") != 0 ? " I={" : " V={") + renameExpr(comp.expr, nodes, parts) + "}";
        } else if (t == "X") {
            const Subcircuit* def = nullptr;
            for (const Subcircuit& s : c.subckts)
                if (s.name == spiceLower(comp.subckt)) def = &s;
            line += " " + (def ? subcktTitle(*def) : comp.subckt);
            for (const auto& [name, value] : comp.params) line += " " + name + "=" + spiceFmt(value);
        } else {   // a semiconductor and its own model
            if (t == "NMOS" || t == "PMOS") line += " " + node(2);   // the bulk on the source
            const std::string model = unique(clean(comp.model.empty() ? "m_" + comp.id : comp.model), takenModels);
            out += modelLine(comp, model) + "\n";
            line += " " + model;
            if (t == "NVDMOS" || t == "PVDMOS") {
                if (comp.get("parallel") != 1) line += " m=" + spiceFmt(comp.get("parallel"));
            } else if (t.find("MOS") != std::string::npos)
                for (const char* k : { "ad", "as", "pd", "ps" })
                    if (comp.get(k) != 0) line += std::string(" ") + k + "=" + spiceFmt(comp.get(k));
        }
        out += line + "\n";
    }
    if (c.temp != 27) out += ".temp " + spiceFmt(c.temp) + "\n";
    bool gear = false;
    for (const Analysis& a : analyses) {
        if (a.type == Analysis::Type::OP) out += ".op\n";
        if (a.type == Analysis::Type::DC) {
            if (parts.count(a.part) == 0 || a.param != "offset" || a.sweep.scale != Sweep::Scale::Linear)
                throw CircuitError("Only a linear sweep of a source's value can be written as .dc");
            const double step = a.sweep.points > 1 ? (a.sweep.stop - a.sweep.start) / (a.sweep.points - 1) : 1;
            out += ".dc " + parts[a.part] + " " + spiceFmt(a.sweep.start) + " " + spiceFmt(a.sweep.stop) + " " + spiceFmt(step) + "\n";
        }
        if (a.type == Analysis::Type::Sens)
            out += ".sens " + (a.outputCurrent ? "i(" + parts[a.output] + ")" : "v(" + nodes[a.output] + (a.outputRef.empty() ? "" : "," + nodes[a.outputRef]) + ")") +
                   (a.sensAc ? std::string(" ac ") + (a.sweep.scale == Sweep::Scale::Decade ? "dec" : a.sweep.scale == Sweep::Scale::Octave ? "oct" : "lin") + " " +
                                   std::to_string(a.sweep.points) + " " + spiceFmt(a.sweep.start) + " " + spiceFmt(a.sweep.stop)
                             : std::string()) + "\n";
        if (a.type == Analysis::Type::TF)
            out += ".tf " + (a.outputCurrent ? "i(" + parts[a.output] + ")" : "v(" + nodes[a.output] + (a.outputRef.empty() ? "" : "," + nodes[a.outputRef]) + ")") + " " +
                   parts[a.source] + "\n";
        if (a.type == Analysis::Type::Noise)
            out += ".noise v(" + nodes[a.output] + (a.outputRef.empty() ? "" : "," + nodes[a.outputRef]) + ") " + parts[a.source] + " " +
                   (a.sweep.scale == Sweep::Scale::Decade ? "dec" : a.sweep.scale == Sweep::Scale::Octave ? "oct" : "lin") + " " +
                   std::to_string(a.sweep.points) + " " + spiceFmt(a.sweep.start) + " " + spiceFmt(a.sweep.stop) + "\n";
        if (a.type == Analysis::Type::AC)
            out += std::string(".ac ") + (a.sweep.scale == Sweep::Scale::Decade ? "dec" : a.sweep.scale == Sweep::Scale::Octave ? "oct" : "lin") + " " +
                   std::to_string(a.sweep.points) + " " + spiceFmt(a.sweep.start) + " " + spiceFmt(a.sweep.stop) + "\n";
        if (a.type == Analysis::Type::Tran) {
            out += ".tran " + spiceFmt(a.tstep) + " " + spiceFmt(a.tstop) + " 0 " + spiceFmt(a.tmax > 0 ? a.tmax : a.tstep) + (a.uic ? " uic" : "") + "\n";
            gear = gear || a.gear;
        }
    }
    if (gear) out += ".options method=gear\n";
    return out + ".end\n";
}

}  // namespace ohm
