// src/core/sch_deck_place.cpp - places for the parts of a netlist, which has none.  See sch_deck_place.h.
//
// A net's level is how many parts are between it and the signal's source.  A part stands in a column by the levels of its
// nets: upright where it goes from a net to a supply, lying where it leads on.  Supplies and nets with many pins get
// labels instead of wires.
#include "sch_deck_place.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <deque>

namespace ohm::deck {

namespace {

using kicad::Placed;

constexpr long long kUnit = 12700;      ///< a step of Melange's grid in kicad::At's units
constexpr size_t kMostPins = 8;         ///< a net with more gets labels
constexpr size_t kMostParts = 300;      ///< a netlist with more gets labels only

bool isSource(const Component& c) { return c.type == "V" || c.type == "I"; }
bool isSignal(const Component& c) { return isSource(c) && (c.get("wave") != 0 || c.get("offset") == 0); }

class Arranger {
public:
    Arranger(kicad::Design& design, kicad::Parts& parts) : d_(design), p_(parts), boxes_(parts.placed.size()) {
        uses_.resize(d_.nets.size());
        for (size_t n = 0; n < p_.placed.size(); ++n)
            for (size_t k = 0; k < p_.placed[n].pins.size(); ++k)
                if (p_.placed[n].pins[k].net >= 0) uses_[net(n, k)].push_back({ n, k });
    }

    void run() {
        p_.leftAt.clear();
        findRails();
        findLevels();
        for (size_t n = 0; n < boxes_.size(); ++n) stand(n);
        columns();
        for (int k = 0; k < 10; ++k) settle(k % 2 == 1);
        rows();
        wires();
    }

private:
    struct Use { size_t part, pin; };
    struct Standing {
        int slot = -1;                  ///< -1: in the row of the supplies below
        Pt at;
        double y = 0;
        int rot = 0;
        std::vector<Pt> pins;           ///< from its middle
        Part part;
        int halfW = 3, halfH = 4;
    };

    size_t net(size_t part, size_t pin) const { return static_cast<size_t>(p_.placed[part].pins[pin].net); }
    bool live(size_t part, size_t pin) const { const int n = p_.placed[part].pins[pin].net; return n >= 0 && rail_[static_cast<size_t>(n)] == 0; }

    /// rail_: 1 a supply at the top of the parts, -1 one at the bottom, 2 another net with labels, 0 a net with wires.
    void findRails() {
        rail_.assign(d_.nets.size(), 0);
        for (size_t n = 0; n < d_.nets.size(); ++n) {
            if (d_.nets[n].ground) rail_[n] = -1;
            else if (uses_[n].size() > kMostPins || p_.placed.size() > kMostParts) rail_[n] = 2;
        }
        for (const Placed& v : p_.placed) {
            if (v.comp.type != "V" || isSignal(v.comp) || v.pins[0].net < 0 || v.pins[1].net < 0) continue;
            const size_t a = static_cast<size_t>(v.pins[0].net), b = static_cast<size_t>(v.pins[1].net);
            const double volts = v.comp.get("offset");
            const auto feeds = [&](size_t n) {   // more than one part, or a chip
                return uses_[n].size() > 2 || std::any_of(uses_[n].begin(), uses_[n].end(), [&](const Use& u) { return p_.placed[u.part].comp.type == "X"; });
            };
            if (d_.nets[b].ground && feeds(a)) rail_[a] = volts < 0 ? -1 : 1;
            if (d_.nets[a].ground && feeds(b)) rail_[b] = volts > 0 ? -1 : 1;
        }
    }

    void findLevels() {
        level_.assign(d_.nets.size(), -1);
        std::deque<size_t> todo;
        const auto start = [&](size_t n) {
            if (rail_[n] != 0 || level_[n] >= 0) return;
            level_[n] = 0;
            todo.push_back(n);
        };
        for (int round = 0; round < 2 && todo.empty(); ++round)   // signals, or else any source
            for (const Placed& v : p_.placed)
                if (round == 0 ? isSignal(v.comp) : isSource(v.comp))
                    for (const Placed::Use& u : v.pins)
                        if (u.net >= 0) start(static_cast<size_t>(u.net));
        for (size_t from = 0;;) {
            while (!todo.empty()) {
                const size_t n = todo.front();
                todo.pop_front();
                for (const Use& u : uses_[n])
                    for (size_t k = 0; k < p_.placed[u.part].pins.size(); ++k) {
                        if (!live(u.part, k) || level_[net(u.part, k)] >= 0) continue;
                        level_[net(u.part, k)] = level_[n] + 1;
                        todo.push_back(net(u.part, k));
                    }
            }
            while (from < level_.size() && (rail_[from] != 0 || level_[from] >= 0)) ++from;
            if (from >= level_.size()) break;
            start(from);
        }
    }

