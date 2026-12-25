// src/app/ai_fix_apply.cpp - ai_fix_repair.h: what each line of a repair does to the drawing, and fixApply of
// ai_fix_lines.h, which does them all.
#include "ai_fix_repair.h"

#include <algorithm>

#include "editor_internal.h"

namespace ohm {

namespace fix {

namespace {

void about(FixLine& l, const Ref& r) {
    if (r.isPin) l.parts.push_back(r.desk->prefix + r.pin.first);
    else if (!r.desk->nets[r.net].ground)
        for (const FixPin& p : r.desk->nets[r.net].pins)
            if (partOf(*r.desk, p.first) != nullptr && l.parts.size() < 3) l.parts.push_back(r.desk->prefix + p.first);
}

void sameSheet(const Ref& a, const Ref& b) {
    if (a.desk != b.desk) throw Refuse{ "its two ends are on different sheets" };
}

/// A net without pins is only a name on labels.
void nameNet(const Desk& d, Net& n) {
    if (!n.label.empty() || n.ground) return;
    Schematic t;
    t.parts = *d.parts;
    n.label = ed::freeNetName(t);
}

FixPaper::End endOf(Desk& d, size_t net) {
    if (d.nets[net].pins.empty()) nameNet(d, d.nets[net]);
    return { d.nets[net].pins, d.nets[net].label, d.nets[net].ground };
}

}  // namespace

void Repair::line(FixLine& l) {
    switch (l.kind) {
        case FixLine::Kind::Ground: return ground(l);
        case FixLine::Kind::Connect: return connect(l);
        case FixLine::Kind::Disconnect: return disconnect(l);
        case FixLine::Kind::Add: return add(l);
        case FixLine::Kind::Insert: return insert(l);
        case FixLine::Kind::Remove: return remove(l);
        case FixLine::Kind::Swap: return swap(l);
        case FixLine::Kind::Probe: return probe(l);
        case FixLine::Kind::Set: return;
    }
}

void Repair::ground(FixLine& l) {
    const Ref r = ref(l.a);
    if (r.net == 0) throw Refuse{ says(r) + " is connected to ground already" };
    l.says = says(r) + " is connected to ground";
    about(l, r);
    merge(*r.desk, 0, r.net);
}

void Repair::connect(FixLine& l) {
    Ref a = ref(l.a), b = ref(l.b);
    if (!a.isPin && a.net == 0 && a.desk != b.desk) a.desk = b.desk;   // ground is one everywhere
    sameSheet(a, b);
    if (a.net == b.net) throw Refuse{ says(a) + " and " + says(b) + " are connected already" };
    l.says = says(a) + " is connected to " + says(b);
    about(l, a);
    about(l, b);
    if (b.net == 0) merge(*a.desk, 0, a.net);
    else merge(*a.desk, a.net, b.net);
}

void Repair::merge(Desk& d, size_t into, size_t from) {
    FixPaper paper(*d.parts, *d.wires);
    Net& a = d.nets[into];
    Net& b = d.nets[from];
    if (a.ground) {
        if (!b.pins.empty()) paper.ground(b.pins);
    } else if (!a.pins.empty() && !b.pins.empty()) {
        paper.join(a.pins, b.pins, !a.label.empty() ? a.label : b.label);
    } else if (!a.pins.empty() || !b.pins.empty()) {   // one of them is only a name: the other one's pins get it
        nameNet(d, a.pins.empty() ? a : b);
        const std::string& name = a.pins.empty() ? a.label : b.label;
        const FixPins& pins = a.pins.empty() ? b.pins : a.pins;
        if (paper.label(pins) != name) paper.tag(pins, name);
    }
    a.pins.insert(b.pins.begin(), b.pins.end());
    if (a.label.empty()) a.label = b.label;
    b.pins.clear();
    b.same = static_cast<int>(into);
}

void Repair::takeOff(const Ref& r) {
    Desk& d = *r.desk;
    Net& n = d.nets[r.net];
    FixPins rest = n.pins;
    rest.erase(r.pin);
    FixPaper paper(*d.parts, *d.wires);
    if (!paper.cut(r.pin, rest, n.label)) throw Refuse{ says(r) + " touches another part directly: move it away by hand first" };
    Net own;
    own.pins.insert(r.pin);
    n.pins.clear();
    for (const FixPin& p : rest)   // a probe may have stayed on the pin
        (partOf(d, p.first) == nullptr && paper.groups({ p, r.pin }).size() == 1 ? own : n).pins.insert(p);
    d.nets.push_back(std::move(own));
}

void Repair::disconnect(FixLine& l) {
    const Ref r = ref(l.a, true);
    if (r.desk->nets[r.net].pins.size() < 2 && !r.desk->nets[r.net].ground) throw Refuse{ says(r) + " is connected to nothing" };
    l.says = says(r) + " is taken off its wire";
    about(l, r);
    takeOff(r);
}

/// The new part of an ADD or INSERT, without a place.
Part Repair::made(FixLine& l, const Desk& d) {
    std::string type = lower(l.type);
    type = type == "r" || type == "resistor" ? "R" : type == "c" || type == "capacitor" ? "C" : type == "l" || type == "inductor" ? "L" : type == "d" || type == "diode" ? "D" : type == "v" ? "V" : type == "i" ? "I" : "";
    if (type.empty()) throw Refuse{ "Melange adds only R, C, L, D, V and I for an AI, not \"" + l.type + "\"" };
    if (type != "D" && l.value.empty()) throw Refuse{ "it does not say which value the new part has" };
    Editor e;
    e.setLibrary(lib_);
    Schematic empty;
    empty.real = s_.real;
    e.load(empty);
    const int k = e.place(Part::Type::Component, type, { 0, 0 }, 0);
    std::string error;
    if (type == "V" || type == "I") (void)e.setField(k, "wave", "0", error);
    if (!l.value.empty()) {
        const std::string key = type == "D" ? "model" : type == "V" || type == "I" ? "offset" : "value";
        const bool set = e.setField(k, key, l.value, error) || (l.value.find(' ') != std::string::npos && e.setField(k, key, l.value.substr(0, l.value.find(' ')), error));
        if (!set && type != "D") throw Refuse{ "\"" + l.value + "\" is not a value" + (error.empty() ? "" : ": " + error) };
        if (!set) l.value.clear();   // a diode Melange does not have: a plain one
        for (const Field& q : e.fields(k))
            if (set && q.key == key && type != "D") l.value = spaced(q.text + (q.unit == "Ohm" ? "\xCE\xA9" : q.unit));
    }
    Part p = e.doc().parts[static_cast<size_t>(k)];
    const bool taken = l.name.empty() || std::any_of(d.parts->begin(), d.parts->end(), [&](const Part& q) { return lower(q.comp.id) == lower(l.name); });
    Schematic t;
    t.parts = *d.parts;
    p.comp.id = taken ? ed::nextFreeId(t, Part::Type::Component, type) : l.name;
    const std::string what = type == "R" ? "resistor" : type == "C" ? "capacitor" : type == "L" ? "inductor" : type == "D" ? "diode" : type == "V" ? "voltage source" : "current source";
    l.says = "New " + what + " " + d.prefix + p.comp.id + (l.value.empty() ? "" : " of " + l.value);
    return p;
}

void Repair::add(FixLine& l) {
    Ref a = ref(l.a), b = ref(l.b);
    if (!a.isPin && a.net == 0) a.desk = b.desk;
    sameSheet(a, b);
    if (a.net == b.net) throw Refuse{ "both ends of the new part would be on the same net" };
    Desk& d = *a.desk;
    const Part p = made(l, d);
    l.says += " between " + says(a) + " and " + says(b);
    about(l, a);
    about(l, b);
    FixPaper paper(*d.parts, *d.wires);
    paper.place(p, endOf(d, a.net), endOf(d, b.net));
    d.nets[a.net].pins.insert({ p.comp.id, 0 });
    d.nets[b.net].pins.insert({ p.comp.id, 1 });
    if (d.prefix.empty()) fresh.push_back(p.comp.id);
}

void Repair::insert(FixLine& l) {
    const Ref r = ref(l.a, true);
    Desk& d = *r.desk;
    const Part p = made(l, d);
    if (p.comp.type != "R" && p.comp.type != "C" && p.comp.type != "L") throw Refuse{ "Melange puts only R, C and L into a wire: a diode needs ADD, which says its direction" };
    if (d.nets[r.net].pins.size() < 2 && !d.nets[r.net].ground) throw Refuse{ says(r) + " is connected to nothing" };
    l.says += " in the wire at " + says(r);
    about(l, r);
    FixPaper paper(*d.parts, *d.wires);
    Net between;
    between.pins = { r.pin, { p.comp.id, 0 } };
    if (paper.intoWire(p, r.pin)) {
        d.nets[r.net].pins.erase(r.pin);
        d.nets[r.net].pins.insert({ p.comp.id, 1 });
        d.nets.push_back(std::move(between));
    } else {
        takeOff(r);
        const size_t own = d.nets.size() - 1;
        FixPaper after(*d.parts, *d.wires);
        after.place(p, endOf(d, own), endOf(d, r.net));
        d.nets[own].pins.insert({ p.comp.id, 0 });
        d.nets[r.net].pins.insert({ p.comp.id, 1 });
    }
    if (d.prefix.empty()) fresh.push_back(p.comp.id);
}

void Repair::remove(FixLine& l) {
    const auto [at, p] = part(l.a);
    Desk& d = *at;
    const std::string id = p->comp.id;
    l.says = d.prefix + id + " is removed";
    l.parts.push_back(d.prefix + id);
    FixPaper paper(*d.parts, *d.wires);
    paper.remove(id);
    for (Net& n : d.nets) std::erase_if(n.pins, [&](const FixPin& q) { return paper.find(q.first) < 0; });   // also probes of its current
}

void Repair::swap(FixLine& l) {
    Ref a, b;
    if (l.b.empty()) {
        const auto [at, p] = part(l.a);
        Desk& d = *at;
        if (pinPositions(*p).size() != 2) throw Refuse{ p->comp.id + " has more than two pins: it does not say which two change places" };
        a = { &d, netOf(d, { p->comp.id, 0 }), { p->comp.id, 0 }, true };
        b = { &d, netOf(d, { p->comp.id, 1 }), { p->comp.id, 1 }, true };
        l.says = d.prefix + p->comp.id + " is turned around";
    } else {
        a = ref(l.a, true);
        b = ref(l.b, true);
        l.says = says(a) + " and " + says(b) + " change places";
    }
    sameSheet(a, b);
    if (a.net == b.net) throw Refuse{ "both are on the same net" };
    about(l, a);
    if (a.pin.first != b.pin.first) about(l, b);
    Desk& d = *a.desk;
    bool done = false;
    if (a.pin.first == b.pin.first) done = FixPaper(*d.parts, *d.wires).swapInPlace(a.pin.first, a.pin.second, b.pin.second);
    if (done) {
        d.nets[a.net].pins.erase(a.pin);
        d.nets[b.net].pins.erase(b.pin);
        d.nets[a.net].pins.insert(b.pin);
        d.nets[b.net].pins.insert(a.pin);
        return;
    }
    takeOff(a);
    const size_t ownA = d.nets.size() - 1;
    takeOff(b);
    const size_t ownB = d.nets.size() - 1;
    merge(d, a.net, ownB);
    merge(d, b.net, ownA);
}

void Repair::probe(FixLine& l) {
    const Ref r = ref(l.a);
    if (r.desk->nets[r.net].pins.empty()) throw Refuse{ "there is nothing to put the probe on" };
    const std::string id = FixPaper(*r.desk->parts, *r.desk->wires).probe(r.desk->nets[r.net].pins);
    l.says = "New probe " + r.desk->prefix + id + " at " + says(r);
    about(l, r);
    if (r.desk->prefix.empty()) fresh.push_back(id);
}

}  // namespace fix

FixApplied fixApply(const Schematic& whole, const Library& library, const FixNames& names, std::vector<FixLine> lines) {
    FixApplied out;
    Editor e;
    e.setLibrary(library);
    e.load(whole);
    for (FixLine& l : lines) {   // the values first: they need no place
        if (l.kind != FixLine::Kind::Set || !l.error.empty()) continue;
        std::vector<AiChange> c = aiChanges(l.text);
        if (c.size() != 1) {
            l.error = "it does not say which value of which part to set";
            continue;
        }
        c[0].value = fixWords(c[0].value, names.toNode);
        Schematic next = aiChanged(e, c);
        l.error = c[0].error;
        if (l.error.empty() && c[0].value == c[0].was) l.error = c[0].part + " has this value already";
        if (!l.error.empty()) continue;
        l.says = c[0].part + " " + c[0].label + ": " + c[0].was + " \xE2\x86\x92 " + c[0].value;
        l.parts.push_back(c[0].part);
        out.any = true;
        e.load(std::move(next));
    }
    fix::Repair r(e.whole(), library, names);
    for (FixLine& l : lines) {
        if (l.kind == FixLine::Kind::Set || !l.error.empty()) continue;
        try {
            r.line(l);
            out.any = true;
        } catch (const fix::Refuse& w) {
            l.error = w.why;
            l.says.clear();
        } catch (const std::exception& w) {
            l.error = w.what();
            l.says.clear();
        }
    }
    e.load(std::move(r.schematic()));   // with the real kinds the new parts need
    out.after = e.whole();
    out.lines = std::move(lines);
    out.fresh = std::move(r.fresh);
    return out;
}

}  // namespace ohm
