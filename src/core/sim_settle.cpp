// src/core/sim_settle.cpp - pseudo-transient continuation, declared in sim_settle.h.
#include "sim_settle.h"

#include <algorithm>
#include <cmath>

namespace ohm::sim {

namespace {

void keep(const System& s, const std::vector<double>& x, SettleBuffers& buf) {
    buf.anchor = x;
    for (size_t i = 0; i < s.devices.size(); ++i) { buf.anchorJ[2 * i] = s.devices[i].j[0]; buf.anchorJ[2 * i + 1] = s.devices[i].j[1]; }
}

void goBack(System& s, std::vector<double>& x, const SettleBuffers& buf) {
    x = buf.anchor;
    for (size_t i = 0; i < s.devices.size(); ++i) { s.devices[i].j[0] = buf.anchorJ[2 * i]; s.devices[i].j[1] = buf.anchorJ[2 * i + 1]; }
}

}  // namespace

bool settle(System& s, const Pass& p, std::vector<double>& x, SettleBuffers& buf) {
    buf.anchor.resize(x.size());
    buf.anchorJ.resize(2 * s.devices.size());
    keep(s, x, buf);
    Pass q = p;
    q.anchorX = &buf.anchor;
    q.anchorG = 1e-2;
    for (int i = 0; i < 400; ++i) {
        if (!s.newton(q, x, 40, false)) {                  // too big a jump: hold the nodes more firmly
            goBack(s, x, buf);
            q.anchorG *= 8;
            if (q.anchorG > 1e6) return false;
            continue;
        }
        double moved = 0;
        for (int k = 0; k < s.nodeCount(); ++k) moved = std::max(moved, std::fabs(x[k] - buf.anchor[k]));
        keep(s, x, buf);
        if (moved < 1e-3 || q.anchorG < 1e-9) {            // at rest: try without the help
            if (s.newton(p, x, 60, false)) return true;
            goBack(s, x, buf);
        }
        q.anchorG *= moved < 0.1 ? 0.25 : 0.7;
        if (q.anchorG < 1e-13) return false;
    }
    goBack(s, x, buf);
    return false;
}

}  // namespace ohm::sim
