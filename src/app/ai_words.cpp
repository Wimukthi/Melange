// src/app/ai_words.cpp - ai_work.h: the circuit in words for the AI, the changes of values in its answer, and trying a
// circuit out.
#include "app.h"
#include "ai_work.h"
#include "../core/sch_analysis.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <set>
#include <sstream>

namespace ohm {

namespace {

constexpr size_t kMostProgram = 12000;         ///< of a microcontroller's program
constexpr size_t kMostLetters = 60000;          ///< of a circuit's description

std::string low(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trimmed(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r\n`*"), b = s.find_last_not_of(" \t\r\n`*");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

std::vector<std::string> pinNames(const Component& c, const Schematic& s) {
    if (c.type != "X") {
        const TypeInfo* t = findType(c.type);
        return t != nullptr ? t->pins : std::vector<std::string>{};
    }
    for (const Subcircuit& d : s.subckts)
        if (low(d.name) == low(c.subckt)) return d.pins;
    return {};
}

/// The parts of the sheet shown, then those of its blocks' sheets.
void listParts(Editor& e, const Schematic& whole, const Netlist& net, std::ostringstream& out) {
    const std::string prefix = e.prefix();
    std::vector<std::vector<std::string>> below;
    const std::vector<Part> parts = e.doc().parts;
    for (size_t k = 0; k < parts.size(); ++k) {
        const Part& p = parts[k];
        const std::string id = prefix + p.comp.id;
        if (p.type == Part::Type::Note) {
            out << "Text on the drawing: " << p.comp.expr << "\n";
            continue;
        }
        if (p.type != Part::Type::Component && p.type != Part::Type::Probe) continue;
        const TypeInfo* t = p.type == Part::Type::Component ? findType(p.comp.type) : nullptr;
        out << id << ": " << (p.type == Part::Type::Probe ? "probe" : isBlock(p) ? "sheet " + p.comp.subckt : p.comp.type == "X" ? "chip " + p.comp.subckt : t != nullptr ? t->title : p.comp.type) << "; pins";
        const std::vector<std::string> names = p.type == Part::Type::Probe ? std::vector<std::string>{} : pinNames(p.comp, whole);
        if (const auto it = net.pinNodes.find(id); it != net.pinNodes.end())
            for (size_t n = 0; n < it->second.size(); ++n) out << " " << (n < names.size() ? names[n] + "=" : "") << (it->second[n].empty() ? "(open)" : it->second[n]);
        out << ";";
        for (const Field& f : e.fields(static_cast<int>(k)))
            if (f.key != "id" && !(p.type == Part::Type::Probe && f.key != "of" && f.key != "model")) out << " " << f.key << " (" << f.label << ") = " << f.text << (f.unit.empty() ? "" : " " + f.unit) << ",";
        out << "\n";
        if (!e.programOf(static_cast<int>(k)).empty() && !p.comp.expr.empty()) out << "The program of " << id << ", in C:\n" << p.comp.expr.substr(0, kMostProgram) << "\nEnd of the program of " << id << ".\n";
        if (isBlock(p) && below.size() < 40) {
            below.push_back(e.path());
            below.back().push_back(p.comp.id);
        }
    }
    const std::vector<std::string> here = e.path();
    for (const std::vector<std::string>& ids : below)
        if (ids.size() < 8 && e.show(ids)) listParts(e, whole, net, out);
    (void)e.show(here);
}

std::string volts(double v, const char* unit) { return spaced(formatValue(v, unit)); }

}  // namespace

std::string aiCircuit(App& a) {
    const Engine::Hold hold(a.eng);
    const Schematic whole = a.ed.whole();
    std::ostringstream out;
    if (!whole.title.empty()) out << "Title: " << whole.title << "\n";
    if (!whole.description.empty()) out << "Description: " << whole.description << "\n";
    if (whole.parts.empty()) return out.str() + "The drawing is empty.\n";
    Netlist net;
    std::string wrong;
    try {
        net = buildNetlist(whole);
    } catch (const std::exception& e) {
        wrong = e.what();
    }
    out << "Parts, each with its nets (0 is ground) and its settings:\n";
    Editor e;
    e.setLibrary(a.ed.library());
    e.load(whole);
    listParts(e, whole, net, out);
    out << "Parts are " << (whole.real ? "real ones: with tolerances, ratings and stray effects.\n" : "ideal.\n");
    if (a.eng.error().empty() && wrong.empty()) {
        out << "Live run: " << (a.eng.running() ? "running" : "stopped") << " at " << formatValue(a.eng.time()) << "s; the scope shows " << formatValue(a.eng.secondsPerDiv() * 10) << "s.\n";
        for (const Curve& c : a.eng.scope()) {
            const auto of = net.probeParts.find(c.probe);
            out << "  " << aiReadingText({ c.probe, of == net.probeParts.end() ? "" : of->second, c.m }) << "\n";
        }
        if (a.ed.prefix().empty()) {
            std::set<std::string> nets;
            for (const auto& [id, nodes] : net.pinNodes)
                for (const std::string& n : nodes)
                    if (!n.empty() && n != "0" && nets.size() < 80) nets.insert(n);
            out << "Voltages at this moment:";
            for (const std::string& n : nets) out << " " << n << "=" << volts(a.eng.nodeVoltage(n), "V");
            out << "\n";
        }
    } else {
        out << "It cannot run: " << (a.eng.error().empty() ? wrong : a.eng.error()) << "\n";
    }
    for (const LogEntry& m : a.ui.checks) out << (m.kind == LogEntry::Kind::Error ? "Error: " : "Warning: ") << m.text << "\n";
    for (const Analysis& q : whole.analyses) out << "Analysis set up: " << analysisSummary(q) << "\n";
    int told = 0;
    for (auto r = a.runs.rbegin(); r != a.runs.rend() && told < 3; ++r)
        if (!r->error.empty()) out << "Analysis that failed: " << r->title << ": " << r->error << "\n", ++told;
    if (!a.ed.selectedParts().empty()) {
        out << "Selected by the person:";
        for (const int k : a.ed.selectedParts()) out << " " << a.ed.prefix() << a.ed.doc().parts[static_cast<size_t>(k)].comp.id;
        out << "\n";
    }
    std::string text = out.str();
    if (text.size() > kMostLetters) text = text.substr(0, kMostLetters) + "\n(The circuit is larger: the rest is left out.)\n";
    return text;
}

std::vector<AiChange> aiChanges(const std::string& answer) {
    std::vector<AiChange> out;
    std::istringstream in(answer);
    for (std::string line; std::getline(in, line);) {
        std::string t = trimmed(line);
        while (!t.empty() && (t[0] == '-' || t[0] == ' ')) t.erase(0, 1);
        if (t.rfind("SET ", 0) != 0) continue;
        const size_t eq = t.find('=');
        const size_t from = t.find_first_not_of(' ', 4);
        if (eq == std::string::npos || from >= eq) continue;
        const size_t gap = t.find(' ', from);
        AiChange c;
        c.part = trimmed(t.substr(from, std::min(gap, eq) - from));
        c.field = gap < eq ? trimmed(t.substr(gap, eq - gap)) : std::string();
        c.value = trimmed(t.substr(eq + 1));
        if (!c.part.empty() && out.size() < 60) out.push_back(c);
    }
    return out;
}

Schematic aiChanged(const Editor& from, std::vector<AiChange>& changes) {
    Editor e;
    e.setLibrary(from.library());
    e.load(from.whole());
    for (AiChange& c : changes) {
        c.error.clear();
        std::vector<std::string> ids(1);
        for (const char ch : c.part) {
            if (ch == '.') ids.emplace_back();
            else ids.back() += ch;
        }
        const std::string id = ids.back();
        ids.pop_back();
        int part = -1;
        if (e.show(ids))
            for (size_t k = 0; k < e.doc().parts.size(); ++k)
                if (low(e.doc().parts[k].comp.id) == low(id)) part = static_cast<int>(k);
        if (part < 0) {
            c.error = "there is no part " + c.part;
            continue;
        }
        const std::vector<Field> fields = e.fields(part);
        const std::string want = low(c.field);
        const Field* f = nullptr;
        for (const Field& q : fields)
            if (q.key != "id" && (low(q.key) == want || low(q.label) == want)) f = &q;
        if (f == nullptr && want.empty())   // "SET R1 = 4.7k": its main one
            for (const Field& q : fields)
                if (f == nullptr && q.key != "id" && q.key != "model") f = &q;
        if (f == nullptr) {
            c.error = c.part + " has no setting \"" + c.field + "\"";
            continue;
        }
        c.field = f->key;
        c.label = f->label;
        c.was = f->text;
        if (c.value.empty()) {
            c.error = "no value is given";
            continue;
        }
        std::string error;
        if (!e.setField(part, f->key, c.value, error)) {
            const size_t gap = c.value.find(' ');   // "4.7k Ohm", "10 kHz (audio)"
            if (gap == std::string::npos || !e.setField(part, f->key, c.value.substr(0, gap), error)) c.error = error;
        }
        if (c.error.empty())
            for (const Field& q : e.fields(part))
                if (q.key == c.field) c.value = q.text;
    }
    return e.whole();
}

std::string aiProse(const std::string& answer) {
    std::string out;
    std::istringstream in(answer);
    for (std::string line; std::getline(in, line);)
        if (aiChanges(line).empty() && trimmed(line) != "") out += line + "\n";
        else if (trimmed(line).empty() && line.find('`') == std::string::npos && !out.empty()) out += "\n";
    while (!out.empty() && std::isspace(static_cast<unsigned char>(out.back()))) out.pop_back();
    return out;
}

AiTrial aiTry(const Schematic& s, const std::atomic<bool>* cancel, int divs) {
    AiTrial t;
    Engine g;
    g.restart(s);
    g.setTrigger(s.trigger);
    g.setSecondsPerDiv(s.secondsPerDiv);
    g.setRunning(true);
    const auto began = std::chrono::steady_clock::now();
    for (int k = 0; k < 10 * divs && g.error().empty(); ++k) {
        if (cancel != nullptr && *cancel) throw Cancelled();
        if (std::chrono::steady_clock::now() - began > std::chrono::seconds(4)) break;
        g.simulate(s.secondsPerDiv / 10);
    }
    t.error = g.error();
    t.warnings = g.warnings();
    t.seconds = g.time();
    t.micros = g.micros();
    if (t.error.empty())
        for (const Curve& c : g.scope()) {
            const auto of = g.netlist().probeParts.find(c.probe);
            t.readings.push_back({ c.probe, of == g.netlist().probeParts.end() ? "" : of->second, c.m });
        }
    return t;
}

std::string aiReadingText(const AiReading& r) {
    const char* unit = r.of.empty() ? "V" : "A";
    std::string t = r.probe + (r.of.empty() ? "" : " (current of " + r.of + ")") + ": ";
    if (r.m.max - r.m.min <= 1e-6 * std::max(std::abs(r.m.max), std::abs(r.m.min))) return t + "steady at " + volts(r.m.mean, unit);
    const auto say = [&](double v) { return volts(std::abs(v) < 1e-6 * (r.m.max - r.m.min) ? 0 : v, unit); };   // what rounding leaves is nothing
    t += say(r.m.min) + " to " + say(r.m.max) + ", mean " + say(r.m.mean);
    return r.m.hasFreq ? t + ", " + volts(r.m.freq, "Hz") : t;
}

}  // namespace ohm
