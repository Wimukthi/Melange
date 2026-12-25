// src/app/ai_goal_round.cpp - ai_goal.h: the values that were found, rounded to those one can buy, and measured again.
#include "ai_goal.h"

#include <cctype>
#include <chrono>

namespace ohm {

namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

}  // namespace

/// Standard values: every changed resistor, capacitor and coil to its nearest; when that misses, one of them at a time to
/// the neighbour on the other side.
GoalWork goalRounded(Schematic s, std::vector<AiChange> changes, const std::vector<GoalCheck>& checks, int series, const RunControl& c) {
    struct Spot {
        size_t change, part;
        double near, other;
    };
    std::vector<Spot> spots;
    for (size_t k = 0; k < changes.size(); ++k)
        for (size_t n = 0; n < s.parts.size(); ++n) {
            Component& p = s.parts[n].comp;
            if (s.parts[n].type != Part::Type::Component || lower(p.id) != lower(changes[k].part) || changes[k].field != "value" || (p.type != "R" && p.type != "C" && p.type != "L")) continue;
            Spot q{ k, n, 0, 0 };
            q.near = nearestStandard(p.get("value"), series, &q.other);
            spots.push_back(q);
        }
    const auto with = [&](int odd) {
        GoalWork w;
        w.changes = changes;
        Schematic t = s;
        for (size_t k = 0; k < spots.size(); ++k) {
            const double v = static_cast<int>(k) == odd ? spots[k].other : spots[k].near;
            t.parts[spots[k].part].comp.set("value", v);
            w.changes[spots[k].change].value = formatValue(v);
        }
        w.after = goalMeasure(t, checks, c.cancel, 5);
        return w;
    };
    GoalWork best = with(-1);
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(12);
    for (int k = 0; k < static_cast<int>(spots.size()) && !best.after.all() && std::chrono::steady_clock::now() < end; ++k)
        if (GoalWork w = with(k); w.after.miss() < best.after.miss()) best = std::move(w);
    return best;
}

}  // namespace ohm
