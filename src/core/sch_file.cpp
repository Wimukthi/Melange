// src/core/sch_file.cpp - the .ohm text format: one fact per line, strict on loading.
#include <cctype>
#include "sch_file.h"
#include "sch_analysis.h"

#include <algorithm>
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
    struct XLine { size_t sheet, part, line; };
    std::vector<XLine> xLines;         // X parts: 1 + the sheet (0: the main drawing), part index, line
    const auto parts = [&]() -> std::vector<Part>& { return s.sheets.empty() ? s.parts : s.sheets.back().parts; };
    const auto wires = [&]() -> std::vector<Wire>& { return s.sheets.empty() ? s.wires : s.sheets.back().wires; };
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
            if (static_cast<int>(parts().size()) >= kMaxParts) fail(ln, "too many parts");
            const bool probe = key == "probe";
            if (t.size() < 5 || (!probe && t.size() != 5)) fail(ln, key + " takes an id, x, y and rot");
            Part p;
            p.type = probe ? Part::Type::Probe : Part::Type::Ground;
            p.comp.id = unescape(t[1], true, ln);
            p.pos = {parseInt(t[2], ln, "x"), parseInt(t[3], ln, "y")};
            p.rot = parseInt(t[4], ln, "rot");
            if (p.rot < 0 || p.rot > 3) fail(ln, "rot must be 0 to 3");
            for (size_t k = 5; k < t.size(); ++k) {   // the scope channel's settings (probeSettingError)
                const size_t eq = t[k].find('=');
                if (eq == std::string::npos || eq == 0) fail(ln, "expected key=value: " + t[k]);
                const std::string name = t[k].substr(0, eq);
                if (probe && name == "of") {   // a current probe: the part whose current it measures
                    p.comp.model = unescape(t[k].substr(eq + 1), true, ln);
                    if (p.comp.model.empty()) fail(ln, "of= names a part");
                    continue;
                }
                const double v = parseDouble(t[k].substr(eq + 1), ln, name.c_str());
                if (const std::string why = probeSettingError(name, v); !why.empty()) fail(ln, why);
                p.comp.params[name] = v;
            }
            parts().push_back(std::move(p));
        } else if (key == "sheet") {
            if (t.size() != 2) fail(ln, "sheet takes a name");
            Sheet sh;
            sh.name = unescape(t[1], true, ln);
            if (!checkLabelName(sh.name).empty()) fail(ln, "a sheet's name has only letters, digits, _ + and -: " + sh.name);
            if (findSheet(s, sh.name) != nullptr) fail(ln, "two sheets named " + sh.name);
            if (s.sheets.size() >= 200) fail(ln, "too many sheets");
            s.sheets.push_back(std::move(sh));
        } else if (key == "label" || key == "port" || key == "note") {
            if (static_cast<int>(parts().size()) >= kMaxParts) fail(ln, "too many parts");
            const bool label = key != "note";
            if (t.size() != (label ? 6u : 5u)) fail(ln, label ? key + std::string(" takes an id, x, y, rot and the net's name") : std::string("note takes an id, x, y and its text"));
            Part p;
            p.type = label ? Part::Type::Label : Part::Type::Note;
            p.comp.id = unescape(t[1], true, ln);
            p.pos = {parseInt(t[2], ln, "x"), parseInt(t[3], ln, "y")};
            if (label) {
                p.rot = parseInt(t[4], ln, "rot");
                if (p.rot < 0 || p.rot > 3) fail(ln, "rot must be 0 to 3");
            }
            if (key == "port") p.comp.type = "port";
            p.comp.expr = unescape(t[label ? 5 : 4], true, ln);
            if (label && !checkLabelName(p.comp.expr).empty()) fail(ln, checkLabelName(p.comp.expr));
            if (key == "note" && p.comp.expr.size() > 500) fail(ln, "a note has at most 500 characters");
            parts().push_back(std::move(p));
        } else if (key == "analysis") {
            if (s.analyses.size() >= 100) fail(ln, "too many analyses");
            try {
                s.analyses.push_back(parseAnalysis(line.substr(line.find(' ') == std::string::npos ? line.size() : line.find(' ') + 1)));
            } catch (const CircuitError& e) {
                fail(ln, e.what());
            }
        } else if (key == "wire" || key == "bus") {
            if (static_cast<int>(wires().size()) >= kMaxWires) fail(ln, "too many wires");
            if (t.size() != 5) fail(ln, key + " takes x1 y1 x2 y2");
            wires().push_back({{parseInt(t[1], ln, "x1"), parseInt(t[2], ln, "y1")},
                               {parseInt(t[3], ln, "x2"), parseInt(t[4], ln, "y2")}, key == "bus"});
        } else if (key == "part") {
            if (static_cast<int>(parts().size()) >= kMaxParts) fail(ln, "too many parts");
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
            if (p.rot < 0 || p.rot > 7) fail(ln, "rot must be 0 to 7");
            if (oldFormat) oldPartParams(t, *ti, p.comp, ln);
            else newPartParams(t, *ti, p.comp, ln);
            // The pin count; the netlist names the nodes later.  An X part's pins are its definition's, read later.
            p.comp.nodes = ti->pins;
            if (ti->name == "X") {
                if (p.comp.subckt.empty()) fail(ln, "a subcircuit part needs subckt=NAME");
                xLines.push_back({ s.sheets.size(), parts().size(), ln });
            } else {
                const std::string error = checkComponent(p.comp);
                if (!error.empty()) fail(ln, error);
            }
            parts().push_back(std::move(p));
        } else if (key == "trigger" || key == "math") {
            try {
                const std::vector<std::string> kv(t.begin() + 1, t.end());
                if (key == "math") s.math = parseMath(kv);
                else s.trigger = parseTrigger(kv);
            } catch (const CircuitError& e) {
                fail(ln, e.what());
            }
        } else if (key == "measure") {
            const auto& kinds = measureKinds();
            if (t.size() < 3 || std::find(kinds.begin(), kinds.end(), t[1]) == kinds.end()) fail(ln, "measure takes a kind (max, rise, freq, ...) and a probe");
            if (t.size() != (measureTakesTwo(t[1]) ? 4u : 3u)) fail(ln, t[1] + (measureTakesTwo(t[1]) ? " measures two probes" : " measures one probe"));
            if (s.measures.size() >= kMaxMeasures) fail(ln, "at most 8 measurements");
            s.measures.push_back({t[1], unescape(t[2], true, ln), t.size() == 4 ? unescape(t[3], true, ln) : std::string()});
        } else if (key == "real" || key == "ghosts") {
            if (t.size() != 2 || (t[1] != "on" && t[1] != "off")) fail(ln, key + " is on or off");
            (key == "real" ? s.real : s.ghosts) = t[1] == "on";
        } else if (key == "realkind") {
            const size_t sp = line.find(' ');
            std::vector<std::string> why;
            std::vector<RealKind> k = readRealKinds(unescape(sp == std::string::npos ? std::string() : line.substr(sp + 1), false, ln), why);
            if (!why.empty()) fail(ln, "a real kind: " + why.front());
            if (k.size() != 1) fail(ln, "a realkind line holds one kind");
            for (const RealKind& o : s.realKinds)
                if (o.type == k[0].type && o.name == k[0].name) fail(ln, "two real kinds " + o.type + ": " + o.name);
            s.realKinds.push_back(std::move(k[0]));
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
    for (const auto& [sheet, index, xl] : xLines) {   // every X part names a definition here, with its parameters
        Component& c = (sheet == 0 ? s.parts : s.sheets[sheet - 1].parts)[index].comp;
        if (isBlock(c)) {
            if (findSheet(s, c.subckt) == nullptr) fail(xl, c.id + ": the file has no sheet " + c.subckt);
            if (!c.params.empty()) fail(xl, c.id + ": a block has no parameters");
            continue;
        }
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
    refreshBlocks(s);
    return s;
}

}  // namespace ohm