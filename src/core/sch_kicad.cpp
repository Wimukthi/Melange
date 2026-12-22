// src/core/sch_kicad.cpp - draws a KiCad design as a Melange schematic and checks it, see sch_kicad.h.
#include "sch_kicad.h"

#include <algorithm>
#include <cctype>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <set>

namespace ohm {

namespace {

using namespace kicad;

/// KiCad's coordinates on Melange's grid: a step of 1.27 mm (half of it for a crowded drawing), and different
/// coordinates stay different and in order, so that nothing joins that did not.
class Axis {
public:
    void add(long long v) { seen_.insert(v); }
    void make(double unit) {
        int last = INT_MIN / 2;
        for (const long long v : seen_) {
            const int want = static_cast<int>(std::lround(static_cast<double>(v) / unit));
            last = std::max(want, last + 1);
            at_[v] = last;
        }
    }
    /// The share of coordinates that the step would throw together.
    double crowded(double unit) const {
        int same = 0;
        long long last = LLONG_MIN;
        for (const long long v : seen_) {
            const long long n = std::llround(static_cast<double>(v) / unit);
            same += n == last;
            last = n;
        }
        return seen_.empty() ? 0.0 : static_cast<double>(same) / static_cast<double>(seen_.size());
    }
    int operator()(long long v) const { return at_.at(v); }
    int last() const { return at_.empty() ? 0 : at_.rbegin()->second; }
    int first() const { return at_.empty() ? 0 : at_.begin()->second; }

private:
    std::set<long long> seen_;
    std::map<long long, int> at_;
};

struct Maps {
    Axis x, y;
    int dy = 0;
    Pt operator()(const At& a) const { return { x(a.x), y(a.y) + dy }; }
};

int sgn(int v) { return (v > 0) - (v < 0); }

class Drawing {
public:
    Drawing(const Design& design, const Parts& parts, std::vector<std::string> names, std::vector<Maps> maps)
        : d_(design), p_(parts), names_(std::move(names)), maps_(std::move(maps)) {
        for (const Placed& pl : p_.placed) {
            Part q;
            q.comp = pl.comp;
            dress(q, p_.subckts);
            std::vector<Pt> want(pl.pins.size());
            std::vector<char> known(pl.pins.size(), 0);
            const Maps& m = maps_[static_cast<size_t>(pl.scope)];
            for (size_t k = 0; k < pl.pins.size(); ++k)
                if (pl.pins[k].drawn) want[k] = m(pl.pins[k].at), known[k] = 1;
            fit(q, want, known, m(pl.at));
            parts_.push_back(std::move(q));
        }
        spread();
    }

    /// The drawing, the nets in `tagged` with labels at their pins instead of wires.
    Schematic make(const std::set<int>& tagged) const {
        Schematic s;
        s.subckts = p_.subckts;
        std::set<std::pair<Pt, std::string>> marks;   // no label twice at one place
        int count = 0;
        const auto mark = [&](int net, Pt at, int rot, bool ground) {
            const std::string name = ground ? "0" : names_[static_cast<size_t>(net)];
            if (!marks.insert({ at, name }).second) return;
            Part q;
            q.type = ground ? Part::Type::Ground : Part::Type::Label;
            q.comp.id = (ground ? "GND" : "LBL") + std::to_string(++count);
            if (!ground) q.comp.expr = name;
            q.pos = at;
            q.rot = ground ? (rot + 3) & 3 : rot;   // a ground at rot 0 points down, a label right
            s.parts.push_back(std::move(q));
        };
        std::vector<int> uses(d_.nets.size(), 0);
        for (const Placed& pl : p_.placed)
            for (const Placed::Use& u : pl.pins)
                if (u.net >= 0) ++uses[static_cast<size_t>(u.net)];
        for (size_t n = 0; n < p_.placed.size(); ++n) {
            const Part& q = parts_[n];
            const Placed& pl = p_.placed[n];
            s.parts.push_back(q);
            const std::vector<Pt> pins = pinPositions(q);
            for (size_t k = 0; k < pins.size(); ++k) {
                const Placed::Use& u = pl.pins[k];
                if (u.net < 0) continue;
                const int way = outward(q, k, { pins[k].x - q.pos.x, pins[k].y - q.pos.y });
                const Net& net = d_.nets[static_cast<size_t>(u.net)];
                if (tagged.count(u.net) != 0 || !u.drawn) {
                    if (uses[static_cast<size_t>(u.net)] > 1 || net.ground || (!net.names.empty())) mark(u.net, pins[k], way, net.ground);
                } else {
                    lead(s, maps_[static_cast<size_t>(pl.scope)](u.at), pins[k], way);
                }
            }
        }
        for (const Segment& w : d_.wires) {
            if (tagged.count(w.net) != 0) continue;
            const Maps& m = maps_[static_cast<size_t>(w.scope)];
            line(s, m(w.a), m(w.b));
        }
        for (const Tag& t : d_.tags)
            if (tagged.count(t.net) == 0) mark(t.net, maps_[static_cast<size_t>(t.scope)](t.at), t.rot, d_.nets[static_cast<size_t>(t.net)].ground);
        for (const Symbol& y : d_.symbols) {
            if (!y.power || y.pins.empty() || y.lib.find("PWR_FLAG") != std::string::npos) continue;
            const int net = y.pins[0].net;
            if (tagged.count(net) != 0) continue;
            const bool ground = d_.nets[static_cast<size_t>(net)].ground;
            const bool below = y.value.find("GND") != std::string::npos || y.value == "0" || y.value.rfind('-', 0) == 0 || y.value.find("VSS") != std::string::npos || y.value.find("VEE") != std::string::npos;
            mark(net, maps_[static_cast<size_t>(y.scope)](y.pins[0].at), (y.down + 1 + (below ? 0 : 2)) & 3, ground);
        }
        ownIds(s);
        return s;
    }

