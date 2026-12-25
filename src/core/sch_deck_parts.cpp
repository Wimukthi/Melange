// src/core/sch_deck_parts.cpp - the parts of an imported deck: the SPICE reader's components, the subcircuits and the logic
// devices, with the pins of the drawing; and their names in expressions and analyses.  See sch_deck.h.
#include "sch_deck.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

#include "sch_kicad_parts.h"
#include "sim_spice.h"
#include "sim_spice_expand.h"

namespace ohm::deck {

using kicad::Placed;

class Placer {
public:
    explicit Placer(Reader& r) : r_(r), m_(r.d, r.defs_.dir, r.lib) {}

    kicad::Parts make(std::vector<Analysis>& analyses) {
        SpiceDeck deck = read();
        std::map<std::string, size_t> byName;
        for (size_t k = 0; k < r_.items_.size(); ++k) byName[nameOf(k)] = k;
        for (Component& c : deck.circuit.components) {
            if (c.id == "rmelange0") continue;
            size_t at = SIZE_MAX;
            std::string end;
            if (byName.count(c.id) != 0) at = byName[c.id];
            else if ((c.id.rfind("b_", 0) == 0 || (c.type == "Laplace" && c.id.size() > 2 && c.id[1] == '_')) && byName.count(c.id.substr(2)) != 0) at = byName[c.id.substr(2)];
            else if (c.id.size() > 4 && byName.count(c.id.substr(1, c.id.size() - 4)) != 0)   // "rc1_rs": the resistance inside c1
                at = byName[c.id.substr(1, c.id.size() - 4)], end = c.id.substr(c.id.size() - 3);
            component(std::move(c), at, end);
        }
        for (size_t k = 0; k < r_.items_.size(); ++k) {
            const std::string name = nameOf(k);
            if (name[0] == 'x') instance(r_.items_[k], name);
            if (name[0] == 'a') device(r_.items_[k], name);
        }
        ground();
        rails();
        for (Analysis& a : deck.analyses) a.step = r_.step_;
        rename(r_.d, m_.out, r_.nets_, placed_, deck.analyses);
        analyses = std::move(deck.analyses);
        say();
        return std::move(m_.out);
    }

private:
    Reader& r_;
    kicad::Mapper m_;
    std::map<std::string, size_t> placed_;       ///< a deck's part -> its place in out.placed
    std::map<std::string, const Item*> amps_;    ///< the ideal op-amps, by id

    std::string nameOf(size_t k) const {
        const std::vector<std::string> t = spiceTokens(lower(r_.items_[k].line));
        return t.empty() ? " " : t[0];
    }
    void left(const Item& item, const std::string& why) {
        r_.left_.push_back(item.ref + (why.empty() ? "" : " (" + why + ")"));
        m_.out.leftAt.push_back({ item.ref + " " + item.symbol.value, { item.symbol.scope, item.symbol.at } });
    }

    /// The deck read; the lines that the reader refuses are made simpler until it takes the rest.
    SpiceDeck read() {
        std::vector<Reader::Line> lines = r_.deckLines();
        for (size_t tries = lines.size() * 3 + 10; tries > 0; --tries) {
            std::string text;
            for (const Reader::Line& l : lines) text += l.text + "\n";
            try {
                return readSpice(text, r_.defs_.dir);
            } catch (const CircuitError& e) {
                const std::string what = e.what();
                const int n = what.rfind("line ", 0) == 0 ? std::atoi(what.c_str() + 5) : 0;
                if (n < 3 || static_cast<size_t>(n) > lines.size() || lines[static_cast<size_t>(n) - 1].text == "*") throw;
                const size_t colon = what.find(": ");
                r_.refuse(lines[static_cast<size_t>(n) - 1], colon == std::string::npos ? what : what.substr(colon + 2));
            }
        }
        throw CircuitError("its SPICE lines cannot be read");
    }

    /// The uses of a part's nodes: the pins of its item, each once.
    std::vector<Placed::Use> uses(const std::vector<std::string>& nodes, const Item* item) {
        std::vector<Placed::Use> out;
        std::vector<char> taken(item != nullptr ? item->pins.size() : 0, 0);
        for (const std::string& n : nodes) {
            Placed::Use u;
            for (size_t k = 0; k < taken.size(); ++k)
                if (!taken[k] && lower(item->pins[k].node) == n) {
                    taken[k] = 1;
                    u = item->pins[k].use;
                    break;
                }
            if (u.net < 0) u.net = r_.net(n);
            out.push_back(u);
        }
        return out;
    }

