// src/app/ai_fix_place.cpp - FixPaper of ai_fix_paper.h: tidy places in a drawing for a wire, a symbol with one pin and
// a new part with two.
#include "ai_fix_paper.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>

#include "editor.h"
#include "editor_internal.h"

namespace ohm {

namespace {

constexpr Pt kWays[4] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };   ///< right, down, left, up: as a label's rot
constexpr double kMostWire = 16;                ///< a longer one: labels instead
constexpr double kLabelCost = 14;               ///< ... which cost as much as such a wire

Pt go(Pt p, Pt way, int n) { return { p.x + way.x * n, p.y + way.y * n }; }
int apart(Pt a, Pt b) { return std::abs(a.x - b.x) + std::abs(a.y - b.y); }

}  // namespace

FixPaper::Route FixPaper::route(const std::vector<Pt>& a, const std::vector<Pt>& b, double most) const {
    Route best;
    best.cost = most;
    bool found = false;
    const auto along = [&](Pt s, Pt e, double& cost, bool last) {   // the points after s up to e; e itself unless it is the end
        const Pt way{ (e.x > s.x) - (e.x < s.x), (e.y > s.y) - (e.y < s.y) };
        for (Pt q = go(s, way, 1);; q = go(q, way, 1)) {
            if (q == e && last) return true;
            if (!clear(q)) return false;
            if (const Spot* t = spot(q); t != nullptr) cost += 0.7 * t->text;
            if (q == e) return true;
        }
    };
    for (const Pt s : a)
        for (const Pt e : b) {
            const double length = apart(s, e);
            if (length == 0 || length >= best.cost) continue;
            if (s.x == e.x || s.y == e.y) {
                double cost = length;
                if (along(s, e, cost, true) && cost < best.cost) best = { cost, { s, e } }, found = true;
                continue;
            }
            for (const Pt c : { Pt{ e.x, s.y }, Pt{ s.x, e.y } }) {
                double cost = length + 1.5;
                if (cost < best.cost && along(s, c, cost, false) && along(c, e, cost, true) && cost < best.cost) best = { cost, { s, c, e } }, found = true;
            }
        }
    return found ? best : Route{};
}

FixPaper::Route FixPaper::tagRoute(const std::vector<Pt>& from, int what, double width, int& rot) const {
    Route best;
    const int wide = static_cast<int>(std::ceil(width));
    const auto room = [&](int x0, int y0, int x1, int y1, double& cost) {
        for (int x = x0; x <= x1; ++x)
            for (int y = y0; y <= y1; ++y) {
                if (!clear({ x, y })) return false;
                if (const Spot* t = spot({ x, y }); t != nullptr) cost += 0.5 * t->text;
            }
        return true;
    };
    for (const Pt p : from)
        for (int d = 0; d < 4; ++d) {
            if (what == 0 && d == 3) continue;   // a ground hangs down
            for (int n = 0; n <= 4; ++n) {
                const Pt e = go(p, kWays[d], n);
                if (n > 0 && !clear(e)) break;
                double cost = n + (n > 0 ? 0.5 : 0);
                bool fits = false;
                if (what == 0) {
                    fits = room(e.x - 1, e.y + 1, e.x + 1, e.y + 2, cost);
                } else if (what == 1) {
                    const int half = static_cast<int>(std::ceil(width / 2 - 0.25));
                    if (d % 2 == 0) fits = d == 0 ? room(e.x + 1, e.y, e.x + wide, e.y, cost) : room(e.x - wide, e.y, e.x - 1, e.y, cost);
                    else cost += 2, fits = d == 1 ? room(e.x - half, e.y + 1, e.x + half, e.y + 2, cost) : room(e.x - half, e.y - 2, e.x + half, e.y - 1, cost);
                } else {
                    cost += n == 0 ? 2 : 0;   // a little away from the parts
                    fits = room(e.x, e.y - 1, e.x + 1, e.y - 1, cost);
                }
                if (fits && cost < best.cost) {
                    best = { cost, { p, e } };
                    rot = what == 1 ? d : 0;
                }
            }
        }
    return best;
}

