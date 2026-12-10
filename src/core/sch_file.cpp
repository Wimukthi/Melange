// src/core/sch_file.cpp - the .ohm text format: one fact per line, strict on loading.
#include <cctype>
#include "sch_file.h"
#include "sch_analysis.h"

#include <charconv>
#include <cmath>
#include <string>
#include <vector>

namespace ohm {

namespace {

constexpr const char* kHeader = "Melange 2";
constexpr const char* kOldHeader = "Melange 1";     // every old field on every part line
constexpr const char* kOlderHeader = "OhmBench 1";  // the same format, from before the rename
constexpr int kMaxParts = 4096;
constexpr int kMaxWires = 8192;
constexpr int kMaxCoord = 1000000;

[[noreturn]] void fail(size_t line, const std::string& what) {
    throw CircuitError("line " + std::to_string(line + 1) + ": " + what);
}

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

std::string unescape(const std::string& t, bool spaces, size_t line) {
    std::string o;
    o.reserve(t.size());
    for (size_t i = 0; i < t.size(); ++i) {
        if (t[i] != '\\') {
            o += t[i];
            continue;
        }
        if (i + 1 >= t.size()) fail(line, "a backslash at the end of the line");
        const char c = t[++i];
        switch (c) {
            case '\\': o += '\\'; break;
            case 'n': o += '\n'; break;
            case 'r': o += '\r'; break;
            case 't': o += '\t'; break;
            case 's':
                if (!spaces) fail(line, "an escaped blank here is not needed");
                o += ' ';
                break;
            default: fail(line, std::string("an unknown escape \\") + c);
        }
    }
    return o;
}

std::string fmtDouble(double v) {
    char buf[64];
    const std::to_chars_result r = std::to_chars(buf, buf + sizeof(buf), v);
    return std::string(buf, r.ptr);
}

double parseDouble(const std::string& tok, size_t line, const char* what) {
    double v = 0;
    const auto r = std::from_chars(tok.data(), tok.data() + tok.size(), v);
    if (tok.empty() || r.ec != std::errc{} || r.ptr != tok.data() + tok.size())
        fail(line, std::string(what) + " is not a number: " + tok);
    if (!std::isfinite(v)) fail(line, std::string(what) + " must be finite");
    return v;
}

int parseInt(const std::string& tok, size_t line, const char* what) {
    int v = 0;
    const auto r = std::from_chars(tok.data(), tok.data() + tok.size(), v);
    if (tok.empty() || r.ec != std::errc{} || r.ptr != tok.data() + tok.size())
        fail(line, std::string(what) + " is not a number: " + tok);
    if (v < -kMaxCoord || v > kMaxCoord) fail(line, std::string(what) + " is out of range");
    return v;
}

/// Blank-delimited; empty tokens are kept so that a title with doubled blanks survives, and each
/// line type checks its own field count.
std::vector<std::string> split(const std::string& line, size_t) {
    std::vector<std::string> out;
    size_t start = 0;
    for (;;) {
        const size_t sp = line.find(' ', start);
        out.push_back(line.substr(start, sp == std::string::npos ? std::string::npos : sp - start));
        if (sp == std::string::npos) break;
        start = sp + 1;
    }
    return out;
}

/// The fields of an old part line after "part id type x y rot", in their order.  The old type
/// names are the type names; an old part keeps exactly those fields its type has as parameters.
constexpr const char* kOldFieldNames[] = {"value", "ic",    "closed", "is",  "n",
                                          "beta",  "betaR", "vth",    "kp",  "gain",
                                          "vmax",  "vmin",  "wave",   "offset", "amplitude",
                                          "freq",  "phase", "duty"};

Wave::Type waveFromName(const std::string& s, size_t line) {
    if (s == "dc") return Wave::Type::DC;
    if (s == "sine") return Wave::Type::Sine;
    if (s == "square") return Wave::Type::Square;
    if (s == "triangle") return Wave::Type::Triangle;
    fail(line, "an unknown waveform: " + s);
}

/// The parameter of a type with this name, or null.
const ParamDef* paramOf(const TypeInfo& t, const std::string& name) {
    for (const ParamDef& p : t.params)
        if (p.name == name) return &p;
    return nullptr;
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

/// The name=value entries of a "Melange 2" part line: every name must be a parameter of the type.
void newPartParams(const std::vector<std::string>& t, const TypeInfo& ti, Component& c, size_t line) {
    for (size_t k = 6; k < t.size(); ++k) {
        const size_t eq = t[k].find('=');
        if (eq == std::string::npos) fail(line, "a parameter is not name=value: " + t[k]);
        const std::string name = t[k].substr(0, eq);
        if (name == "expr") {
            c.expr = unescape(t[k].substr(eq + 1), true, line);
            continue;
        }
        if (name == "ref") {
            c.refs.push_back(unescape(t[k].substr(eq + 1), true, line));
            continue;
        }
        if (name == "subckt" || name == "model") {
            (name == "model" ? c.model : c.subckt) = unescape(t[k].substr(eq + 1), true, line);
            continue;
        }
        if (ti.name == "X") {   // a parameter of its definition, checked once the definitions are read
            c.params[name] = parseDouble(t[k].substr(eq + 1), line, name.c_str());
            continue;
        }
        if (paramOf(ti, name) == nullptr) fail(line, "a " + ti.title + " has no parameter " + name);
        c.params[name] = parseDouble(t[k].substr(eq + 1), line, name.c_str());
    }
}

/// The 18 old fields of an old-format part line; the ones its type has as parameters are kept,
/// the others are dropped ("phase" is the old "phaseDeg", "wave" its index).
void oldPartParams(const std::vector<std::string>& t, const TypeInfo& ti, Component& c, size_t line) {
    for (size_t k = 0; k < 18; ++k) {
        const std::string name = kOldFieldNames[k];
        if (paramOf(ti, name) == nullptr) continue;
        const std::string& tok = t[6 + k];
        if (name == "wave") c.params[name] = static_cast<double>(waveFromName(tok, line));
        else c.params[name] = parseDouble(tok, line, name.c_str());
    }
}

}  // namespace

std::string saveSchematic(const Schematic& s) {
    std::string out = kHeader;
    out += "\ntitle " + escape(s.title, false) + "\n";
    if (!s.description.empty()) out += "description " + escape(s.description, false) + "\n";
    out += "dt " + fmtDouble(s.dt) + "\n";
    out += "div " + fmtDouble(s.secondsPerDiv) + "\n";
    for (const Subcircuit& sub : s.subckts) out += "subckt " + escape(sub.text, false) + "\n";   // the SPICE text, one line
    for (const Analysis& a : s.analyses) out += "analysis " + formatAnalysis(a) + "\n";
    for (const Part& p : s.parts) {
        if (p.type == Part::Type::Ground)
            out += "ground " + escape(p.comp.id, true) + " " + std::to_string(p.pos.x) + " " + std::to_string(p.pos.y) + " " + std::to_string(p.rot) + "\n";
        else if (p.type == Part::Type::Probe)
            out += "probe " + escape(p.comp.id, true) + " " + std::to_string(p.pos.x) + " " + std::to_string(p.pos.y) + " " + std::to_string(p.rot) + "\n";
        else if (p.type == Part::Type::Label)
            out += "label " + escape(p.comp.id, true) + " " + std::to_string(p.pos.x) + " " + std::to_string(p.pos.y) + " " + std::to_string(p.rot) + " " +
                   escape(p.comp.expr, true) + "\n";
        else if (p.type == Part::Type::Note)
            out += "note " + escape(p.comp.id, true) + " " + std::to_string(p.pos.x) + " " + std::to_string(p.pos.y) + " " + escape(p.comp.expr, true) + "\n";
        else
            savePart(out, p);
    }
    for (const Wire& w : s.wires)
        out += "wire " + std::to_string(w.a.x) + " " + std::to_string(w.a.y) + " " + std::to_string(w.b.x) +
               " " + std::to_string(w.b.y) + "\n";
    out += "end\n";
    return out;
}

Schematic loadSchematic(const std::string& text) {
    std::vector<std::string> lines;
    size_t start = 0;
    for (;;) {
        const size_t nl = text.find('\n', start);
        std::string line = text.substr(start, nl == std::string::npos ? std::string::npos : nl - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(std::move(line));
        if (nl == std::string::npos) break;
        start = nl + 1;
    }

    Schematic s;
    bool oldFormat = false;
    bool haveTitle = false, haveDt = false, haveDiv = false, ended = false;
    std::vector<std::pair<size_t, size_t>> xLines;   // X parts: part index, line
    size_t ln = 0;
    for (; ln < lines.size(); ++ln) {
        const std::string& line = lines[ln];
        if (line.empty()) continue;  // blank lines carry no fact
        if (!ended && ln == 0) {
            if (line == kHeader)
                oldFormat = false;
            else if (line == kOldHeader || line == kOlderHeader)
                oldFormat = true;
            else
                fail(ln, "expected a \"" + std::string(kHeader) + "\" header");
            continue;
        }
        const std::vector<std::string> t = split(line, ln);
        const std::string& key = t[0];
        if (key == "end") {
            if (t.size() != 1) fail(ln, "\"end\" takes nothing else");
            ended = true;
            continue;
        }
        if (ended) fail(ln, "the file continues after \"end\"");
        if (key == "title") {
            if (haveTitle) fail(ln, "two titles");
            const size_t sp = line.find(' ');
            s.title = sp == std::string::npos ? std::string() : unescape(line.substr(sp + 1), false, ln);
            haveTitle = true;
        } else if (key == "description") {
            if (!s.description.empty()) fail(ln, "two descriptions");
            const size_t sp = line.find(' ');
            s.description = sp == std::string::npos ? std::string() : unescape(line.substr(sp + 1), false, ln);
        } else if (key == "dt" || key == "div") {
            if (t.size() != 2) fail(ln, key + " takes exactly one number");
            double& dst = key == "dt" ? s.dt : s.secondsPerDiv;
            bool& have = key == "dt" ? haveDt : haveDiv;
            if (have) fail(ln, "two " + key + " lines");
            dst = parseDouble(t[1], ln, key.c_str());
            if (dst <= 0) fail(ln, key + " must be greater than 0");
            have = true;
        } else if (key == "ground" || key == "probe") {
            if (static_cast<int>(s.parts.size()) >= kMaxParts) fail(ln, "too many parts");
            if (t.size() != 5) fail(ln, key + " takes an id, x, y and rot");
            Part p;
            p.type = key == "ground" ? Part::Type::Ground : Part::Type::Probe;
            p.comp.id = unescape(t[1], true, ln);
            p.pos = {parseInt(t[2], ln, "x"), parseInt(t[3], ln, "y")};
            p.rot = parseInt(t[4], ln, "rot");
            if (p.rot < 0 || p.rot > 3) fail(ln, "rot must be 0 to 3");
            s.parts.push_back(std::move(p));
        } else if (key == "label" || key == "note") {
            if (static_cast<int>(s.parts.size()) >= kMaxParts) fail(ln, "too many parts");
            const bool label = key == "label";
            if (t.size() != (label ? 6u : 5u)) fail(ln, label ? std::string("label takes an id, x, y, rot and the net's name") : std::string("note takes an id, x, y and its text"));
            Part p;
            p.type = label ? Part::Type::Label : Part::Type::Note;
            p.comp.id = unescape(t[1], true, ln);
            p.pos = {parseInt(t[2], ln, "x"), parseInt(t[3], ln, "y")};
            if (label) {
                p.rot = parseInt(t[4], ln, "rot");
                if (p.rot < 0 || p.rot > 3) fail(ln, "rot must be 0 to 3");
            }
            p.comp.expr = unescape(t[label ? 5 : 4], true, ln);
            if (key == "label" && !checkLabelName(p.comp.expr).empty()) fail(ln, checkLabelName(p.comp.expr));
            if (key == "note" && p.comp.expr.size() > 500) fail(ln, "a note has at most 500 characters");
            s.parts.push_back(std::move(p));
        } else if (key == "analysis") {
            if (s.analyses.size() >= 100) fail(ln, "too many analyses");
            try {
                s.analyses.push_back(parseAnalysis(line.substr(line.find(' ') == std::string::npos ? line.size() : line.find(' ') + 1)));
            } catch (const CircuitError& e) {
                fail(ln, e.what());
            }
        } else if (key == "wire") {
            if (static_cast<int>(s.wires.size()) >= kMaxWires) fail(ln, "too many wires");
            if (t.size() != 5) fail(ln, "wire takes x1 y1 x2 y2");
            s.wires.push_back({{parseInt(t[1], ln, "x1"), parseInt(t[2], ln, "y1")},
                               {parseInt(t[3], ln, "x2"), parseInt(t[4], ln, "y2")}});
        } else if (key == "part") {
            if (static_cast<int>(s.parts.size()) >= kMaxParts) fail(ln, "too many parts");
            if (oldFormat) {
                if (t.size() != 24) fail(ln, "an old part line needs the 24 fields of the old format");
            } else if (t.size() < 6) {
                fail(ln, "a part line needs an id, a type, x, y and rot");
            }
            Part p;
            p.type = Part::Type::Component;
            p.comp.id = unescape(t[1], true, ln);
            p.comp.type = t[2];
            const TypeInfo* ti = findType(t[2]);
            if (ti == nullptr) fail(ln, "an unknown part type: " + t[2]);
            p.pos = {parseInt(t[3], ln, "x"), parseInt(t[4], ln, "y")};
            p.rot = parseInt(t[5], ln, "rot");
            if (p.rot < 0 || p.rot > 3) fail(ln, "rot must be 0 to 3");
            if (oldFormat) oldPartParams(t, *ti, p.comp, ln);
            else newPartParams(t, *ti, p.comp, ln);
            // The pin count is checked here; the netlist computes the node names later.  An X part's pins are its
            // definition's, once every line is read.
            p.comp.nodes = ti->pins;
            if (ti->name == "X") {
                if (p.comp.subckt.empty()) fail(ln, "a subcircuit part needs subckt=NAME");
                xLines.push_back({ s.parts.size(), ln });
            } else {
                const std::string error = checkComponent(p.comp);
                if (!error.empty()) fail(ln, error);
            }
            s.parts.push_back(std::move(p));
        } else if (key == "subckt") {
            const size_t sp = line.find(' ');
            try {
                s.subckts.push_back(makeSubcircuit(unescape(sp == std::string::npos ? std::string() : line.substr(sp + 1), false, ln)));
            } catch (const CircuitError& e) {
                fail(ln, e.what());
            }
            for (size_t k = 0; k + 1 < s.subckts.size(); ++k)
                if (s.subckts[k].name == s.subckts.back().name) fail(ln, "two subcircuits named " + s.subckts.back().name);
        } else {
            fail(ln, "an unknown line: " + line);
        }
    }
    if (!ended) fail(lines.empty() ? 0 : lines.size() - 1, "the file ends before \"end\"");
    for (const auto& [index, xl] : xLines) {   // every X part names a definition here, with its parameters
        Component& c = s.parts[index].comp;
        std::string want = c.subckt;   // SPICE names: any case
        for (char& ch : want) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        const Subcircuit* def = nullptr;
        for (const Subcircuit& sub : s.subckts)
            if (sub.name == want) def = &sub;
        if (def == nullptr) fail(xl, c.id + ": the file has no subcircuit " + c.subckt);
        for (const auto& [name, value] : c.params)
            if (def->params.count(name) == 0) fail(xl, c.id + ": the subcircuit " + def->name + " has no parameter " + name);
        c.nodes = def->pins;
        const std::string error = checkComponent(c);
        if (!error.empty()) fail(xl, error);
    }
    if (!haveTitle) fail(0, "the file has no title line");
    if (!haveDt) fail(0, "the file has no dt line");
    if (!haveDiv) fail(0, "the file has no div line");
    return s;
}

}  // namespace ohm