    const std::vector<Part>& parts() const { return parts_; }

private:
    static void line(Schematic& s, Pt a, Pt b) {
        if (a == b) return;
        if (a.x != b.x && a.y != b.y) {   // Melange draws nothing slanted
            s.wires.push_back({ a, { b.x, a.y } });
            s.wires.push_back({ { b.x, a.y }, b });
        } else {
            s.wires.push_back({ a, b });
        }
    }
    /// From KiCad's pin to Melange's, arriving at it from outside.
    static void lead(Schematic& s, Pt from, Pt to, int way) {
        if (from.x == to.x || from.y == to.y) return line(s, from, to);
        Pt corner;
        if (way == 0 || way == 2) {
            const int mid = std::abs(from.x - to.x) >= 2 ? to.x + sgn(from.x - to.x) : from.x;
            line(s, from, { mid, from.y });
            corner = { mid, to.y };
            line(s, { mid, from.y }, corner);
        } else {
            const int mid = std::abs(from.y - to.y) >= 2 ? to.y + sgn(from.y - to.y) : from.y;
            line(s, from, { from.x, mid });
            corner = { to.x, mid };
            line(s, { from.x, mid }, corner);
        }
        line(s, corner, to);
    }
    /// Moves apart the parts whose pins would touch another's of a different net.
    void spread() {
        std::map<Pt, int> pinNet;
        std::set<Pt> places;
        for (size_t n = 0; n < parts_.size(); ++n) {
            Part& q = parts_[n];
            const Placed& pl = p_.placed[n];
            const Pt home = q.pos;
            const auto clear = [&] {
                if (places.count(q.pos) != 0) return false;
                const std::vector<Pt> pins = pinPositions(q);
                for (size_t k = 0; k < pins.size(); ++k) {
                    const auto it = pinNet.find(pins[k]);
                    if (it != pinNet.end() && (it->second < 0 || it->second != pl.pins[k].net)) return false;
                }
                return true;
            };
            for (int ring = 1; !clear() && ring < 40; ++ring) {
                static const Pt way[] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { -1, -1 }, { 1, -1 }, { -1, 1 } };
                bool found = false;
                for (const Pt& w : way) {
                    q.pos = { home.x + w.x * ring, home.y + w.y * ring };
                    if ((found = clear())) break;
                }
                if (found) break;
            }
            places.insert(q.pos);
            const std::vector<Pt> pins = pinPositions(q);
            for (size_t k = 0; k < pins.size(); ++k) pinNet[pins[k]] = pl.pins[k].net;
        }
    }

    const Design& d_;
    const Parts& p_;
    std::vector<std::string> names_;
    std::vector<Maps> maps_;
    std::vector<Part> parts_;
};

}  // namespace

KicadImport importKicad(const std::string& path, const Library& lib) {
    const std::filesystem::path file(std::u8string(path.begin(), path.end()));
    const std::u8string folder = file.parent_path().u8string(), stem = file.stem().u8string();
    Design d = read(path);
    const Parts p = partsOf(d, std::string(folder.begin(), folder.end()), lib);
    return drawDesign(std::move(d), p, std::string(stem.begin(), stem.end()), "KiCad");
}

