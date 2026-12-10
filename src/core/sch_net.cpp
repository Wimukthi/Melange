// src/core/sch_net.cpp - pin geometry and the netlist: which pins share which node.
#include "sch_net.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <string>
#include <vector>

namespace ohm {

namespace {

/// One quarter turn clockwise: an offset (dx, dy) becomes (-dy, dx).
Pt turn(Pt o) { return {-o.y, o.x}; }

Pt add(Pt a, Pt b) { return {a.x + b.x, a.y + b.y}; }

struct UnionFind {
    std::vector<int> parent;
    explicit UnionFind(size_t n) : parent(n) {
        for (size_t i = 0; i < n; ++i) parent[i] = static_cast<int>(i);
    }
    int find(int i) {
        while (parent[i] != i) {
            parent[i] = parent[parent[i]];
            i = parent[i];
        }
        return i;
    }
    void unite(int a, int b) {
        a = find(a);
        b = find(b);
        if (a != b) parent[b] = a;
    }
};

/// True when the point lies on the wire, ends included.  A diagonal wire (which the editor never
/// produces) connects only at its two ends.
bool onWire(Pt p, const Wire& w) {
    if (w.a == w.b) return p == w.a;
    if (w.a.y == w.b.y)
        return p.y == w.a.y && p.x >= std::min(w.a.x, w.b.x) && p.x <= std::max(w.a.x, w.b.x);
    if (w.a.x == w.b.x)
        return p.x == w.a.x && p.y >= std::min(w.a.y, w.b.y) && p.y <= std::max(w.a.y, w.b.y);
    return p == w.a || p == w.b;
}

}  // namespace

std::vector<Pt> pinPositions(const Part& p) {
    if (p.type == Part::Type::Note) return {};
    if (p.type != Part::Type::Component) return {p.pos};  // Ground, Probe and Label have a single pin
    int rot = p.rot & 3;
    Pt o;
    auto turned = [&](Pt offset) {
        o = offset;
        for (int i = 0; i < rot; ++i) o = turn(o);
        return add(p.pos, o);
    };
    std::vector<Pt> pins;
    if (p.comp.type == "NPN" || p.comp.type == "PNP" || p.comp.type == "NMOS" || p.comp.type == "PMOS" ||
        p.comp.type == "NJFET" || p.comp.type == "PJFET")
        pins = {turned({1, -2}), turned({-2, 0}), turned({1, 2})};
    else if (p.comp.type == "NMOS4" || p.comp.type == "PMOS4")
        pins = {turned({1, -2}), turned({-2, 0}), turned({1, 2}), turned({2, 0})};
    else if (p.comp.type == "E" || p.comp.type == "G")
        pins = {turned({-2, 0}), turned({2, 0}), turned({-2, -2}), turned({2, -2})};
    else if (p.comp.type == "K")
        pins = {};
    else if (p.comp.type == "OpAmp")
        pins = {turned({3, 0}), turned({-3, 1}), turned({-3, -1})};
    else if (p.comp.type == "X") {
        const int n = static_cast<int>(p.comp.nodes.size()), left = (n + 1) / 2;
        for (int k = 0; k < n; ++k) {
            const int side = k < left ? left : n - left, j = k < left ? k : k - left;
            pins.push_back(turned({k < left ? -3 : 3, 2 * j - (side - 1)}));
        }
    }
    else
        pins = {turned({-2, 0}), turned({2, 0})};
    return pins;
}

std::string checkLabelName(const std::string& name) {
    if (name.empty()) return "A net label needs a name";
    if (name.size() > 40) return "A net name has at most 40 characters";
    for (char c : name)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '+' && c != '-')
            return "A net name has only letters, digits, _ + and -: " + name;
    return {};
}

