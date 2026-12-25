// src/app/assist_next.cpp - assist.h: the next part, put at the end of a wire: turned the way the wire was pulled, where
// it touches nothing else, its other end grounded or joined to where it belongs.
#include "assist.h"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <sstream>

#include "ai_fix_paper.h"
#include "editor_internal.h"

namespace ohm {

namespace {

struct No { std::string why; };

std::vector<std::string> words(const std::string& s) {
    std::istringstream in(s);
    std::vector<std::string> out;
    for (std::string w; in >> w;) out.push_back(w);
    return out;
}

std::vector<std::string> pinNames(const Part& p) { return p.comp.type == "X" ? p.comp.nodes : findType(p.comp.type)->pins; }

int pinCalled(const Part& p, const std::string& name) {
    const std::vector<std::string> n = pinNames(p);
    const auto it = std::find(n.begin(), n.end(), name);
    if (it == n.end()) throw No{ p.comp.id + " has no pin " + name };
    return static_cast<int>(it - n.begin());
}

struct Sheetful {
    std::vector<Part>* parts;
    std::vector<Wire>* wires;
};

Sheetful sheetIn(Schematic& s, const std::string& name) {
    for (Sheet& q : s.sheets)
        if (!name.empty() && q.name == name) return { &q.parts, &q.wires };
    if (!name.empty()) throw No{ "there is no sheet " + name };
    return { &s.parts, &s.wires };
}

/// A new part as the editor makes it, at 0, 0.
Part made(const Schematic& s, const std::vector<Part>& parts, const Library& lib, const std::string& type, const std::string& what) {
    const TypeInfo* t = findType(type);
    if (t == nullptr) throw No{ "there is no part type " + type };
    Editor e;
    e.setLibrary(lib);
    Schematic empty;
    empty.real = s.real;
    e.load(empty);
    const bool byValue = t->mainParam == "value" || type == "V" || type == "I";
    if (!byValue && !what.empty() && type != "Switch" && lib.model(what) == nullptr && lib.subckt(what) == nullptr) throw No{ "the library has no " + what };
    const int k = e.place(Part::Type::Component, type, { 0, 0 }, 0, byValue ? std::string() : what);
    if (k < 0) throw No{ "it cannot be placed" };
    std::string error;
    if (byValue && !what.empty() && what != "sine") {
        if (type == "V" || type == "I") (void)e.setField(k, "wave", "0", error);
        if (!e.setField(k, type == "V" || type == "I" ? "offset" : "value", what, error)) throw No{ error };
    }
    Part p = e.doc().parts[static_cast<size_t>(k)];
    Schematic there;
    there.parts = parts;
    p.comp.id = ed::nextFreeId(there, Part::Type::Component, type);
    return p;
}

bool touch(const Box& a, const Box& b) { return a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1; }

/// The box of a part, half a step larger; a pin that is to be joined may lie on its edge.
bool covered(const Box& b, const std::vector<Part>& parts) {
    return std::any_of(parts.begin(), parts.end(), [&](const Part& p) { return p.type != Part::Type::Note && touch(b, partBox(p)); });
}

bool on(const Wire& w, Pt p) {
    return p.x >= std::min(w.a.x, w.b.x) && p.x <= std::max(w.a.x, w.b.x) && p.y >= std::min(w.a.y, w.b.y) && p.y <= std::max(w.a.y, w.b.y);
}

/// Does something else lie on this point, or on the way to it?
bool taken(Pt p, Pt free, const std::vector<Part>& parts, const std::vector<Wire>& wires) {
    if (p == free) return false;
    for (const Wire& w : wires)
        if (on(w, p)) return true;
    for (const Part& q : parts)
        for (const Pt& at : pinPositions(q))
            if (at == p) return true;
    return false;
}

/// How many wires run through the box.
int crossed(const Box& b, const std::vector<Wire>& wires) {
    int n = 0;
    for (const Wire& w : wires) {
        const Box q{ static_cast<double>(std::min(w.a.x, w.b.x)), static_cast<double>(std::min(w.a.y, w.b.y)), static_cast<double>(std::max(w.a.x, w.b.x)), static_cast<double>(std::max(w.a.y, w.b.y)) };
        n += q.x0 < b.x1 && b.x0 < q.x1 + 0.01 && q.y0 < b.y1 && b.y0 < q.y1 + 0.01;
    }
    return n;
}

/// Puts the part so that its pin `pin` is at `at`, or a few steps further that way (then a wire leads there).
void lay(Part& p, int pin, int far, const AssistEnd& end, bool ground, std::vector<Part>& parts, std::vector<Wire>& wires) {
    double best = 1e9;
    Part chosen = p;
    Pt from = end.at;
    static constexpr Pt kWays[] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };
    for (const Pt& way : kWays) {
        const bool back = end.wire && way.x == -end.way.x && way.y == -end.way.y;
        if (back) continue;   // over the wire itself
        for (int steps = 0; steps <= 8; ++steps) {
            const Pt start{ end.at.x + way.x * steps, end.at.y + way.y * steps };
            if (steps > 0 && taken(start, end.at, parts, wires)) break;
            for (int rot = 0; rot < 4; ++rot) {
                Part q = p;
                q.pos = { 0, 0 };
                q.rot = rot;
                const std::vector<Pt> at0 = pinPositions(q);
                q.pos = { start.x - at0[static_cast<size_t>(pin)].x, start.y - at0[static_cast<size_t>(pin)].y };
                const std::vector<Pt> at = pinPositions(q);
                const Box box = partBox(q);
                Box inner = box;   // its pins may touch, its body not
                inner.x0 += 0.1, inner.y0 += 0.1, inner.x1 -= 0.1, inner.y1 -= 0.1;
                if (covered(inner, parts)) continue;
                bool ok = true;
                for (size_t k = 0; k < at.size(); ++k) ok = ok && !taken(at[k], end.at, parts, wires);
                if (!ok) continue;
                // The body goes on the way the wire came, or the way the part leads.
                const Pt lead{ at[static_cast<size_t>(far)].x - start.x, at[static_cast<size_t>(far)].y - start.y };
                const int along = lead.x * way.x + lead.y * way.y;
                double cost = steps * 1.0 + crossed(inner, wires) * 6.0 + (along > 0 ? 0 : 8);
                if (way.x != end.way.x || way.y != end.way.y) cost += ground && way.y > 0 ? 0.5 : 4;
                if (ground && way.x == end.way.x && way.y == end.way.y && way.y == 0) cost += 1.5;   // down to ground reads best
                if (ground && lead.y < 0) cost += 6;
                if (cost < best) best = cost, chosen = q, from = start;
            }
        }
    }
    if (best > 1e8) throw No{ "there is no room here: move the wire's end to a free place" };
    p = chosen;
    if (!(from == end.at)) wires.push_back({ end.at, from });
    parts.push_back(p);
}

/// Every pin of the parts that were there keeps its company, but for the nets that were meant to be joined.
bool clean(const Schematic& was, const Schematic& now, const std::string& prefix, const HintPin& from, const HintPin& joined, bool ground) {
    const auto read = [](Schematic s) {
        Part g;
        g.type = Part::Type::Ground;
        g.comp.id = "GND?";
        g.pos = { -999999, -999999 };
        s.parts.push_back(g);
        s.real = false;
        refreshBlocks(s);
        return buildNetlist(s).pinNodes;
    };
    const auto a = read(was), b = read(now);
    const auto node = [&](const std::map<std::string, std::vector<std::string>>& m, const HintPin& p) {
        const auto it = m.find(prefix + p.part);
        return it == m.end() || p.pin >= static_cast<int>(it->second.size()) ? std::string("?") : it->second[static_cast<size_t>(p.pin)];
    };
    const std::string mine = node(a, from), other = ground ? "0" : joined.part.empty() ? "?" : node(a, joined);
    std::map<std::string, std::string> to, back;
    for (const auto& [id, nodes] : a) {
        if (id.rfind(prefix, 0) != 0) continue;   // another sheet
        const auto it = b.find(id);
        if (it == b.end()) return false;
        for (size_t k = 0; k < nodes.size() && k < it->second.size(); ++k) {
            const std::string& x = nodes[k];
            const std::string& y = it->second[k];
            if (to.emplace(x, y).first->second != y) return false;   // a net fell apart
            const auto [at, fresh] = back.emplace(y, x);
            if (fresh || at->second == x) continue;
            const bool meant = (at->second == mine || at->second == other) && (x == mine || x == other);
            if (!meant) return false;                                // two nets became one
        }
    }
    return true;
}

}  // namespace