void FixPaper::put(const std::vector<Pt>& from, Part t) {
    if (from.empty()) return;
    int rot = 0;
    const int what = t.type == Part::Type::Ground ? 0 : t.type == Part::Type::Label ? 1 : 2;
    const Route r = tagRoute(from, what, what == 1 ? annotationWidth(t) : 1, rot);
    t.rot = rot;
    t.pos = r.there() ? r.corners.back() : from.front();
    parts_.push_back(std::move(t));
    if (r.there()) draw(r);
    else look();
}

void FixPaper::ground(const FixPins& net) {
    Part g;
    g.type = Part::Type::Ground;
    g.comp.id = freeId("GND");
    put(points(net), std::move(g));
}

void FixPaper::tag(const FixPins& net, const std::string& name) {
    Part l;
    l.type = Part::Type::Label;
    l.comp.id = freeId("LBL");
    l.comp.expr = name;
    put(points(net), std::move(l));
}

std::string FixPaper::probe(const FixPins& net) {
    Part p;
    p.type = Part::Type::Probe;
    const std::string id = p.comp.id = freeId("P");
    put(points(net), std::move(p));
    return id;
}

double FixPaper::endCost(Pt pin, const End& e, const std::vector<Pt>& pts, double most) const {
    int rot = 0;
    if (e.ground) return tagRoute({ pin }, 0, 1, rot).cost;
    if (std::find(pts.begin(), pts.end(), pin) != pts.end()) return 0;
    if (const Route r = route({ pin }, pts, std::min(most, kMostWire)); r.there()) return r.cost;
    return kLabelCost + std::min(20.0, tagRoute({ pin }, 1, 3, rot).cost);
}

void FixPaper::place(Part part, const End& a, const End& b) {
    const End* ends[2] = { &a, &b };
    std::array<std::vector<Pt>, 2> pts = { points(a.pins), points(b.pins) };
    std::array<std::set<Pt>, 2> on;
    std::vector<Pt> near;
    for (size_t k = 0; k < 2; ++k)
        if (!ends[k]->ground) on[k].insert(pts[k].begin(), pts[k].end()), near.insert(near.end(), pts[k].begin(), pts[k].end());
    if (near.empty())   // both are only names, or ground: beside the drawing
        for (const auto& [q, s] : spots_)
            if (s.body > 0) near.push_back(q);
    if (near.empty()) near.push_back({ 0, 0 });
    int x0 = near[0].x, x1 = x0, y0 = near[0].y, y1 = y0;
    for (const Pt q : near) x0 = std::min(x0, q.x), x1 = std::max(x1, q.x), y0 = std::min(y0, q.y), y1 = std::max(y1, q.y);
    if (x1 - x0 > 90) x0 = near[0].x - 40, x1 = near[0].x + 40;
    if (y1 - y0 > 90) y0 = near[0].y - 40, y1 = near[0].y + 40;

    struct Try { double least; Pt pos; int rot; };
    std::vector<Try> tries;
    for (int y = y0 - 8; y <= y1 + 8; ++y)
        for (int x = x0 - 8; x <= x1 + 8; ++x)
            for (int r = 0; r < 4; ++r) {
                part.pos = { x, y };
                part.rot = r;
                const std::vector<Pt> pins = pinPositions(part);
                double least = r == 1 ? 0 : 0.2;
                bool fits = true;
                for (size_t k = 0; k < 2 && fits; ++k) {
                    fits = clear(pins[k]) || (!ends[k]->ground && on[k].count(pins[k]) != 0);
                    if (ends[k]->ground || pts[k].empty()) continue;
                    double close = 1e9;
                    for (const Pt q : pts[k]) close = std::min(close, static_cast<double>(apart(q, pins[k])));
                    least += std::min(close, kLabelCost);
                }
                for (int u = -1; u <= 1 && fits; ++u)
                    for (int v = -3; v <= 3 && fits; ++v) {   // u along the part, v across
                        const Pt q = r % 2 == 0 ? Pt{ x + u, y + v } : Pt{ x + v, y + u };
                        if (std::abs(v) <= 1) {
                            fits = clear(q);
                            if (const Spot* s = spot(q); s != nullptr) least += 0.4 * s->text;
                        } else if (!clear(q)) {
                            least += 0.4;   // its name and value want room
                        }
                    }
                if (fits) tries.push_back({ least, { x, y }, r });
            }
    std::stable_sort(tries.begin(), tries.end(), [](const Try& l, const Try& r) { return l.least < r.least; });
    double best = 1e9;
    Try chosen{ 0, { x1 + 12, y0 }, 1 };   // no room at all: to the right of everything near
    size_t looked = 0;
    for (const Try& t : tries) {
        if (t.least >= best || ++looked > 1500) break;
        part.pos = t.pos;
        part.rot = t.rot;
        std::vector<Pt> own;
        for (int u = -1; u <= 1; ++u)
            for (int v = -1; v <= 1; ++v) own.push_back({ t.pos.x + u, t.pos.y + v });
        for (const Pt q : own) ++spots_[q].body;
        const std::vector<Pt> pins = pinPositions(part);
        double cost = t.least;
        for (size_t k = 0; k < 2 && cost < best; ++k) {
            double close = 0;
            if (!ends[k]->ground && !pts[k].empty()) {
                close = 1e9;
                for (const Pt q : pts[k]) close = std::min(close, static_cast<double>(apart(q, pins[k])));
                close = std::min(close, kLabelCost);
            }
            cost += endCost(pins[k], *ends[k], pts[k], best) - close;
        }
        for (const Pt q : own) --spots_[q].body;
        if (cost < best) best = cost, chosen = t;
    }
    part.pos = chosen.pos;
    part.rot = chosen.rot;
    const std::string id = part.comp.id;
    parts_.push_back(std::move(part));
    look();
    for (int k = 0; k < 2; ++k) {
        const End& e = *ends[k];
        const FixPins pin{ { id, k } };
        if (e.ground) {
            if (!grounded(pin)) ground(pin);
        } else if (e.pins.empty()) {
            tag(pin, e.name);
        } else {
            join(e.pins, pin, e.name);
        }
    }
}