Netlist buildNetlist(const Schematic& s) {
    for (size_t i = 0; i < s.parts.size(); ++i)
        for (size_t j = i + 1; j < s.parts.size(); ++j)
            if (s.parts[i].comp.id == s.parts[j].comp.id)
                throw CircuitError("Two parts named " + s.parts[i].comp.id);
    bool hasGround = false;
    for (const Part& p : s.parts)
        if (p.type == Part::Type::Ground || (p.type == Part::Type::Label && p.comp.expr == "0")) hasGround = true;
    if (!hasGround) throw CircuitError("The circuit has no ground");

    // Pins of every part, in part order.  Union-find elements: the pins, then two wire-end nodes
    // and one wire-body node per wire.
    struct Pin {
        int part = 0, k = 0;
        Pt pos;
    };
    std::vector<Pin> pins;
    for (size_t i = 0; i < s.parts.size(); ++i) {
        const std::vector<Pt> pp = pinPositions(s.parts[i]);
        for (size_t k = 0; k < pp.size(); ++k) pins.push_back({static_cast<int>(i), static_cast<int>(k), pp[k]});
    }
    const size_t W = s.wires.size(), P = pins.size();
    UnionFind uf(P + 3 * W);
    auto pinNode = [&](size_t i) { return static_cast<int>(i); };
    auto endNode = [&](size_t w, int k) { return static_cast<int>(P + 2 * w + k); };
    auto bodyNode = [&](size_t w) { return static_cast<int>(P + 2 * W + w); };

    for (size_t w = 0; w < W; ++w) {
        uf.unite(endNode(w, 0), bodyNode(w));
        uf.unite(endNode(w, 1), bodyNode(w));
    }
    // A wire end touching another wire anywhere joins the two.
    for (size_t w = 0; w < W; ++w)
        for (size_t j = 0; j < W; ++j)
            if (j != w) {
                if (onWire(s.wires[w].a, s.wires[j])) uf.unite(endNode(w, 0), bodyNode(j));
                if (onWire(s.wires[w].b, s.wires[j])) uf.unite(endNode(w, 1), bodyNode(j));
            }
    // A pin anywhere on a wire joins the wire.
    for (size_t i = 0; i < P; ++i)
        for (size_t w = 0; w < W; ++w)
            if (onWire(pins[i].pos, s.wires[w])) uf.unite(pinNode(i), bodyNode(w));
    // Pins at the same point join each other.
    std::map<Pt, size_t> atPoint;
    for (size_t i = 0; i < P; ++i) {
        auto it = atPoint.find(pins[i].pos);
        if (it == atPoint.end())
            atPoint.emplace(pins[i].pos, i);
        else
            uf.unite(pinNode(i), pinNode(it->second));
    }

    // Labels of the same name join their nets.
    std::map<std::string, size_t> labelPin;
    for (size_t i = 0; i < P; ++i) {
        const Part& q = s.parts[pins[i].part];
        if (q.type != Part::Type::Label) continue;
        const auto it = labelPin.find(q.comp.expr);
        if (it == labelPin.end()) labelPin.emplace(q.comp.expr, i);
        else uf.unite(pinNode(i), pinNode(it->second));
    }

    // Every net that holds a Ground (or a label "0") is node "0"; a labelled net takes the label's name, the other
    // nets the id of their first pin.
    std::vector<char> isGround(uf.parent.size(), 0);
    for (size_t i = 0; i < P; ++i) {
        const Part& q = s.parts[pins[i].part];
        if (q.type == Part::Type::Ground || (q.type == Part::Type::Label && q.comp.expr == "0")) isGround[uf.find(pinNode(i))] = 1;
    }
    std::map<int, std::string> names;
    for (size_t i = 0; i < P; ++i) {
        const Part& q = s.parts[pins[i].part];
        const int r = uf.find(pinNode(i));
        if (q.type == Part::Type::Label && !isGround[r] && !names.count(r)) names.emplace(r, q.comp.expr);
    }
    for (size_t i = 0; i < P; ++i) {
        const int r = uf.find(pinNode(i));
        if (!isGround[r] && !names.count(r))
            names.emplace(r, s.parts[pins[i].part].comp.id + "." + std::to_string(pins[i].k));
    }
    std::vector<std::string> nodeName(P);
    for (size_t i = 0; i < P; ++i)
        nodeName[i] = isGround[uf.find(pinNode(i))] ? std::string("0") : names[uf.find(pinNode(i))];

    // A pin whose net holds nothing else and touches no wire is unconnected: a warning, not an error.
    std::vector<char> onSomeWire(P, 0);
    for (size_t i = 0; i < P; ++i)
        for (size_t w = 0; w < W; ++w)
            if (onWire(pins[i].pos, s.wires[w])) onSomeWire[i] = 1;
    std::map<int, int> pinsPerNet;
    for (size_t i = 0; i < P; ++i) ++pinsPerNet[uf.find(pinNode(i))];

    Netlist n;
    for (size_t i = 0; i < P; ++i) n.pinNodes[s.parts[pins[i].part].comp.id].push_back(nodeName[i]);
    size_t pin = 0;  // the index of the first pin of the part being visited; pins are in part order
    for (size_t i = 0; i < s.parts.size(); ++i) {
        const Part& p = s.parts[i];
        int npins = p.type == Part::Type::Note ? 0 : 1;
        if (p.type == Part::Type::Component) {
            const TypeInfo* ti = findType(p.comp.type);
            if (ti == nullptr) throw CircuitError(p.comp.id + ": there is no part type " + p.comp.type);
            npins = static_cast<int>(p.comp.type == "X" ? p.comp.nodes.size() : ti->pins.size());
            Component c = p.comp;
            c.nodes.clear();  // the saved nodes are stale; every pin gets its computed node below
            for (int k = 0; k < npins; ++k) c.nodes.push_back(nodeName[pin + k]);
            n.circuit.components.push_back(std::move(c));
        } else if (p.type == Part::Type::Probe) {
            n.probes[p.comp.id] = nodeName[pin];
        }
        for (int k = 0; k < npins; ++k)
            if (!onSomeWire[pin + k] && pinsPerNet[uf.find(pinNode(pin + k))] == 1)
                n.warnings.push_back(p.comp.id + " has an unconnected pin");
        pin += npins;
    }
    n.circuit.subckts = s.subckts;
    return n;
}

}  // namespace ohm