// src/app/ai_write_place.cpp - ai_write.h: the place in the circuit a text is for - its part, what can be read there, in
// words for the AI - and the text put into it, for good or for a trial.
#include "ai_write.h"

#include "app.h"
#include "scope_math.h"

#include <algorithm>
#include <map>
#include <sstream>

namespace ohm {

namespace {

constexpr size_t kMostNets = 80;

std::vector<std::string> pathOf(const std::string& full) {
    std::vector<std::string> ids;
    std::istringstream in(full);
    for (std::string id; std::getline(in, id, '.');) ids.push_back(id);
    return ids;
}

bool takes(const Component& c, AiWriteKind k) {
    return k == AiWriteKind::Program ? c.type == "MCU" : k == AiWriteKind::Expression ? c.type == "B" : k == AiWriteKind::Waveform && (c.type == "V" || c.type == "I");
}

}  // namespace

std::vector<std::string> aiWriteParts(const Editor& e, AiWriteKind k) {
    std::vector<std::string> out;
    for (const Part& p : e.doc().parts)
        if (p.type == Part::Type::Component && takes(p.comp, k)) out.push_back(e.prefix() + p.comp.id);
    return out;
}

Part* aiWritePart(Schematic& s, const std::string& full, std::vector<Part>** list) {
    std::vector<Part>* parts = &s.parts;
    const std::vector<std::string> ids = pathOf(full);
    for (size_t n = 0; n < ids.size(); ++n) {
        Part* at = nullptr;
        for (Part& p : *parts)
            if (p.comp.id == ids[n]) at = &p;
        if (at == nullptr) return nullptr;
        if (n + 1 == ids.size()) {
            if (list != nullptr) *list = parts;
            return at;
        }
        parts = nullptr;
        if (isBlock(*at))
            for (Sheet& sh : s.sheets)
                if (sh.name == at->comp.subckt) parts = &sh.parts;
        if (parts == nullptr) return nullptr;
    }
    return nullptr;
}

bool aiWriteInto(Schematic& s, AiWriteKind k, const std::string& full, const std::string& text, bool repeat) {
    Part* p = aiWritePart(s, full);
    if (p == nullptr || !takes(p->comp, k)) return false;
    p->comp.expr = k == AiWriteKind::Program ? aiWriteOneLine(text) : text;
    if (k == AiWriteKind::Waveform) p->comp.set("wave", static_cast<double>(Wave::Type::Pwl)).set("repeat", repeat ? 1 : 0).set("td", 0);
    return true;
}

void aiWriteTrial(Schematic& s, AiWriteKind k, const std::string& full, const std::string& text, double seconds, std::vector<std::pair<std::string, std::string>>& spots) {
    s.secondsPerDiv = seconds / 10;
    s.dt = std::min(s.dt, seconds / 2000);
    s.trigger = ScopeTrigger{};
    s.trigger.mode = ScopeTrigger::Mode::Roll;
    spots.clear();
    std::vector<Part>* list = nullptr;
    const Part* p = aiWritePart(s, full, &list);
    if (p == nullptr) return;
    const Part of = *p;
    const std::string prefix = full.substr(0, full.size() - of.comp.id.size());
    const std::vector<Pt> pins = pinPositions(of);
    const auto probe = [&](size_t pin, const std::string& name, bool current) {
        if (pin >= pins.size()) return;
        Part q;
        q.type = Part::Type::Probe;
        q.comp.id = "write_try_" + std::to_string(spots.size() + 1);
        q.pos = pins[pin];
        if (current) q.comp.model = of.comp.id;
        spots.push_back({ prefix + q.comp.id, name });
        list->push_back(q);
    };
    if (k == AiWriteKind::Program) {
        for (size_t n = 0; n < 4; ++n) {
            const std::string pin = std::to_string(n + 1);
            if (text.find("out" + pin) != std::string::npos || text.find("pwm" + pin) != std::string::npos) probe(n, full + " out" + pin, false);
        }
    } else if (of.comp.type == "I" || (of.comp.type == "B" && of.comp.get("output") != 0)) {
        probe(0, "Current of " + full, true);
    } else {
        probe(0, full + " at its + pin", false);
    }
}

double aiWriteWatch(const AiWriteState& w, double shown) {
    double t = w.watch > 0 ? w.watch : shown;
    if (w.kind == AiWriteKind::Waveform) try {
            const double last = parsePwl(w.text).back().first;
            t = w.repeat ? 3 * last : 1.25 * last;
        } catch (const CircuitError&) {
            t = shown;
        }
    return std::clamp(t, 1e-6, 10.0);
}

namespace {

/// The scope's traces in words.
void tracesOf(const App& a, AiPlace& out) {
    const std::vector<std::string> ids = mathSources(a.ui, a.ed.probeIds(), "");
    const ScopeTraces t = scopeTraces(a.ui, a.ed.whole(), a.ui.scopePaused ? a.ui.frozen : a.eng.scope(), shownPerDiv(a.ui, a.eng));
    const Netlist net = a.eng.netlist();
    for (const std::string& id : ids) {
        out.names.push_back({ id, id });
        out.about += id + ": ";
        if (const ScopeMath* m = mathNamed(a.ui, id)) out.about += "worked out as " + mathLabel(*m, ids);
        else if (const auto of = net.probeParts.find(id); of != net.probeParts.end()) out.about += "the current of " + of->second + ", in amperes";
        else if (const auto at = net.probes.find(id); at != net.probes.end()) out.about += "the voltage of the net " + at->second + " against ground";
        for (size_t k = 0; k < t.curves.size(); ++k)
            if (t.curves[k].probe == id && !t.curves[k].points.empty()) {
                const Measurement& m = t.curves[k].m;
                out.about += "; now " + formatValue(m.min) + " to " + formatValue(m.max) + (m.hasFreq ? ", " + formatValue(m.freq) + "Hz" : "");
            }
        out.about += "\n";
    }
    if (ids.empty()) out.problem = "The scope has no trace to work with. Put a probe on the circuit first: Probe in the toolbar, then click a wire.";
}

struct NetSeen { std::string name, on; int pins = 0; };

}  // namespace

AiPlace aiPlace(const App& a, AiWriteKind k, const std::string& full) {
    AiPlace out;
    if (k == AiWriteKind::Formula) return tracesOf(a, out), out;
    Schematic whole = a.ed.whole();
    std::vector<Part>* list = nullptr;
    const Part* part = aiWritePart(whole, full, &list);
    if (part == nullptr || !takes(part->comp, k)) {
        out.problem = (full.empty() ? std::string("The part") : full) + " is not in the circuit any more.";
        return out;
    }
    const std::string prefix = full.substr(0, full.size() - part->comp.id.size());
    Netlist net;
    try {
        net = buildNetlist(whole);
    } catch (const std::exception&) {
        out.about = "(The circuit cannot be read yet: its nets are not known.)\n";
        return out;
    }
    std::map<std::string, NetSeen> nets;   // by node, as this sheet names them
    for (const Part& p : *list) {
        const auto pins = net.pinNodes.find(prefix + p.comp.id);
        if (pins == net.pinNodes.end() || p.type == Part::Type::Note) continue;
        for (size_t n = 0; n < pins->second.size(); ++n) {
            const std::string& node = pins->second[n];
            if (node.empty()) continue;
            NetSeen& s = nets[node];
            const std::string pin = p.comp.id + "." + std::to_string(n), own = prefix.empty() || node == "0" ? node : node.rfind(prefix, 0) == 0 ? node.substr(prefix.size()) : "";
            if (s.name.empty()) s.name = own.empty() ? pin : own;   // a net of the sheet above goes by a pin here
            const bool probe = p.type == Part::Type::Probe;
            if (p.type == Part::Type::Label) out.names.push_back({ p.comp.expr, node });
            if (probe && p.comp.model.empty()) out.names.push_back({ p.comp.id, node });
            if (p.type == Part::Type::Component) ++s.pins;
            if (p.type != Part::Type::Component && !probe) continue;
            const TypeInfo* t = p.type == Part::Type::Component ? findType(p.comp.type) : nullptr;
            if (s.on.size() < 200 && !(probe && !p.comp.model.empty())) s.on += (s.on.empty() ? "" : ", ") + std::string(probe ? "probe " : "") + p.comp.id + (t != nullptr && n < t->pins.size() ? " " + t->pins[n] : "");
        }
    }
    for (auto& [alias, node] : out.names) node = nets[node].name;
    for (const auto& [node, s] : nets) out.names.push_back({ s.name, s.name });
    out.names.push_back({ "gnd", "0" });
    out.names.push_back({ "0", "0" });
    std::ostringstream o;
    if (k == AiWriteKind::Program) {
        const std::vector<std::string>& at = net.pinNodes[full];
        const TypeInfo* t = findType("MCU");
        for (size_t n = 0; n < at.size() && n < 8; ++n) {
            const bool open = nets[at[n]].pins < 2;
            o << t->pins[n] << (open ? std::string(": connected to nothing") : ": on the net with " + nets[at[n]].on) << (n >= 4 && open ? ", so it always reads 0\n" : "\n");
            if (n >= 4 && open) out.open.push_back(t->pins[n]);
        }
        o << "Runs per second: " << formatValue(part->comp.get("rate")) << "\nPWM frequency: " << formatValue(part->comp.get("pwmfreq")) << "Hz\n";
    } else if (k == AiWriteKind::Expression) {
        size_t told = 0;
        for (const auto& [node, s] : nets)
            if (++told <= kMostNets) o << "V(" << s.name << "): " << (node == "0" ? "ground, always 0" : s.on) << "\n";
        for (const Part& p : *list)   // those with a branch current
            if (p.type == Part::Type::Component && (p.comp.type == "V" || p.comp.type == "L" || p.comp.type == "E" || p.comp.type == "H" || p.comp.type == "OpAmp" || (p.comp.type == "B" && p.comp.get("output") == 0))) {
                out.names.push_back({ "i:" + p.comp.id, p.comp.id });
                if (told++ <= kMostNets) o << "I(" << p.comp.id << "): the current through " << p.comp.id << "\n";
            }
    }
    if (k != AiWriteKind::Program) o << part->comp.id << (part->comp.type == "I" || (part->comp.type == "B" && part->comp.get("output") != 0) ? " gives a current, in amperes" : " gives a voltage, in volts") << ", from its + pin to its - pin.\n";
    if (!part->comp.expr.empty()) o << "What it has now: " << part->comp.expr << "\n";
    out.about = o.str();
    return out;
}

}  // namespace ohm
