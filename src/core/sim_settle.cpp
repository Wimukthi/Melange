// src/core/sim_settle.cpp - pseudo-transient continuation, declared in sim_settle.h.
#include "sim_settle.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace ohm::sim {

bool settle(System& s, const Pass& p, std::vector<double>& x, SettleBuffers& buf) {
    buf.anchor.resize(x.size());
    buf.anchorNow.resize(s.now.size());
    const auto keep = [&] {
        buf.anchor = x;
        buf.anchorNow = s.now;
    };
    const auto goBack = [&] {
        x = buf.anchor;
        s.now = buf.anchorNow;
    };
    keep();
    Pass q = p;
    q.anchorX = &buf.anchor;
    q.anchorG = 1e-2;
    for (int i = 0; i < 400; ++i) {
        if (!s.newton(q, x, 40, false)) {  // too big a jump: hold the nodes more firmly
            goBack();
            q.anchorG *= 8;
            if (q.anchorG > 1e6) return false;
            continue;
        }
        double moved = 0;
        for (int k = 0; k < s.nodeCount(); ++k)
            moved = std::max(moved, std::fabs(x[static_cast<size_t>(k)] - buf.anchor[static_cast<size_t>(k)]));
        keep();
        if (moved < 1e-3 || q.anchorG < 1e-9) {  // at rest: try without the help
            if (s.newton(p, x, 60, false)) return true;
            goBack();
        }
        q.anchorG *= moved < 0.1 ? 0.25 : 0.7;
        if (q.anchorG < 1e-13) return false;
    }
    goBack();
    return false;
}

}  // namespace ohm::sim