bool FixPaper::intoWire(Part part, const FixPin& pin) {
    const Pt p = at(pin);
    int only = -1, count = 0;
    for (size_t w = 0; w < wires_.size(); ++w)
        if (ed::onWire(p, wires_[w])) only = static_cast<int>(w), ++count;
    for (const Part& q : parts_) {
        if (q.comp.id == pin.first) continue;
        for (const Pt o : pinPositions(q))
            if (o == p) return false;
    }
    if (count != 1 || wires_[static_cast<size_t>(only)].bus) return false;
    const Wire w = wires_[static_cast<size_t>(only)];
    if (!(w.a == p) && !(w.b == p)) return false;
    const Pt far = w.a == p ? w.b : w.a, way{ (far.x > p.x) - (far.x < p.x), (far.y > p.y) - (far.y < p.y) };
    int free = apart(p, far);   // up to the first thing joined to it
    const auto joint = [&](Pt o) { if (!(o == p) && ed::onWire(o, w)) free = std::min(free, apart(p, o)); };
    for (size_t v = 0; v < wires_.size(); ++v)
        if (static_cast<int>(v) != only) joint(wires_[v].a), joint(wires_[v].b);
    for (const Part& q : parts_)
        for (const Pt o : pinPositions(q)) joint(o);
    if (free < 4) return false;
    int chosen = -1;
    for (int s = 0; s + 4 <= free; ++s) {   // the part from s to s + 4, as near the middle as it fits
        const auto alone = [&](int u) { const Spot* t = spot(go(p, way, u)); return t == nullptr || !t->shared; };   // no wire crosses there
        bool fits = (s == 0 || alone(s)) && (go(p, way, s + 4) == far || alone(s + 4));
        for (int u = 1; u <= 3 && fits; ++u) {
            const Pt q = go(p, way, s + u);
            fits = alone(s + u);
            for (const int v : { -1, 1 }) fits = fits && clear({ q.x + way.y * v, q.y + way.x * v });
        }
        if (fits && (chosen < 0 || std::abs(2 * s + 4 - free) < std::abs(2 * chosen + 4 - free))) chosen = s;
    }
    if (chosen < 0) return false;
    part.pos = go(p, way, chosen + 2);
    part.rot = way.x > 0 ? 0 : way.y > 0 ? 1 : way.x < 0 ? 2 : 3;   // its first pin at this pin's side
    wires_.erase(wires_.begin() + only);
    if (chosen > 0) wires_.push_back({ p, go(p, way, chosen), false });
    if (const Pt end = go(p, way, chosen + 4); !(end == far)) wires_.push_back({ end, far, false });
    parts_.push_back(std::move(part));
    look();
    return true;
}

}  // namespace ohm
