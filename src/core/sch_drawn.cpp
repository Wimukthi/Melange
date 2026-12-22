// src/core/sch_drawn.cpp - component.h: a component from a drawing.  The parts of a sheet (or of the main drawing) become a
// .subckt, its ports the pins, on the side their tags point to.
#include <algorithm>
#include <cctype>
#include <set>

#include "component.h"
#include "sim_spice.h"
#include "spice.h"

namespace ohm {

namespace {

const std::vector<Part>* partsOf(const Schematic& s, const std::string& sheet) {
    if (sheet.empty()) return &s.parts;
    const Sheet* sh = findSheet(s, sheet);
    return sh == nullptr ? nullptr : &sh->parts;
}

struct Port {
    std::string name, id;
    char side = 'L';
    Pt pos;
};

/// The ports, one of each name: down the left, down the right, then along the top and the bottom.
std::vector<Port> portsOf(const std::vector<Part>& parts) {
    std::vector<Port> out;
    std::set<std::string> seen;
    for (const Part& p : parts) {
        if (!isPort(p) || !seen.insert(p.comp.expr).second) continue;
        const int r = p.rot & 3;   // the way its tag points
        out.push_back({ p.comp.expr, p.comp.id, r == 2 ? 'L' : r == 0 ? 'R' : r == 3 ? 'T' : 'B', p.pos });
    }
    const std::string order = "LRTB";
    std::stable_sort(out.begin(), out.end(), [&](const Port& a, const Port& b) {
        if (a.side != b.side) return order.find(a.side) < order.find(b.side);
        return a.side == 'L' || a.side == 'R' ? a.pos.y < b.pos.y : a.pos.x < b.pos.x;
    });
    return out;
}

/// "IN+" -> "INp": what SPICE can write.
std::string pinName(const std::string& label, std::set<std::string>& taken) {
    std::string s;
    for (const char c : label) s += c == '+' ? 'p' : c == '-' ? 'n' : c;
    s = spiceName(s);
    if (std::isdigit(static_cast<unsigned char>(s[0])) != 0) s = "p" + s;
    const std::string base = s;
    for (int k = 2; !taken.insert(spiceLower(s)).second; ++k) s = base + "_" + std::to_string(k);
    return s;
}

}  // namespace

int drawnPorts(const Schematic& s, const std::string& sheet) {
    const std::vector<Part>* parts = partsOf(s, sheet);
    return parts == nullptr ? 0 : static_cast<int>(portsOf(*parts).size());
}

std::string drawnComponent(const Schematic& s, const std::string& sheet, const std::string& name, std::string& error) {
    error.clear();
    const std::vector<Part>* parts = partsOf(s, sheet);
    const std::string where = sheet.empty() ? "The main drawing" : "The sheet " + sheet;
    if (parts == nullptr) return error = "There is no sheet " + sheet, "";
    std::vector<Port> ports = portsOf(*parts);
    if (ports.empty()) return error = where + " has no ports: put one (key Z) on every wire that is to be a pin", "";
    if (std::none_of(parts->begin(), parts->end(), [](const Part& p) { return p.type == Part::Type::Component; })) return error = where + " has no parts yet", "";
    // That drawing alone.  The netlist wants a ground; a chip with a ground pin has none inside.
    Schematic one = s;
    if (!sheet.empty()) {
        const Sheet sh = *findSheet(s, sheet);
        one.parts = sh.parts;
        one.wires = sh.wires;
    }
    std::erase_if(one.parts, [](const Part& p) { return p.type == Part::Type::Probe || p.type == Part::Type::Note; });
    Part ground;
    ground.type = Part::Type::Ground;
    ground.comp.id = "no ground";
    ground.pos = { -100000, -100000 };
    one.parts.push_back(ground);
    try {
        const Netlist n = buildNetlist(one);
        std::set<std::string> known{ "0" };
        for (const Component& c : n.circuit.components) known.insert(c.nodes.begin(), c.nodes.end());
        std::vector<std::pair<std::string, std::string>> pins;
        std::map<std::string, std::string> whose;   // node -> the port on it
        std::set<std::string> taken{ "0" };
        ChipDrawing d;
        std::map<char, int> slots;
        for (const Port& p : ports) {
            const std::vector<std::string> bus = busNets(p.name);
            for (const std::string& net : bus.empty() ? std::vector<std::string>{ p.name } : bus) {
                std::string node = net;
                if (const auto it = n.pinNodes.find(p.id); bus.empty() && it != n.pinNodes.end() && !it->second.empty()) node = it->second[0];
                if (node == "0") return error = "The port " + net + " is wired to the ground symbol. Take the symbol away: the port itself is the ground pin", "";
                if (const auto [it, fresh] = whose.insert({ node, net }); !fresh) return error = "The ports " + it->second + " and " + net + " are on the same wire: a pin needs one port", "";
                pins.push_back({ node, pinName(net, taken) });
                PinSpot spot;
                spot.side = p.side;
                spot.slot = slots[p.side]++;
                spot.label = net.substr(0, 16);
                d.pins.push_back(spot);
            }
        }
        d.shape = ChipDrawing::Shape::Box;
        return "* Drawn in Melange" + (s.title.empty() ? std::string() : ": " + s.title) + (sheet.empty() ? "" : ", sheet " + sheet) + "\n\n" + writeSpiceSubckt(n.circuit, name, pins, drawingLine(d) + "\n");
    } catch (const std::exception& e) {
        error = e.what();
    }
    return {};
}

}  // namespace ohm