AssistGhost assistNew(const Schematic& before, const Schematic& after, const std::string& sheet) {
    AssistGhost g;
    Schematic a = before, b = after;
    try {
        const Sheetful was = sheetIn(a, sheet), now = sheetIn(b, sheet);
        for (const Part& p : *now.parts) {
            const auto it = std::find_if(was.parts->begin(), was.parts->end(), [&](const Part& q) { return q.comp.id == p.comp.id; });
            if (it == was.parts->end() || !(it->pos == p.pos) || it->rot != p.rot || it->comp.params != p.comp.params) g.parts.push_back(p);
        }
        for (const Wire& w : *now.wires)
            if (std::none_of(was.wires->begin(), was.wires->end(), [&](const Wire& q) { return q.a == w.a && q.b == w.b; })) g.wires.push_back(w);
    } catch (const No&) {
        return {};
    }
    return g;
}

Schematic assistPut(const Schematic& now, const Library& library, const std::string& sheet, const AssistEnd& end, const std::vector<std::string>& steps, std::string& error) {
    error.clear();
    const bool puts = std::any_of(steps.begin(), steps.end(), [](const std::string& s) { return s.rfind("PUT", 0) == 0; });
    const bool joins = std::any_of(steps.begin(), steps.end(), [](const std::string& s) { return s.find("join ") != std::string::npos; });
    // Straight to another net: from the pin, without the loose wire.
    Schematic s = !puts && joins ? end.before : now;
    const Schematic was = s;
    try {
        const Sheetful on = sheetIn(s, sheet);
        Part part;
        int pin = 0;
        HintPin joined;
        bool grounded = false;
        for (const std::string& step : steps) {
            std::vector<std::string> w = words(step);
            if (w.empty()) continue;
            if (w[0] == "PUT" && w.size() >= 2) {
                part = made(s, *on.parts, library, w[1], w.size() > 2 ? w[2] : "");
                const int n = static_cast<int>(pinPositions(part).size());
                pin = w.size() > 3 ? pinCalled(part, w[3]) : 0;
                int far = n == 2 ? 1 - pin : -1;
                for (const std::string& q : steps) {   // the end that is to be grounded points down
                    const std::vector<std::string> e = words(q);
                    if (e.size() == 3 && e[0] == "END" && e[1] != "join") far = pinCalled(part, e[1]);
                }
                if (far < 0) far = (pin + 1) % n;
                lay(part, pin, far, end, steps.back().find("ground") != std::string::npos, *on.parts, *on.wires);
                pin = far;
            } else if (w[0] == "END" && w.size() >= 2) {
                const std::string& what = w.back();
                FixPins from{ part.comp.id.empty() ? FixPin{ end.from.part, end.from.pin } : FixPin{ part.comp.id, pin } };
                if (w[1] == "join" && w.size() == 3) {
                    const std::string to = what.substr(what.rfind('.') + 1);
                    std::string id = what.substr(0, what.rfind('.'));
                    if (const size_t dot = id.rfind('.'); dot != std::string::npos) id.erase(0, dot + 1);   // the sheet's prefix
                    if (what == "GROUND") {
                        FixPaper(*on.parts, *on.wires).ground(from);
                        grounded = true;
                        continue;
                    }
                    const auto p = std::find_if(on.parts->begin(), on.parts->end(), [&](const Part& q) { return q.comp.id == id; });
                    if (p == on.parts->end()) throw No{ "there is no part " + id };
                    joined = { id, pinCalled(*p, to) };
                    FixPaper paper(*on.parts, *on.wires);
                    const FixPins there{ { joined.part, joined.pin } };
                    std::string name = paper.label(there);
                    if (name.empty()) {
                        Schematic t;
                        t.parts = *on.parts;
                        name = ed::freeNetName(t);
                    }
                    paper.join(from, there, name);
                } else if (what == "ground" || what == "probe") {
                    if (part.comp.id.empty() && end.wire) {   // right at the wire's end
                        Part q;
                        q.type = what == "ground" ? Part::Type::Ground : Part::Type::Probe;
                        Schematic t;
                        t.parts = *on.parts;
                        q.comp.id = ed::nextFreeId(t, q.type, "");
                        q.pos = end.at;
                        on.parts->push_back(q);
                    } else if (what == "ground") {
                        FixPaper(*on.parts, *on.wires).ground(from);
                    } else {
                        (void)FixPaper(*on.parts, *on.wires).probe(from);
                    }
                    grounded = grounded || what == "ground";
                } else {
                    throw No{ "\"" + step + "\" is not a step Melange knows" };
                }
            } else {
                throw No{ "\"" + step + "\" is not a step Melange knows" };
            }
        }
        if (!clean(was, s, end.prefix, end.from, joined, grounded)) throw No{ "there is no room here: it would touch another wire" };
    } catch (const No& n) {
        error = n.why;
        return now;
    } catch (const std::exception& e) {
        error = e.what();
        return now;
    }
    return s;
}

}  // namespace ohm
