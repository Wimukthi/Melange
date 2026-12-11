// src/core/sch_deck_route.cpp - finds ways for the wires of a netlist's drawing, see sch_deck_place.h.
#include "sch_deck_place.h"

#include <algorithm>
#include <climits>
#include <cstdlib>
#include <queue>

namespace ohm::deck {

namespace {

constexpr int kDx[] = { 1, 0, -1, 0 }, kDy[] = { 0, 1, 0, -1 };
constexpr int kBend = 4, kCross = 5, kSoft = 4, kLongest = 400;

}  // namespace

Router::Router(Pt least, Pt most) : x0_(least.x), y0_(least.y), w_(most.x - least.x + 1), h_(most.y - least.y + 1) {
    cells_.resize(static_cast<size_t>(w_) * static_cast<size_t>(h_));
}

size_t Router::at(Pt p) const { return static_cast<size_t>(p.y - y0_) * static_cast<size_t>(w_) + static_cast<size_t>(p.x - x0_); }
bool Router::inside(Pt p) const { return p.x >= x0_ && p.y >= y0_ && p.x < x0_ + w_ && p.y < y0_ + h_; }

void Router::block(Pt least, Pt most) {
    for (int y = least.y; y <= most.y; ++y)
        for (int x = least.x; x <= most.x; ++x)
            if (inside({ x, y })) cells_[at({ x, y })].blocked = true;
}

void Router::keep(Pt p) {
    if (inside(p)) cells_[at(p)].soft = true;
}

void Router::pin(Pt p, int net) {
    Cell& c = cells_[at(p)];
    c.blocked = false;
    c.node = true;
    c.pin = net;
}

/// Whether another net than `net` is in the cell.
bool Router::foreign(const Cell& c, int net) const { return (c.across >= 0 && c.across != net) || (c.down >= 0 && c.down != net); }

bool Router::reach(int net, Pt from, const std::set<size_t>& tree, int x0, int y0, int x1, int y1, std::vector<Pt>& path) const {
    struct State { int cost; size_t cell; int way; bool operator>(const State& o) const { return cost > o.cost; } };
    std::priority_queue<State, std::vector<State>, std::greater<>> open;
    std::unordered_map<size_t, std::pair<int, int>> best;   // cell * 4 + way -> its cost, and the way before
    const auto key = [](size_t cell, int way) { return cell * 4 + static_cast<size_t>(way); };
    const size_t start = at(from);
    for (int k = 0; k < 4; ++k) {
        best[key(start, k)] = { 0, -1 };
        open.push({ 0, start, k });
    }
    while (!open.empty()) {
        const State s = open.top();
        open.pop();
        if (best.at(key(s.cell, s.way)).first < s.cost) continue;
        const Cell& c = cells_[s.cell];
        const Pt p{ x0_ + static_cast<int>(s.cell % static_cast<size_t>(w_)), y0_ + static_cast<int>(s.cell / static_cast<size_t>(w_)) };
        if (s.cell != start && tree.count(s.cell) != 0) {
            Pt q = p;
            int way = s.way;
            path = { q };
            while (at(q) != start) {
                const int before = best.at(key(at(q), way)).second;
                q = { q.x - kDx[way], q.y - kDy[way] };
                path.push_back(q);
                way = before;
            }
            return true;
        }
        if (s.cost > kLongest) return false;
        for (int k = 0; k < 4; ++k) {
            if (k == ((s.way + 2) & 3)) continue;
            if (k != s.way && (s.cell == start || foreign(c, net))) continue;   // no bend on another's wire
            const Pt to{ p.x + kDx[k], p.y + kDy[k] };
            if (to.x < x0 || to.y < y0 || to.x > x1 || to.y > y1 || !inside(to)) continue;
            const size_t cell = at(to);
            const Cell& n = cells_[cell];
            if (n.blocked || (n.node && n.pin != net && n.owner != net)) continue;
            const bool across = (k & 1) == 0;
            const int along = across ? n.across : n.down, other = across ? n.down : n.across;
            if (along >= 0 && along != net) continue;
            if (other >= 0 && other != net && tree.count(cell) != 0) continue;   // no joint on a crossing
            const int cost = s.cost + 1 + (k != s.way ? kBend : 0) + (other >= 0 && other != net ? kCross : 0) + (n.soft && n.pin != net ? kSoft : 0);
            const auto [it, fresh] = best.try_emplace(key(cell, k), std::pair<int, int>{ cost, s.way });
            if (!fresh && it->second.first <= cost) continue;
            it->second = { cost, s.way };
            open.push({ cost, cell, k });
        }
    }
    return false;
}

void Router::draw(int net, const std::vector<Pt>& path, std::vector<std::pair<Pt, Pt>>& out) {
    Pt from = path[0];
    for (size_t k = 0; k < path.size(); ++k) {
        Cell& c = cells_[at(path[k])];
        const bool end = k == 0 || k + 1 == path.size();
        const auto level = [&](size_t a, size_t b) { return path[a].y == path[b].y; };
        if ((k > 0 && level(k - 1, k)) || (k + 1 < path.size() && level(k, k + 1))) c.across = net;
        if ((k > 0 && !level(k - 1, k)) || (k + 1 < path.size() && !level(k, k + 1))) c.down = net;
        const bool bend = !end && level(k - 1, k) != level(k, k + 1);
        if (end || bend) c.node = true, c.owner = net;
        if (k > 0 && (end || bend)) {
            out.push_back({ from, path[k] });
            from = path[k];
        }
    }
}

bool Router::connect(int net, const std::vector<Pt>& pins, std::vector<std::pair<Pt, Pt>>& wires) {
    const std::vector<Cell> before = cells_;
    std::vector<std::pair<Pt, Pt>> made;
    Pt a = pins[0], b = pins[0];
    for (const Pt& p : pins) a = { std::min(a.x, p.x), std::min(a.y, p.y) }, b = { std::max(b.x, p.x), std::max(b.y, p.y) };
    std::set<size_t> tree{ at(pins[0]) };
    std::vector<Pt> drawn{ pins[0] }, todo(pins.begin() + 1, pins.end());
    while (!todo.empty()) {
        size_t next = 0;
        int least = INT_MAX;
        for (size_t k = 0; k < todo.size(); ++k)
            for (const Pt& p : drawn) {
                const int far = std::abs(p.x - todo[k].x) + std::abs(p.y - todo[k].y);
                if (far < least) least = far, next = k;
            }
        const Pt from = todo[next];
        todo.erase(todo.begin() + static_cast<std::ptrdiff_t>(next));
        if (tree.count(at(from)) != 0) continue;
        std::vector<Pt> path;
        if (!reach(net, from, tree, a.x - 14, a.y - 14, b.x + 14, b.y + 14, path)) {
            cells_ = before;
            return false;
        }
        draw(net, path, made);
        for (const Pt& p : path)
            if (tree.insert(at(p)).second) drawn.push_back(p);
    }
    wires.insert(wires.end(), made.begin(), made.end());
    return true;
}

bool Router::room(Pt p, int net, int way) const {
    const auto empty = [&](Pt q) {
        if (!inside(q)) return false;
        const Cell& c = cells_[at(q)];
        return !c.blocked && !c.node && !c.soft && c.across < 0 && c.down < 0;
    };
    return inside(p) && cells_[at(p)].across == net && cells_[at(p)].down < 0 && empty({ p.x, p.y + way }) && empty({ p.x, p.y + 2 * way }) && empty({ p.x, p.y + 3 * way });
}

}  // namespace ohm::deck
