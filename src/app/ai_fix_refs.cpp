// src/app/ai_fix_refs.cpp - ai_fix_repair.h: what the names of pins, nets and parts in a repair's line stand for.
#include "ai_fix_repair.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

#include "label_place.h"

namespace ohm::fix {

namespace {

/// A pin's name for comparing: "in+" and "inp" are the same.
std::string pinKey(const std::string& s) {
    std::string out;
    for (const char c : lower(s)) out += c == '+' ? 'p' : c == '-' ? 'n' : c;
    return out;
}

/// The pin of a part by what an AI may call it, -1 for none.
int pinNamed(const Part& p, const std::string& name) {
    if (p.type != Part::Type::Component) return -1;
    const TypeInfo* t = findType(p.comp.type);
    if (t == nullptr) return -1;
    const std::vector<std::string>& names = p.comp.type == "X" ? p.comp.nodes : t->pins;
    const std::string want = pinKey(name);
    if (want.empty()) return -1;
    for (size_t k = 0; k < names.size(); ++k)
        if (lower(names[k]) == lower(name)) return static_cast<int>(k);
    if (names.size() == 2) {
        if (want == "p" || want == "1" || want == "anode" || (want == "a" && p.comp.type == "D")) return 0;
        if (want == "n" || want == "2" || want == "cathode" || want == "k") return 1;
    }
    int found = -1, count = 0;
    for (size_t k = 0; k < names.size(); ++k) {
        const std::string key = pinKey(names[k]);
        if (key == want) return static_cast<int>(k);
        if (key.rfind(want, 0) == 0) found = static_cast<int>(k), ++count;
    }
    return count == 1 ? found : -1;
}

std::vector<std::string> split(const std::string& s) {
    std::vector<std::string> out(1);
    for (const char c : s)
        if (c == '.' && !out.back().empty()) out.emplace_back();
        else out.back() += c;
    return out;
}

void readNets(Desk& d) {
    FixPaper paper(*d.parts, *d.wires);
    FixPins all;
    for (const Part& p : *d.parts)
        if (p.type == Part::Type::Component || p.type == Part::Type::Probe)
            for (size_t k = 0; k < pinPositions(p).size(); ++k)
                if (!paper.onBus({ p.comp.id, static_cast<int>(k) })) all.insert({ p.comp.id, static_cast<int>(k) });
    d.nets.push_back({});
    d.nets[0].ground = true;
    for (FixPins& g : paper.groups(all)) {
        if (paper.grounded(g)) {
            d.nets[0].pins = std::move(g);
            continue;
        }
        Net n;
        n.label = paper.label(g);
        n.pins = std::move(g);
        d.nets.push_back(std::move(n));
    }
}

std::string told(const FixNames& names, const std::string& name) {
    const auto it = names.toPerson.find(name);
    return it == names.toPerson.end() ? name : it->second;
}

std::string pinSays(const Desk& d, const FixPin& pin) {
    const Part* p = partOf(d, pin.first);
    const std::string t = p == nullptr ? "" : pinTitle(*p, static_cast<size_t>(pin.second));
    return d.prefix + pin.first + (t.empty() ? "" : " " + t);
}

}  // namespace

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

size_t follow(const Desk& d, size_t net) {
    while (d.nets[net].same >= 0) net = static_cast<size_t>(d.nets[net].same);
    return net;
}

size_t netOf(const Desk& d, const FixPin& pin) {
    for (size_t k = 0; k < d.nets.size(); ++k)
        if (d.nets[k].pins.count(pin) != 0) return k;
    throw Refuse{ pin.first + " has its pin on a bus, which Melange does not change by itself" };
}

const Part* partOf(const Desk& d, const std::string& id) {
    for (const Part& p : *d.parts)
        if (p.type == Part::Type::Component && lower(p.comp.id) == lower(id)) return &p;
    return nullptr;
}

std::string says(const Ref& r) {
    const Net& n = r.desk->nets[r.net];
    if (r.isPin) return pinSays(*r.desk, r.pin);
    if (n.ground) return "ground";
    if (!n.label.empty()) return n.label;
    std::string out;
    int count = 0;
    for (const FixPin& p : n.pins)
        if (partOf(*r.desk, p.first) != nullptr && ++count <= 2) out += (out.empty() ? "" : " and ") + pinSays(*r.desk, p);
    return out.empty() ? "a net" : out;
}

Repair::Repair(const Schematic& whole, const Library& lib, const FixNames& names) : s_(whole), lib_(lib), names_(names) {
    refreshBlocks(s_);
    for (const auto& [name, node] : names_.toNode) {   // which net each name told to the AI is, before anything changes
        std::vector<std::string> way = split(node);
        const int pin = std::atoi(way.back().c_str());
        Desk& d = desk(way);
        if (way.size() != 2) continue;
        for (size_t k = 0; k < d.nets.size(); ++k)
            if (d.nets[k].pins.count({ way[0], pin }) != 0) first_[node] = { &d, k };
    }
}

Desk& Repair::desk(std::vector<std::string>& way) {
    std::string prefix;
    std::vector<Part>* parts = &s_.parts;
    std::vector<Wire>* wires = &s_.wires;
    while (way.size() > 1) {
        const auto it = std::find_if(parts->begin(), parts->end(), [&](const Part& p) { return isBlock(p) && lower(p.comp.id) == lower(way[0]); });
        if (it == parts->end()) break;
        if (way.size() == 2 && pinNamed(*it, way[1]) >= 0) break;   // a pin of the block itself
        const auto to = std::find_if(s_.sheets.begin(), s_.sheets.end(), [&](const Sheet& q) { return q.name == it->comp.subckt; });
        if (to == s_.sheets.end()) break;
        prefix += it->comp.id + ".";
        parts = &to->parts;
        wires = &to->wires;
        way.erase(way.begin());
    }
    for (const auto& d : desks_)
        if (d->parts == parts) return *d;
    auto d = std::make_unique<Desk>();
    d->prefix = prefix;
    d->parts = parts;
    d->wires = wires;
    readNets(*d);
    desks_.push_back(std::move(d));
    return *desks_.back();
}

Ref Repair::ref(const std::string& written, bool pinOnly) {
    std::string text = written;
    const std::string l = lower(text);
    if (l == "0" || l == "ground" || l == "gnd") {
        std::vector<std::string> none{ text };
        Desk& d = last_ != nullptr ? *last_ : desk(none);
        if (l == "0" || std::none_of(d.nets.begin(), d.nets.end(), [&](const Net& n) { return n.label == text; })) {
            if (pinOnly) throw Refuse{ "it must name a part's pin, not ground" };
            return { &d, 0, {}, false };
        }
    }
    if (const auto it = names_.toNode.find(text); it != names_.toNode.end()) {   // "N3" -> "X1.R1.0", the net at that pin
        if (pinOnly) throw Refuse{ "it must name a part's pin, not the net " + told(names_, text) };
        const auto was = first_.find(it->second);   // though that part may be gone or on another net by now
        if (was == first_.end()) throw Refuse{ "there is no net " + text };
        last_ = was->second.first;
        return { last_, follow(*last_, was->second.second), {}, false };
    }
    std::vector<std::string> way = split(text);
    Desk& d = desk(way);
    last_ = &d;
    if (way.size() >= 2) {
        const Part* p = partOf(d, way[0]);
        if (p == nullptr) throw Refuse{ "there is no part " + written.substr(0, written.rfind('.')) };
        const int k = pinNamed(*p, way[1]);
        if (k < 0) throw Refuse{ p->comp.id + " has no pin \"" + way[1] + "\"" };
        const FixPin pin{ p->comp.id, k };
        return { &d, netOf(d, pin), pin, true };
    }
    if (pinOnly) throw Refuse{ "it must name a part's pin, such as R1.a" };
    for (size_t k = 0; k < d.nets.size(); ++k)
        if (!d.nets[k].label.empty() && d.nets[k].label == way[0]) return { &d, follow(d, k), {}, false };
    for (size_t k = 0; k < d.nets.size(); ++k)
        if (!d.nets[k].label.empty() && lower(d.nets[k].label) == lower(way[0])) return { &d, follow(d, k), {}, false };
    if (way[0].rfind("NEW", 0) == 0 && checkLabelName(way[0]).empty()) {   // a net between new parts
        Net n;
        n.label = way[0];
        d.nets.push_back(std::move(n));
        return { &d, d.nets.size() - 1, {}, false };
    }
    if (partOf(d, way[0]) != nullptr) throw Refuse{ "it does not say which pin of " + way[0] };
    throw Refuse{ "there is no net or pin " + written };
}

std::pair<Desk*, const Part*> Repair::part(const std::string& written) {
    std::vector<std::string> way = split(written);
    Desk& d = desk(way);
    last_ = &d;
    const Part* p = way.size() == 1 ? partOf(d, way[0]) : nullptr;
    if (p == nullptr) throw Refuse{ "there is no part " + written };
    return { &d, p };
}

}  // namespace ohm::fix
