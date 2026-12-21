// src/core/sch_save.cpp - writing the .ohm text format; sch_file.cpp reads it.
#include "sch_file.h"
#include "sch_analysis.h"

#include <charconv>
#include <string>
#include <vector>

namespace ohm {

namespace {

/// Escapes the characters that would otherwise end or split a line.  Ids also escape blanks as
/// "\s", because a line is split at blanks before the escapes are read; titles run to the end of
/// their line and keep their blanks.
std::string escape(const std::string& t, bool spaces) {
    std::string o;
    o.reserve(t.size());
    for (char c : t) {
        switch (c) {
            case '\\': o += "\\\\"; break;
            case '\n': o += "\\n"; break;
            case '\r': o += "\\r"; break;
            case '\t': o += "\\t"; break;
            default:
                if (spaces && c == ' ') o += "\\s";
                else o += c;
        }
    }
    return o;
}

std::string fmtDouble(double v) {
    char buf[64];
    const std::to_chars_result r = std::to_chars(buf, buf + sizeof(buf), v);
    return std::string(buf, r.ptr);
}

/// "part ID TYPE X Y ROT name=value name=value ..." with every entry of comp.params, in the
/// map's order and the shortest numbers that read back exactly, so that load(save(s)) gives
/// back every field of every part.
void savePart(std::string& out, const Part& p) {
    const Component& c = p.comp;
    out += "part " + escape(c.id, true) + " " + c.type + " " + std::to_string(p.pos.x) + " " +
           std::to_string(p.pos.y) + " " + std::to_string(p.rot);
    for (const auto& [name, value] : c.params) out += " " + name + "=" + fmtDouble(value);
    for (const std::string& r : c.refs) out += " ref=" + escape(r, true);   // F H K: the parts it names, in order
    if (!c.expr.empty()) out += " expr=" + escape(c.expr, true);            // B
    if (!c.subckt.empty()) out += " subckt=" + escape(c.subckt, true);      // X; its pins come from the definition
    if (!c.model.empty()) out += " model=" + escape(c.model, true);         // the library model its parameters came from
    out += "\n";
}

void saveDrawing(std::string& out, const std::vector<Part>& parts, const std::vector<Wire>& wires) {
    for (const Part& p : parts) {
        if (p.type == Part::Type::Ground)
            out += "ground " + escape(p.comp.id, true) + " " + std::to_string(p.pos.x) + " " + std::to_string(p.pos.y) + " " + std::to_string(p.rot) + "\n";
        else if (p.type == Part::Type::Probe)
        {
            out += "probe " + escape(p.comp.id, true) + " " + std::to_string(p.pos.x) + " " + std::to_string(p.pos.y) + " " + std::to_string(p.rot);
            if (!p.comp.model.empty()) out += " of=" + escape(p.comp.model, true);           // a current probe
            for (const auto& [name, v] : p.comp.params) out += " " + name + "=" + fmtDouble(v);   // its scope channel
            out += "\n";
        }
        else if (p.type == Part::Type::Label)
            out += std::string(isPort(p) ? "port " : "label ") + escape(p.comp.id, true) + " " + std::to_string(p.pos.x) + " " + std::to_string(p.pos.y) + " " + std::to_string(p.rot) + " " +
                   escape(p.comp.expr, true) + "\n";
        else if (p.type == Part::Type::Note)
            out += "note " + escape(p.comp.id, true) + " " + std::to_string(p.pos.x) + " " + std::to_string(p.pos.y) + " " + escape(p.comp.expr, true) + "\n";
        else
            savePart(out, p);
    }
    for (const Wire& w : wires)
        out += std::string(w.bus ? "bus " : "wire ") + std::to_string(w.a.x) + " " + std::to_string(w.a.y) + " " + std::to_string(w.b.x) +
               " " + std::to_string(w.b.y) + "\n";
}

}  // namespace

std::string saveSchematic(const Schematic& s) {
    std::string out = "Melange 2";
    out += "\ntitle " + escape(s.title, false) + "\n";
    if (!s.description.empty()) out += "description " + escape(s.description, false) + "\n";
    out += "dt " + fmtDouble(s.dt) + "\n";
    out += "div " + fmtDouble(s.secondsPerDiv) + "\n";
    if (const std::string t = formatTrigger(s.trigger); !t.empty()) out += "trigger " + t + "\n";
    for (const ScopeMath& one : s.maths)
        if (const std::string m = formatMath(one); !m.empty()) out += "math " + m + "\n";
    if (const std::string m = formatXY(s.xy); !m.empty()) out += "xy " + m + "\n";
    for (const ScopeMeasure& m : s.measures)
        out += "measure " + m.kind + " " + escape(m.probe, true) + (m.probe2.empty() ? "" : " " + escape(m.probe2, true)) + "\n";
    if (s.real) out += "real on\n";
    if (s.ghosts) out += "ghosts on\n";
    for (const RealKind& k : s.realKinds) out += "realkind " + escape(formatRealKind(k), false) + "\n";   // its text, one line
    for (const Subcircuit& sub : s.subckts) out += "subckt " + escape(sub.text, false) + "\n";   // the SPICE text, one line
    for (const Analysis& a : s.analyses) out += "analysis " + formatAnalysis(a) + "\n";
    saveDrawing(out, s.parts, s.wires);
    for (const Sheet& sh : s.sheets) {
        out += "sheet " + escape(sh.name, true) + "\n";
        saveDrawing(out, sh.parts, sh.wires);
    }
    out += "end\n";
    return out;
}

}  // namespace ohm
