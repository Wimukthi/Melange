// src/core/sch_netlist.cpp - the netlist: which pins share which node, through the sheets and the buses.
#include "library.h"
#include "sch_net.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace ohm {

namespace {

/// A flip-flop's outputs, set and reset may be left open, every pin of a microcontroller (an open input reads 0), and
/// the supply pins of every digital part (then it keeps to its high parameter).
bool mayFloat(const std::string& type, int pin) {
    const TypeInfo* ti = findType(type);
    if (ti == nullptr || pin < 0 || pin >= static_cast<int>(ti->pins.size())) return false;
    if (type == "MCU") return true;
    const std::string& name = ti->pins[static_cast<size_t>(pin)];
    return name == "q" || name == "qn" || name == "set" || name == "reset" || (!ti->digital.empty() && (name == "vdd" || name == "vss"));
}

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

struct UnionFind {
    std::vector<int> parent;
    int add() {
        parent.push_back(static_cast<int>(parent.size()));
        return parent.back();
    }
    int find(int i) {
        while (parent[static_cast<size_t>(i)] != i) {
            int& up = parent[static_cast<size_t>(i)];
            up = parent[static_cast<size_t>(up)];
            i = up;
        }
        return i;
    }
    void unite(int a, int b) {
        a = find(a);
        b = find(b);
        if (a != b) parent[static_cast<size_t>(b)] = a;
    }
};

/// One drawing of the hierarchy: the main one, or a sheet as one block holds it.
struct Scope {
    const std::vector<Part>* parts;
    const std::vector<Wire>* wires;
    std::string prefix, sheet;      ///< "X1.", the sheet's name
    int up = -1;
    std::map<size_t, int> inside;   ///< part index of a block -> its scope
    std::map<std::string, int> nets;   ///< label name -> element
};

struct Pin {
    int scope = 0;
    size_t part = 0, k = 0;
    Pt pos;
    bool bus = false;
    int el = 0;
};

std::string lowered(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

/// An output that a library chip's program drives may be left open as well: hardly anyone uses all ten of a CD4017.
bool chipOutput(const Schematic& s, const Component& c, int pin) {
    if (c.type != "X" || pin < 0 || pin >= static_cast<int>(c.nodes.size())) return false;
    for (const Subcircuit& def : s.subckts)
        if (lowered(subcktTitle(def)) == lowered(c.subckt)) return static_cast<size_t>(pin) < def.pins.size() && isLogicOutput(def, def.pins[static_cast<size_t>(pin)]);
    return false;
}

/// v(a,b) and i(x) of a B source's expression, each name through `node` or `part`.
template <class F, class G>
std::string renameExpr(const std::string& e, F node, G part) {
    std::string out;
    for (size_t p = 0; p < e.size();) {
        const char c = static_cast<char>(std::tolower(static_cast<unsigned char>(e[p])));
        const bool call = (c == 'v' || c == 'i') && (p == 0 || !std::isalnum(static_cast<unsigned char>(e[p - 1]))) && p + 1 < e.size() && e[p + 1] == '(';
        const size_t close = call ? e.find(')', p) : std::string::npos;
        if (close == std::string::npos) {
            out += e[p++];
            continue;
        }
        out += e.substr(p, 2);
        std::string word;
        for (size_t q = p + 2; q <= close; ++q) {
            if (e[q] != ',' && e[q] != ')') {
                if (e[q] != ' ') word += e[q];
                continue;
            }
            out += (c == 'v' ? node(word) : part(word)) + e[q];
            word.clear();
        }
        p = close + 1;
    }
    return out;
}

std::vector<Scope> scopesOf(const Schematic& s) {
    std::vector<Scope> out;
    out.push_back({ &s.parts, &s.wires, "", "", -1, {}, {} });
    size_t total = 0;
    for (size_t i = 0; i < out.size(); ++i) {
        std::set<std::string> ids;
        const std::vector<Part>& parts = *out[i].parts;
        if ((total += parts.size()) > 20000) throw CircuitError("The sheets make too many parts");
        for (size_t k = 0; k < parts.size(); ++k) {
            const Part& p = parts[k];
            if (!ids.insert(p.comp.id).second) throw CircuitError("Two parts named " + out[i].prefix + p.comp.id);
            if (!isBlock(p)) continue;
            const Sheet* sh = findSheet(s, p.comp.subckt);
            if (sh == nullptr) throw CircuitError(out[i].prefix + p.comp.id + ": there is no sheet " + p.comp.subckt);
            for (int u = static_cast<int>(i); u >= 0; u = out[static_cast<size_t>(u)].up)
                if (out[static_cast<size_t>(u)].sheet == sh->name) throw CircuitError("The sheet " + sh->name + " holds itself: " + out[i].prefix + p.comp.id);
            if (out.size() >= 2000) throw CircuitError("The sheets make too many blocks");
            out[i].inside[k] = static_cast<int>(out.size());
            out.push_back({ &sh->parts, &sh->wires, out[i].prefix + p.comp.id + ".", sh->name, static_cast<int>(i), {}, {} });
        }
    }
    return out;
}

}  // namespace

Netlist buildNetlist(const Schematic& drawn) {
    Schematic s = drawn;
    refreshBlocks(s);
    std::vector<Scope> scopes = scopesOf(s);
    UnionFind uf;
    const int ground = uf.add();
    bool hasGround = false;
    Netlist n;

    // The elements: ground, every pin, every wire, and the nets only a bus or a block's pin names.
    std::vector<Pin> pins;
    std::vector<size_t> firstPin;   // of each scope
    const auto netOf = [&](int scope, const std::string& name) {
        if (name == "0") {
            hasGround = true;
            return ground;
        }
        auto& nets = scopes[static_cast<size_t>(scope)].nets;
        const auto it = nets.find(name);
        if (it != nets.end()) return it->second;
        const int el = uf.add();
        nets.emplace(name, el);
        return el;
    };
    std::vector<char> onSomeWire;
    std::map<int, std::vector<std::pair<int, std::string>>> buses;   // a bus -> what names its nets: a scope and a bus name
    std::vector<std::pair<int, int>> tapWires;                       // a plain wire on a bus: its scope and element
    for (size_t sc = 0; sc < scopes.size(); ++sc) {
        firstPin.push_back(pins.size());
        const std::vector<Part>& parts = *scopes[sc].parts;
        const std::vector<Wire>& wires = *scopes[sc].wires;
        std::vector<int> wireEl;
        for (size_t w = 0; w < wires.size(); ++w) wireEl.push_back(uf.add());
        // A wire end touching another wire anywhere joins the two; a bus joins only buses.
        for (size_t w = 0; w < wires.size(); ++w)
            for (size_t j = 0; j < wires.size(); ++j)
                if (j != w && (onWire(wires[w].a, wires[j]) || onWire(wires[w].b, wires[j]))) {
                    if (wires[w].bus == wires[j].bus) uf.unite(wireEl[w], wireEl[j]);
                    else if (wires[j].bus) tapWires.emplace_back(static_cast<int>(sc), wireEl[w]);
                }
        std::map<std::pair<Pt, bool>, int> atPoint;
        for (size_t i = 0; i < parts.size(); ++i) {
            const Part& q = parts[i];
            const std::vector<Pt> pp = pinPositions(q);
            for (size_t k = 0; k < pp.size(); ++k) {
                Pin pin;
                pin.scope = static_cast<int>(sc);
                pin.part = i;
                pin.k = k;
                pin.pos = pp[k];
                pin.bus = (q.type == Part::Type::Label && !busNets(q.comp.expr).empty()) || (isBlock(q) && !busNets(q.comp.nodes[k]).empty());
                pin.el = uf.add();
                // A pin anywhere on a wire joins it, pins at the same point join each other.
                bool touches = false, wrong = false;
                for (size_t w = 0; w < wires.size(); ++w)
                    if (onWire(pin.pos, wires[w])) {
                        if (wires[w].bus == pin.bus) uf.unite(pin.el, wireEl[w]), touches = true;
                        else wrong = true;
                    }
                const std::string who = scopes[sc].prefix + q.comp.id;
                if (wrong && !touches)
                    n.warnings.push_back(pin.bus ? who + " is a bus: draw its wires with the Bus tool" : who + " is on a bus: lead a wire with a net label to it");
                const auto at = atPoint.emplace(std::pair(pin.pos, pin.bus), pin.el);
                if (!at.second) uf.unite(pin.el, at.first->second);
                if (q.type == Part::Type::Ground) uf.unite(ground, pin.el), hasGround = true;
                if (q.type == Part::Type::Label && !pin.bus) uf.unite(netOf(pin.scope, q.comp.expr), pin.el);
                if (isBlock(q) && !pin.bus) uf.unite(pin.el, netOf(scopes[sc].inside.at(i), q.comp.nodes[k]));
                onSomeWire.push_back(touches || wrong);
                pins.push_back(pin);
            }
        }
    }
    if (!hasGround) throw CircuitError("The circuit has no ground");

    // The buses: the first nets of everything on one are one net, the second ones, ...
    for (const Pin& pin : pins) {
        if (!pin.bus) continue;
        const Part& q = (*scopes[static_cast<size_t>(pin.scope)].parts)[pin.part];
        buses[uf.find(pin.el)].emplace_back(isBlock(q) ? scopes[static_cast<size_t>(pin.scope)].inside.at(pin.part) : pin.scope,
                                            isBlock(q) ? q.comp.nodes[pin.k] : q.comp.expr);
    }
    for (const auto& [el, names] : buses) {
        const std::vector<std::string> a = busNets(names[0].second);
        for (size_t j = 0; j < names.size(); ++j) {
            const std::vector<std::string> b = busNets(names[j].second);
            for (size_t k = 0; k < std::min(a.size(), b.size()); ++k) uf.unite(netOf(names[0].first, a[k]), netOf(names[j].first, b[k]));
            if (a.size() != b.size())
                n.warnings.push_back("The buses " + names[0].second + " and " + names[j].second + " are joined but do not have as many nets");
        }
    }
    for (const auto& [sc, el] : tapWires) {
        bool named = uf.find(el) == uf.find(ground);
        for (const auto& net : scopes[static_cast<size_t>(sc)].nets) named = named || uf.find(net.second) == uf.find(el);
        if (!named) n.warnings.push_back("A wire on a bus has no net label saying which of its nets it is");
    }

    // Every net with a ground is node "0"; a labelled net takes the label's name, the other nets the id of their first
    // pin - the main drawing's names first, then each sheet's with its block's id before them.
    std::map<int, std::string> names;
    names.emplace(uf.find(ground), "0");
    std::map<std::pair<int, int>, int> pinsPerNet;   // within one drawing
    for (size_t sc = 0; sc < scopes.size(); ++sc) {
        const size_t from = firstPin[sc], to = sc + 1 < scopes.size() ? firstPin[sc + 1] : pins.size();
        const std::vector<Part>& parts = *scopes[sc].parts;
        for (size_t i = from; i < to; ++i) {
            const Part& q = parts[pins[i].part];
            if (q.type == Part::Type::Label && !pins[i].bus) names.emplace(uf.find(pins[i].el), scopes[sc].prefix + q.comp.expr);
        }
        for (const auto& net : scopes[sc].nets) names.emplace(uf.find(net.second), scopes[sc].prefix + net.first);
        for (size_t i = from; i < to; ++i) {
            if (!pins[i].bus) names.emplace(uf.find(pins[i].el), scopes[sc].prefix + parts[pins[i].part].comp.id + "." + std::to_string(pins[i].k));
            ++pinsPerNet[{ static_cast<int>(sc), uf.find(pins[i].el) }];
        }
    }

    for (size_t sc = 0; sc < scopes.size(); ++sc) {
        const std::string& prefix = scopes[sc].prefix;
        const std::vector<Part>& parts = *scopes[sc].parts;
        size_t pin = firstPin[sc];
        std::map<std::string, std::string> local;   // a sheet's own name of a net, as its B sources write it -> the node
        if (sc > 0) {
            for (const auto& net : scopes[sc].nets) local[lowered(net.first)] = names.at(uf.find(net.second));
            for (size_t i = pin; i < (sc + 1 < scopes.size() ? firstPin[sc + 1] : pins.size()); ++i)
                if (!pins[i].bus) local[lowered(parts[pins[i].part].comp.id + "." + std::to_string(pins[i].k))] = names.at(uf.find(pins[i].el));
        }
        for (size_t i = 0; i < parts.size(); ++i) {
            const Part& p = parts[i];
            const std::string id = prefix + p.comp.id;
            std::vector<std::string> nodes;
            for (; pin < pins.size() && pins[pin].scope == static_cast<int>(sc) && pins[pin].part == i; ++pin) {
                nodes.push_back(pins[pin].bus ? std::string() : names.at(uf.find(pins[pin].el)));
                // A pin whose net holds nothing else here and touches no wire is unconnected: a warning, not an error.
                if (!onSomeWire[pin] && !(p.type == Part::Type::Probe && !p.comp.model.empty()) && !(p.type == Part::Type::Component && findType(p.comp.type) != nullptr && !findType(p.comp.type)->digital.empty() && mayFloat(p.comp.type, static_cast<int>(pins[pin].k))) && !(p.type == Part::Type::Component && chipOutput(s, p.comp, static_cast<int>(pins[pin].k))) && pinsPerNet[{ static_cast<int>(sc), uf.find(pins[pin].el) }] == 1) n.warnings.push_back(id + " has an unconnected pin");
            }
            if (p.type == Part::Type::Component && !isBlock(p)) {
                if (findType(p.comp.type) == nullptr) throw CircuitError(id + ": there is no part type " + p.comp.type);
                Component c = p.comp;
                c.id = id;
                c.nodes = nodes;   // the saved nodes are stale
                if (sc > 0) {
                    for (std::string& r : c.refs) r = prefix + r;
                    if (c.type == "B")
                        c.expr = renameExpr(
                            c.expr, [&](const std::string& w) { const auto it = local.find(lowered(w)); return it == local.end() ? w : it->second; },
                            [&](const std::string& w) {
                                for (const Part& q : parts)
                                    if (lowered(q.comp.id) == lowered(w)) return prefix + q.comp.id;
                                return w;
                            });
                }
                n.circuit.components.push_back(std::move(c));
            } else if (p.type == Part::Type::Probe) {
                n.probes[id] = nodes[0];
                n.probeIds.push_back(id);
                if (!p.comp.model.empty()) {   // it measures that part's current
                    n.probeParts[id] = prefix + p.comp.model;
                    const bool there = std::any_of(parts.begin(), parts.end(), [&](const Part& q) { return q.type == Part::Type::Component && q.comp.id == p.comp.model; });
                    if (!there) n.warnings.push_back(id + " measures the current of " + p.comp.model + ", which is not on its sheet");
                }
            }
            if (!nodes.empty()) n.pinNodes[id] = std::move(nodes);
        }
    }
    n.circuit.subckts = s.subckts;
    if (s.real) n.circuit = realCircuit(n.circuit, s.realKinds);   // the parts as real ones; pinNodes stay the drawn nets
    return n;
}

Netlist sheetView(const Netlist& n, const std::string& prefix) {
    if (prefix.empty()) return n;
    Netlist v = n;
    v.pinNodes.clear();
    v.probes.clear();
    for (auto it = n.pinNodes.lower_bound(prefix); it != n.pinNodes.end() && it->first.rfind(prefix, 0) == 0; ++it) v.pinNodes[it->first.substr(prefix.size())] = it->second;
    for (auto it = n.probes.lower_bound(prefix); it != n.probes.end() && it->first.rfind(prefix, 0) == 0; ++it) v.probes[it->first.substr(prefix.size())] = it->second;
    return v;
}

}  // namespace ohm