    void put(const std::string& name, Component c, const Item* item, std::vector<Placed::Use> u, const std::string& end = std::string()) {
        kicad::Symbol s;
        if (item != nullptr) s = item->symbol;
        s.ref.clear();
        for (char ch : item != nullptr ? item->ref : name) s.ref += std::isalnum(static_cast<unsigned char>(ch)) || ch == '_' ? ch : '_';
        if (m_.addUses(s, std::move(c), std::move(u), end)) placed_[name] = m_.out.placed.size() - 1;
    }

    void component(Component c, size_t at, const std::string& end) {
        const Item* item = at == SIZE_MAX ? nullptr : &r_.items_[at];
        const std::string name = c.id;
        if (item != nullptr && end.empty() && std::string("dqjm").find(name[0]) != std::string::npos) {
            for (const std::string& w : spiceTokens(lower(item->line))) {
                const auto b = r_.bound_.find(w);
                if (b != r_.bound_.end()) {
                    c.type = b->second.type;
                    if (c.nodes.size() > findType(c.type)->pins.size()) c.nodes.resize(findType(c.type)->pins.size());
                    applyModel(c, b->second);
                } else if (const auto l = r_.models_.find(w); l != r_.models_.end() && c.type != "B") {
                    c.model = l->second;
                }
            }
        }
        std::vector<Placed::Use> u = uses(c.nodes, item);
        put(name, std::move(c), item, std::move(u), end);
    }

    /// A parameter's value; false for one that cannot be evaluated.
    bool value(std::string e, double& v) const {
        if (spiceNumber(e, v)) return true;
        if (e.size() >= 2 && (e.front() == '{' || e.front() == '\'')) e = e.substr(1, e.size() - 2);
        try {
            v = spicex::evalConst(e, r_.params_, 0);
            return true;
        } catch (const CircuitError&) {
            return false;
        }
    }

    void placeInstance(const Item& item, const std::string& name, const Subcircuit& def, const std::map<std::string, double>& numbers, const std::vector<std::string>& nodes, bool amp) {
        for (const Subcircuit& s : m_.out.subckts)
            if (s.name == def.name && s.pins != def.pins) {   // another symbol of it came first, with its pins in another order
                std::vector<Item::Pin> pins;
                std::vector<std::string> moved;
                Item seen = item;
                for (const std::string& pin : s.pins) {
                    const size_t k = static_cast<size_t>(std::find(def.pins.begin(), def.pins.end(), pin) - def.pins.begin());
                    if (k >= nodes.size() || k >= item.pins.size()) return left(item, def.name + " has two symbols");
                    moved.push_back(nodes[k]), pins.push_back(item.pins[k]);
                }
                seen.pins = pins;
                return placeInstance(seen, name, s, numbers, moved, amp);
            }
        Component c = m_.instance(def);
        if (amp) c.model = "opamp";
        if (const auto p = r_.programs_.find(lower(item.ref)); p != r_.programs_.end() && !microCode(def).empty()) c.expr = p->second;
        for (const auto& [k, v] : numbers)
            if (const auto p = def.params.find(k); p != def.params.end() && p->second != v) c.params[k] = v;
        std::vector<Placed::Use> u;
        for (size_t k = 0; k < nodes.size(); ++k) u.push_back(k < item.pins.size() ? item.pins[k].use : Placed::Use{ r_.net(nodes[k]), false, {} });
        put(name, std::move(c), &item, std::move(u));
    }