    /// The column of a part and the way it is turned.
    void stand(size_t n) {
        const Placed& pl = p_.placed[n];
        Standing& b = boxes_[n];
        int lo = INT_MAX, hi = -1, count = 0;
        for (size_t k = 0; k < pl.pins.size(); ++k)
            if (live(n, k)) lo = std::min(lo, level_[net(n, k)]), hi = std::max(hi, level_[net(n, k)]), ++count;
        const bool two = pl.pins.size() == 2;
        if (count > 0) b.slot = two && (count == 1 || lo == hi) ? 2 * lo : two ? 2 * ((lo + hi) / 2) + 1 : 2 * lo + 1;
        const double middle = count > 0 ? (lo + hi) / 2.0 : 0;
        Part q;
        q.comp = pl.comp;
        kicad::dress(q, p_.subckts);
        std::vector<int> ways{ 0, 6, 1, 3, 2, 4, 5, 7 };
        const std::string& t = pl.comp.type;
        if (two) ways = count == 2 && lo != hi ? std::vector<int>{ 0, 2 } : std::vector<int>{ 1, 3 };
        else if (isAmp(pl.comp) || t == "OpAmp") ways = { 0, 6 };
        else if (t == "X" || t == "Gate" || t == "DFF" || t == "JKFF") ways = { 0 };
        double best = -1e9;
        for (const int way : ways) {
            q.rot = way;
            const std::vector<Pt> pins = pinPositions(q);
            double score = 0;
            for (size_t k = 0; k < pins.size() && k < pl.pins.size(); ++k) {
                if (pl.pins[k].net < 0) continue;
                const int r = rail_[net(n, k)];
                if (r == 0) score += pins[k].x * (level_[net(n, k)] - middle) + (two ? -0.1 * pins[k].y : 0);
                else if (r != 2) score -= 1.0 * r * pins[k].y;
            }
            if (score <= best + 0.01) continue;
            best = score;
            b.rot = way;
            b.pins = pins;
            b.part = q;
        }
        int w = 1, h = 1;
        for (const Pt& p : b.pins) w = std::max(w, std::abs(p.x)), h = std::max(h, std::abs(p.y));
        bool labels = false;
        for (size_t k = 0; k < b.pins.size(); ++k) labels = labels || (std::abs(b.pins[k].y) == h && pl.pins[k].net >= 0 && !live(n, k));
        b.halfW = two && w < 2 ? 4 : w + 1;
        b.halfH = h + (labels ? 3 : 2);
    }

    void columns() {
        std::map<int, int> width, x;
        int below = 0;
        for (const Standing& b : boxes_)
            if (b.slot >= 0) width[b.slot] = std::max(width[b.slot], b.halfW);
        int at = 0, before = 0;
        for (const auto& [slot, half] : width) {
            at += before + half + 2;
            x[slot] = at;
            before = half;
        }
        for (size_t n = 0; n < boxes_.size(); ++n) {
            Standing& b = boxes_[n];
            b.at.x = b.slot >= 0 ? x[b.slot] : (below += 9) - 9;
            if (b.slot >= 0) slots_[b.slot].push_back(n);
        }
        for (auto& [slot, all] : slots_) pack(all);
    }

    /// Moves the parts of a column apart, each as near as can be to its wish y.
    void pack(std::vector<size_t>& all) {
        std::stable_sort(all.begin(), all.end(), [&](size_t a, size_t b) { return boxes_[a].y < boxes_[b].y; });
        struct Group { double top; double sum; int count; std::vector<size_t> parts; double height; };
        std::vector<Group> groups;   // parts that touch move as one
        for (const size_t n : all) {
            const double half = boxes_[n].halfH;
            groups.push_back({ boxes_[n].y - half, boxes_[n].y - half, 1, { n }, 2 * half });
            while (groups.size() > 1 && groups[groups.size() - 2].top + groups[groups.size() - 2].height > groups.back().top) {
                Group g = std::move(groups.back());
                groups.pop_back();
                Group& a = groups.back();
                a.sum += g.sum - g.count * a.height;
                a.count += g.count;
                a.height += g.height;
                a.parts.insert(a.parts.end(), g.parts.begin(), g.parts.end());
                a.top = a.sum / a.count;
            }
        }
        for (const Group& g : groups) {
            double y = g.top;
            for (const size_t n : g.parts) {
                boxes_[n].y = y + boxes_[n].halfH;
                y += 2 * boxes_[n].halfH;
            }
        }
    }

    /// Each part to where its wires run straight, column after column.
    void settle(bool back) {
        const auto column = [&](std::vector<size_t>& all) {
            for (const size_t n : all) {
                double sum = 0;
                int count = 0;
                for (size_t k = 0; k < p_.placed[n].pins.size(); ++k) {
                    if (!live(n, k)) continue;
                    for (const Use& u : uses_[net(n, k)]) {
                        if (u.part == n || boxes_[u.part].slot < 0) continue;
                        sum += boxes_[u.part].y + boxes_[u.part].pins[u.pin].y - boxes_[n].pins[k].y;
                        ++count;
                    }
                }
                if (count > 0) boxes_[n].y = sum / count;
            }
            pack(all);
        };
        if (back) for (auto it = slots_.rbegin(); it != slots_.rend(); ++it) column(it->second);
        else for (auto& [slot, all] : slots_) column(all);
    }