KicadImport drawDesign(Design d, const Parts& p, const std::string& title, const std::string& from) {
    KicadImport r;
    r.notes = d.notes;
    r.notes.insert(r.notes.end(), p.notes.begin(), p.notes.end());

    bool ground = false;
    for (const Net& n : d.nets) ground = ground || n.ground;
    if (!ground)   // none is named: the minus of the first source
        for (const Placed& pl : p.placed)
            if (pl.comp.type == "V" && pl.pins[1].net >= 0) {
                d.nets[static_cast<size_t>(pl.pins[1].net)].ground = ground = true;
                r.notes.push_back(from + "'s drawing names no ground; the minus of " + pl.comp.id + " is ground now");
                break;
            }
    if (!ground) r.notes.push_back(from + "'s drawing names no ground; place one before simulating");

    // The grid of each sheet, one below the other.
    std::vector<Maps> maps(d.scopes.size());
    const auto note = [&](int scope, const At& a) {
        maps[static_cast<size_t>(scope)].x.add(a.x);
        maps[static_cast<size_t>(scope)].y.add(a.y);
    };
    for (const Segment& w : d.wires) note(w.scope, w.a), note(w.scope, w.b);
    for (const Tag& t : d.tags) note(t.scope, t.at);
    for (const Text& t : d.texts) note(t.scope, t.at);
    for (const Symbol& s : d.symbols) {
        note(s.scope, s.at);
        for (const Pin& pin : s.pins) note(s.scope, pin.at);
    }
    for (const Placed& pl : p.placed) {
        note(pl.scope, pl.at);
        for (const Placed::Use& u : pl.pins)
            if (u.drawn) note(pl.scope, u.at);
    }
    for (const auto& [t, at] : p.leftAt) note(at.first, at.second);
    int down = 0;
    for (Maps& m : maps) {
        const double unit = std::max(m.x.crowded(12700), m.y.crowded(12700)) > 0.12 ? 6350 : 12700;
        m.x.make(unit);
        m.y.make(unit);
        m.dy = down - m.y.first();
        down += m.y.last() - m.y.first() + 14;
    }

    const std::vector<std::string> names = labelNames(d);
    const Drawing drawing(d, p, names, maps);
    std::set<int> tagged;
    std::vector<int> pins(d.nets.size(), 0);
    for (const Placed& pl : p.placed)
        for (const Placed::Use& u : pl.pins)
            if (u.net >= 0) ++pins[static_cast<size_t>(u.net)];
    for (int round = 0; round < 28; ++round) {
        r.schematic = drawing.make(tagged);
        std::set<int> wrong = wrongNets(r.schematic, p, d);
        if (round < 16) {   // of nets that run into each other, the one with the most pins may keep its wires
            std::set<int> fresh;
            for (const int n : wrong)
                if (tagged.count(n) == 0) fresh.insert(n);
            if (fresh.size() > 1) wrong.erase(*std::max_element(fresh.begin(), fresh.end(), [&](int x, int y) { return pins[static_cast<size_t>(x)] < pins[static_cast<size_t>(y)]; }));
        }
        const size_t before = tagged.size();
        tagged.insert(wrong.begin(), wrong.end());
        if (wrong.empty()) break;
        if (tagged.size() == before) {
            std::vector<std::string> bad;
            for (const int n : wrong) bad.push_back(names[static_cast<size_t>(n)]);
            r.notes.push_back("These nets may be wrong, check them: " + listed(bad, 12));
            break;
        }
    }
    Schematic& s = r.schematic;
    if (from == "KiCad") supplies(s, d, p, names, r.notes);
    probes(s, from != "KiCad");
    int count = 0;
    const auto text = [&](int scope, const At& at, std::string t) {
        std::replace(t.begin(), t.end(), '\n', ' ');
        if (t.empty() || t.size() > 200 || count >= 200) return;
        Part q;
        q.type = Part::Type::Note;
        q.comp.id = "NOTE" + std::to_string(++count);
        q.comp.expr = t;
        q.pos = maps[static_cast<size_t>(scope)](at);
        s.parts.push_back(std::move(q));
    };
    for (const Text& t : d.texts) text(t.scope, t.at, t.text);
    for (const auto& [t, at] : p.leftAt) text(at.first, at.second, t);

    ownIds(s);
    timeBase(s, p);
    s.title = title;
    r.parts = static_cast<int>(p.placed.size());
    r.left = static_cast<int>(p.left.size()) + p.plugs;
    if (!p.left.empty()) r.notes.push_back("Left out, Melange has no part for them: " + listed(p.left, 30));
    if (p.placed.empty()) throw CircuitError("there is nothing in it that Melange can simulate" + (p.left.empty() ? std::string() : " (" + listed(p.left, 10) + ")"));
    if (s.parts.size() > 4000 || s.wires.size() > 8000) throw CircuitError("it is too large for Melange");
    return r;
}

}  // namespace ohm