    void instance(const Item& item, const std::string& name) {
        const std::vector<std::string> t = spiceTokens(spiceTightEquals(item.line));
        size_t end = t.size();
        while (end > 1 && (t[end - 1].find('=') != std::string::npos || lower(t[end - 1]) == "params:")) --end;
        if (end < 3) return left(item, "it names no subcircuit");
        const std::string called = t[end - 1];
        std::map<std::string, std::string> params;
        std::map<std::string, double> numbers;
        for (size_t k = end; k < t.size(); ++k) {
            const size_t eq = t[k].find('=');
            double v = 0;
            if (eq == std::string::npos || !value(lower(t[k].substr(eq + 1)), v)) continue;
            params[lower(t[k].substr(0, eq))] = spiceFmt(v);
            numbers[lower(t[k].substr(0, eq))] = v;
        }
        std::vector<std::string> nodes;
        for (size_t k = 1; k + 1 < end; ++k) nodes.push_back(lower(t[k]));
        const Subcircuit* def = r_.defs_.find(called, item.file, params);
        std::string why = r_.defs_.why();
        if (def != nullptr && def->pins.size() != nodes.size()) {
            why = "its subcircuit has " + std::to_string(def->pins.size()) + " pins, not " + std::to_string(nodes.size());
            def = nullptr;
        }
        if (def == nullptr && item.symbol.pins.empty()) {   // a netlist: Melange's own, if the pins are as many
            const Subcircuit* own = r_.lib.subckt(called);
            if (own != nullptr && own->pins.size() == nodes.size()) def = own;
        }
        if (def != nullptr) {
            if (item.shape.size() == nodes.size()) {
                std::vector<size_t> order = amplifier(item.symbol);
                const bool amp = !order.empty();
                if (!amp) order = sides(item.shape);
                const Subcircuit turned = reordered(*def, order);
                std::vector<std::string> moved;
                Item seen = item;
                for (size_t k = 0; k < order.size(); ++k) moved.push_back(nodes[order[k]]), seen.pins[k] = item.pins[order[k]];
                return placeInstance(seen, name, turned, numbers, moved, amp);
            }
            return placeInstance(item, name, *def, numbers, nodes, drawnAsAmp(*def));
        }
        if (!item.symbol.pins.empty()) {   // one of Melange's, by its pins' names
            kicad::Symbol s = item.symbol;
            s.value = called;
            const size_t before = m_.out.placed.size();
            if (m_.plainPart(s) && m_.out.placed.size() > before) {
                placed_[name] = before;
                if (m_.out.placed[before].comp.type == "OpAmp") amps_[m_.out.placed[before].comp.id] = &item;
                return;
            }
        }
        left(item, called + (why.empty() ? "" : ": " + why));
    }

    /// A logic device: a gate or flip-flop of Melange where it is one, else a subcircuit that holds it.
    void device(const Item& item, const std::string& name) {
        std::vector<std::string> t = spiceTokens(spiceTightEquals(lower(item.line)));
        if (t.size() < 10) return left(item, "it is not a device that Melange knows");
        std::map<std::string, double> w;
        for (size_t k = 10; k < t.size(); ++k) {
            const size_t eq = t[k].find('=');
            double v = 0;
            if (eq != std::string::npos && value(t[k].substr(eq + 1), v)) w[t[k].substr(0, eq)] = v, t[k] = t[k].substr(0, eq + 1) + spiceFmt(v);
        }
        std::string& kind = t[9];
        const std::string written = kind;
        if (kind == "schmtbuf" || kind == "schmtinv" || kind == "diffschmtbuf" || kind == "diffschmtinv" || kind == "diffschmitt") kind = "schmitt";
        if (kind == "inv" || kind == "buf1") kind = "buf";
        const std::string com = t[8];
        const auto used = [&](size_t k) { return t[k] != com; };
        const auto drawn = [&](size_t k) {
            const bool known = item.pins.size() >= k && item.pins[k - 1].use.net >= 0;
            return known ? item.pins[k - 1].use : Placed::Use{ r_.net(t[k]), false, {} };
        };
        const auto use = [&](size_t k) { return used(k) ? drawn(k) : Placed::Use{}; };
        const auto get = [&](const char* key, double other) { const auto it = w.find(key); return it == w.end() ? other : it->second; };
        const double high = get("vhigh", 1);
        const bool usual = com == "0" && high > 0 && get("vlow", 0) == 0 && w.count("ref") == 0;
        const auto logic = [&](Component c) {
            const double td = std::max(get("td", 0), get("trise", 0));
            c.set("high", high).set("hyst", 0.02).set("delay", td > 0 ? td : 1e-9).set("rout", get("rout", 1) > 0 ? get("rout", 1) : 1);
            return c;
        };
        std::vector<size_t> in;
        for (size_t k = 1; k <= 5; ++k)
            if (used(k)) in.push_back(k);
        const bool q = used(7), qn = used(6);
        if (usual && q != qn && ((kind == "buf" && in.size() == 1) || ((kind == "and" || kind == "or" || kind == "xor") && in.size() == 2))) {
            Component c;
            c.type = kind == "buf" ? "Inverter" : "Gate";
            c.set("kind", kind == "buf" ? (q ? 1 : 0) : (kind == "and" ? 0 : kind == "or" ? 2 : 4) + (q ? 0 : 1));
            std::vector<Placed::Use> u{ use(q ? 7 : 6) };
            for (const size_t k : in) u.push_back(use(k));
            return put(name, logic(c), &item, std::move(u));
        }
        if (usual && kind == "dflop" && (q || qn) && used(3)) {
            Component c;
            c.type = "DFF";
            return put(name, logic(c), &item, { use(7), use(6), use(1), use(3), use(4), use(5) });
        }
        static const char* const kPins[] = { "in1", "in2", "in3", "in4", "in5", "qn", "q", "com" };
        const char* const common = com == "0" ? "0" : "com";
        std::string pins, line = "A1", id;
        std::vector<Placed::Use> u;
        for (size_t k = 1; k <= 8; ++k) {
            const bool mine = k == 8 ? com != "0" : used(k);
            line += std::string(" ") + (mine ? kPins[k - 1] : common);
            if (!mine) continue;
            pins += std::string(" ") + kPins[k - 1];
            u.push_back(drawn(k));
        }
        for (char c : lower(written + "_" + item.ref)) id += std::isalnum(static_cast<unsigned char>(c)) ? c : '_';
        const Library one = readLibrary(".subckt " + id + pins + "\n" + line + " " + spiceJoin(t, 9) + "\n.ends\n");
        if (one.subckts.empty()) return left(item, "LTspice's device " + written + " is not one that Melange knows");
        put(name, m_.instance(one.subckts[0]), &item, std::move(u));
    }