    void rows() {
        int last = 0;
        for (Standing& b : boxes_) {
            if (b.slot < 0) continue;
            b.at.y = static_cast<int>(std::lround(b.y));
            last = std::max(last, b.at.y + b.halfH);
        }
        for (size_t n = 0; n < boxes_.size(); ++n) {
            Standing& b = boxes_[n];
            if (b.slot < 0) b.at.y = last + 8;
            Placed& pl = p_.placed[n];
            pl.at = { b.at.x * kUnit, b.at.y * kUnit };
            for (size_t k = 0; k < pl.pins.size(); ++k) {
                pl.pins[k].drawn = true;
                pl.pins[k].at = { (b.at.x + b.pins[k].x) * kUnit, (b.at.y + b.pins[k].y) * kUnit };
            }
        }
    }

    Pt pinAt(const Use& u) const { const Standing& b = boxes_[u.part]; return { b.at.x + b.pins[u.pin].x, b.at.y + b.pins[u.pin].y }; }
    int way(const Use& u) const { return kicad::outward(boxes_[u.part].part, u.pin, boxes_[u.part].pins[u.pin]); }
    void label(size_t n, Pt at, int rot) { d_.tags.push_back({ 0, kicad::Tag::Kind::Local, "", { at.x * kUnit, at.y * kUnit }, rot, static_cast<int>(n) }); }

    void wires() {
        Pt least{ 0, 0 }, most{ 1, 1 };
        for (const Standing& b : boxes_) {
            least = { std::min(least.x, b.at.x - 24), std::min(least.y, b.at.y - 24) };
            most = { std::max(most.x, b.at.x + 24), std::max(most.y, b.at.y + 24) };
        }
        Router router(least, most);
        for (size_t n = 0; n < boxes_.size(); ++n) {
            const Standing& b = boxes_[n];
            int w = 1, h = 1;
            for (const Pt& p : b.pins) w = std::max(w, std::abs(p.x)), h = std::max(h, std::abs(p.y));
            w = std::max(1, w - 1);
            h = p_.placed[n].comp.type == "X" && !isAmp(p_.placed[n].comp) ? h : std::max(1, h - 1);
            router.block({ b.at.x - w, b.at.y - h }, { b.at.x + w, b.at.y + h });
        }
        static const Pt kWay[] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };
        for (size_t n = 0; n < uses_.size(); ++n)
            for (const Use& u : uses_[n]) {
                const Pt at = pinAt(u), step = kWay[way(u)];
                router.pin(at, static_cast<int>(n));
                for (int k = 1; k <= (rail_[n] != 0 ? 3 : 1); ++k) router.keep({ at.x + k * step.x, at.y + k * step.y });
            }
        std::vector<size_t> order;
        for (size_t n = 0; n < uses_.size(); ++n)
            if (rail_[n] == 0 && uses_[n].size() > 1) order.push_back(n);
        const auto size = [&](size_t n) {
            Pt a = pinAt(uses_[n][0]), b = a;
            for (const Use& u : uses_[n]) {
                const Pt p = pinAt(u);
                a = { std::min(a.x, p.x), std::min(a.y, p.y) };
                b = { std::max(b.x, p.x), std::max(b.y, p.y) };
            }
            return b.x - a.x + b.y - a.y;
        };
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return size(a) < size(b); });
        std::map<size_t, std::vector<std::pair<Pt, Pt>>> drawn;
        for (const size_t n : order) {
            std::vector<Pt> pins;
            for (const Use& u : uses_[n]) pins.push_back(pinAt(u));
            if (size(n) > 160 || !router.connect(static_cast<int>(n), pins, drawn[n])) rail_[n] = 2;
        }
        for (size_t n = 0; n < uses_.size(); ++n) {
            if (rail_[n] != 0 && (uses_[n].size() > 1 || d_.nets[n].ground))
                for (const Use& u : uses_[n]) label(n, pinAt(u), way(u));
            for (const auto& [a, b] : drawn[n])
                d_.wires.push_back({ 0, { a.x * kUnit, a.y * kUnit }, { b.x * kUnit, b.y * kUnit }, static_cast<int>(n) });
            if (rail_[n] == 0 && !d_.nets[n].names.empty() && !uses_[n].empty()) name(n, drawn[n], router);
        }
    }

    /// A label with the net's name, where there is room on its wires.
    void name(size_t n, const std::vector<std::pair<Pt, Pt>>& wires, const Router& router) {
        for (const auto& [a, b] : wires)
            for (int x = std::max(a.x, b.x) - 1; a.y == b.y && x > std::min(a.x, b.x); --x)
                for (const int side : { 1, -1 })
                    if (router.room({ x, a.y }, static_cast<int>(n), side)) return label(n, { x, a.y }, side > 0 ? 1 : 3);
        label(n, pinAt(uses_[n].back()), way(uses_[n].back()));
    }

    kicad::Design& d_;
    kicad::Parts& p_;
    std::vector<Standing> boxes_;
    std::vector<std::vector<Use>> uses_;
    std::vector<int> rail_, level_;
    std::map<int, std::vector<size_t>> slots_;
};

}  // namespace

void arrange(kicad::Design& d, kicad::Parts& p) { Arranger(d, p).run(); }

}  // namespace ohm::deck
