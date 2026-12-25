// src/app/ai_draw_tidy.cpp - ai_draw.h: the importer's drawing of a small netlist as a person would leave it: only the
// labels that say something, the supplies beside the circuit, a probe beside its label instead of on it.
#include "ai_draw.h"

#include "component_geom.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>
#include <set>

namespace ohm {

namespace {

std::string low(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool on(const Wire& w, Pt p) {
    return p.x >= std::min(w.a.x, w.b.x) && p.x <= std::max(w.a.x, w.b.x) && p.y >= std::min(w.a.y, w.b.y) && p.y <= std::max(w.a.y, w.b.y);
}
bool wired(const Schematic& s, Pt p) {
    return std::any_of(s.wires.begin(), s.wires.end(), [&](const Wire& w) { return on(w, p); });
}

/// Labels that only repeat what a wire shows go; those of the probed nets, of a formula, and of the usual names stay.
void dropLabels(Schematic& s, const std::set<std::string>& wanted) {
    std::map<std::string, int> count;
    std::string read;
    for (const Part& p : s.parts) {
        if (p.type == Part::Type::Label) ++count[low(p.comp.expr)];
        if (p.type == Part::Type::Component && p.comp.type == "B") read += low(p.comp.expr) + " ";
    }
    for (const Analysis& a : s.analyses) read += "(" + low(a.output) + ") (" + low(a.outputRef) + ") ";
    static const std::set<std::string> kUsual{ "in", "out", "vin", "vout", "input", "output" };
    std::erase_if(s.parts, [&](const Part& p) {
        if (p.type != Part::Type::Label) return false;
        const std::string n = low(p.comp.expr);
        return count[n] == 1 && wanted.count(n) == 0 && kUsual.count(n) == 0 && wired(s, p.pos) && read.find("(" + n) == std::string::npos && read.find("," + n) == std::string::npos;
    });
}

/// A source that only labels join to the rest: with them it can stand anywhere.
struct Island {
    std::vector<size_t> parts;
    Box box{ 1e9, 1e9, -1e9, -1e9 };
};

void grow(Box& b, const Box& q) { b = { std::min(b.x0, q.x0), std::min(b.y0, q.y0), std::max(b.x1, q.x1), std::max(b.y1, q.y1) }; }

void placeSupplies(Schematic& s) {
    std::vector<Island> all;
    std::set<size_t> taken;
    for (size_t k = 0; k < s.parts.size(); ++k) {
        const Part& v = s.parts[k];
        if (v.type != Part::Type::Component || v.comp.type != "V") continue;
        Island one;
        one.parts.push_back(k);
        bool alone = true;
        for (const Pt& pin : pinPositions(v)) {
            alone = alone && !wired(s, pin);
            for (size_t n = 0; n < s.parts.size(); ++n) {
                const Part& q = s.parts[n];
                if (n == k) continue;
                const std::vector<Pt> pins = pinPositions(q);
                if (std::find(pins.begin(), pins.end(), pin) == pins.end()) continue;
                if (q.type == Part::Type::Component) alone = false;
                else one.parts.push_back(n);
            }
        }
        if (!alone) continue;
        for (const size_t n : one.parts) grow(one.box, partBox(s.parts[n])), taken.insert(n);
        all.push_back(std::move(one));
    }
    Box rest{ 1e9, 1e9, -1e9, -1e9 };
    for (size_t k = 0; k < s.parts.size(); ++k)
        if (taken.count(k) == 0) grow(rest, partBox(s.parts[k]));
    for (const Wire& w : s.wires) grow(rest, { static_cast<double>(std::min(w.a.x, w.b.x)), static_cast<double>(std::min(w.a.y, w.b.y)), static_cast<double>(std::max(w.a.x, w.b.x)), static_cast<double>(std::max(w.a.y, w.b.y)) });
    if (all.empty() || rest.x1 < rest.x0) return;
    double high = 0;
    for (const Island& i : all) high += i.box.y1 - i.box.y0 + 2;
    const bool beside = (rest.x1 - rest.x0) < 2.0 * std::max(rest.y1 - rest.y0, high) && high <= std::max(rest.y1 - rest.y0, 14.0) + 2;
    double x = beside ? rest.x0 - 9 : rest.x0, y = beside ? rest.y0 : rest.y1 + 3;
    for (const Island& i : all) {
        const int dx = static_cast<int>(std::floor(x - (beside ? i.box.x1 : i.box.x0))), dy = static_cast<int>(std::ceil(y - i.box.y0));
        for (const size_t n : i.parts) s.parts[n].pos = { s.parts[n].pos.x + dx, s.parts[n].pos.y + dy };
        if (beside) y += i.box.y1 - i.box.y0 + 2;
        else x += i.box.x1 - i.box.x0 + 8;   // room for its name and value
    }
}

/// The probe on the net of a label: a little along its wire, where neither a pin nor the label is.
Pt besideLabel(const Schematic& s, Pt label) {
    std::set<std::pair<int, int>> busy;
    for (const Part& p : s.parts)
        for (const Pt& q : pinPositions(p)) busy.insert({ q.x, q.y });
    for (const int far : { 3, 2, 4 })   // its flag points to the right: more room is needed on the left
        for (const Pt& way : { Pt{ -far, 0 }, Pt{ far - 1, 0 }, Pt{ 0, -far }, Pt{ 0, far } }) {
            const Pt p{ label.x + way.x, label.y + way.y };
            const bool same = std::any_of(s.wires.begin(), s.wires.end(), [&](const Wire& w) { return on(w, label) && on(w, p); });
            if (same && busy.count({ p.x, p.y }) == 0 && (way.x == 0 || std::abs(way.x) > 1)) return p;
        }
    for (const Wire& w : s.wires) {   // round the next corner
        if (!on(w, label)) continue;
        for (const Pt& corner : { w.a, w.b })
            for (const Wire& v : s.wires) {
                if (on(v, label) || !(v.a == corner || v.b == corner)) continue;
                const Pt end = v.a == corner ? v.b : v.a;
                const int dx = std::clamp(end.x - corner.x, -2, 2), dy = std::clamp(end.y - corner.y, -2, 2);
                const Pt p{ corner.x + dx, corner.y + dy };
                if (std::abs(dx) + std::abs(dy) == 2 && busy.count({ p.x, p.y }) == 0) return p;
            }
    }
    return label;
}

}  // namespace

void tidyDrawing(Schematic& s, const std::vector<DrawProbe>& probes) {
    std::set<std::string> wanted;
    for (const DrawProbe& p : probes)
        if (!p.current) wanted.insert(p.node);
    dropLabels(s, wanted);
    placeSupplies(s);
    const Schematic before = s;
    for (Part& p : s.parts) {
        if (p.type != Part::Type::Probe || !p.comp.model.empty()) continue;
        for (const Part& l : before.parts)
            if (l.type == Part::Type::Label && l.pos == p.pos && l.rot % 2 == 1) {
                p.pos = besideLabel(before, l.pos);
                break;
            }
    }
}

/// "XU1" is only SPICE's way to call the chip U1.
void plainNames(Schematic& s, std::string& about) {
    std::set<std::string> ids;
    for (const Part& p : s.parts) {
        ids.insert(low(p.comp.id));
        if (p.comp.type == "B" && low(p.comp.expr).find("i(") != std::string::npos) return;
    }
    for (Part& p : s.parts) {
        const std::string was = p.comp.id;
        if (p.type != Part::Type::Component || p.comp.type != "X" || was.size() < 3 || std::isalpha(static_cast<unsigned char>(was[1])) == 0) continue;
        const std::string now = was.substr(1);
        if (!ids.insert(low(now)).second) continue;
        p.comp.id = now;
        for (Part& q : s.parts)
            if (q.type == Part::Type::Probe && q.comp.model == was) q.comp.model = now;
        for (size_t at = 0; (at = about.find(was, at)) != std::string::npos; at += now.size()) about.replace(at, was.size(), now);
    }
}

}  // namespace ohm