    /// No net is ground: the minus of the first source is.
    void ground() {
        for (const kicad::Net& n : r_.d.nets)
            if (n.ground) return;
        for (const Placed& p : m_.out.placed)
            if (p.comp.type == "V" && p.pins[1].net >= 0) {
                r_.d.nets[static_cast<size_t>(p.pins[1].net)].ground = true;
                r_.notes.push_back("The drawing names no ground; the minus of " + p.comp.id + " is ground now");
                return;
            }
    }

    /// The limits of the ideal op-amps, from the sources on their supply pins.
    void rails() {
        const auto grounded = [&](int net) { return net >= 0 && r_.d.nets[static_cast<size_t>(net)].ground; };
        for (Placed& a : m_.out.placed) {
            const auto it = amps_.find(a.comp.id);
            if (it == amps_.end()) continue;
            for (const kicad::Pin& pin : it->second->symbol.pins) {
                const std::string n = lower(pin.name);
                const char* key = n == "v+" || n == "vcc" || n == "vdd" ? "vmax" : n == "v-" || n == "vee" || n == "vss" ? "vmin" : nullptr;
                if (key == nullptr) continue;
                if (grounded(pin.net)) a.comp.set(key, 0);
                for (const Placed& v : m_.out.placed) {
                    if (v.comp.type != "V" || v.comp.get("wave") != 0) continue;
                    if (v.pins[0].net == pin.net && grounded(v.pins[1].net)) a.comp.set(key, v.comp.get("offset"));
                    if (v.pins[1].net == pin.net && grounded(v.pins[0].net)) a.comp.set(key, -v.comp.get("offset"));
                }
            }
            if (!(a.comp.get("vmin") < a.comp.get("vmax"))) a.comp.params.clear();
        }
    }

    void say() {
        kicad::Parts& out = m_.out;
        out.notes.insert(out.notes.begin(), r_.notes.begin(), r_.notes.end());
        const auto add = [&](const std::string& head, const std::vector<std::string>& all) {
            if (!all.empty()) out.notes.push_back(head + kicad::listed(all, 30));
        };
        std::vector<std::string> lib = m_.alike;
        for (const auto& [name, m] : r_.bound_) lib.push_back(m.name);
        add("Taken from Melange's library: ", lib);
        add("No model is known for these; a generic part stands for each: ", { r_.generic_.begin(), r_.generic_.end() });
        add("An ideal op-amp stands for these: ", m_.ideal);
        add("Not taken over: ", { r_.ignored_.begin(), r_.ignored_.end() });
        out.left = r_.left_;
    }
};

kicad::Parts Reader::parts(std::vector<Analysis>& analyses) { return Placer(*this).make(analyses); }

}  // namespace ohm::deck
