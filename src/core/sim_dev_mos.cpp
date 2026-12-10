// src/core/sim_dev_mos.cpp - the MOSFETs: SPICE level 1 (ngspice mos1load.c).  Shichman-Hodges channel with LAMBDA
// and the body effect (GAMMA, PHI), drain and source resistances, the bulk junction diodes with their depletion
// charge (CBD CBS, or CJ CJSW from AD AS PD PS), the overlap capacitances and, when TOX is given, Meyer's gate
// capacitances, integrated as ngspice does (the charge moves by the voltage change times the average capacitance).
// NMOS, PMOS: the bulk is on the source pin; NMOS4, PMOS4 have their own bulk pin.  A negative vds means drain and
// source swap roles, as in SPICE.
#include "sim_devices.h"

#include <algorithm>
#include <cmath>

namespace ohm::sim {
namespace {

constexpr double kEpsOx = 3.9 * 8.854214871e-12;   // the permittivity of silicon dioxide, F/m (as ngspice)

/// exp(x) capped like the junction devices', so nothing overflows.
double capExp(double x) { return std::exp(std::min(x, 80.0)); }

/// A bulk junction (ngspice mos1load): Is (exp(v/Vt) - 1) + gmin v above -3 Vt, gmin v - Is below.
void bulkDiode(double v, double is, double vt, double& i, double& g) {
    if (is <= 0) { i = g = 0; return; }
    if (v <= -3.0 * vt) {
        g = kGmin;
        i = kGmin * v - is;
    } else {
        const double e = capExp(v / vt);
        g = is * e / vt + kGmin;
        i = is * (e - 1.0) + kGmin * v;
    }
}

/// The bottom and sidewall depletion charge and capacitance of a bulk junction at v (added to q and c).
void bulkCharge(double v, double cz, double czsw, double pb, double mj, double mjsw, double fc, double& q, double& c) {
    if (cz <= 0 && czsw <= 0) return;
    const double fv = fc * pb;
    auto one = [&](double cj, double m) {
        if (cj <= 0) return;
        if (v < fv) {
            const double arg = 1.0 - v / pb, sarg = std::pow(arg, -m);
            q += pb * cj * (1.0 - arg * sarg) / (1.0 - m);
            c += cj * sarg;
        } else {
            const double f1 = pb * (1.0 - std::pow(1.0 - fc, 1.0 - m)) / (1.0 - m), f2 = std::pow(1.0 - fc, 1.0 + m);
            const double f3 = 1.0 - fc * (1.0 + m), czf2 = cj / f2;
            q += cj * f1 + czf2 * (f3 * (v - fv) + m / (2.0 * pb) * (v * v - fv * fv));
            c += czf2 * (f3 + m * v / pb);
        }
    };
    one(cz, mj);
    one(czsw, mjsw);
}

/// Meyer's gate capacitances (ngspice DEVqmeyer), half of each: the caller adds the values of two time points.
void meyer(double vgs, double vgd, double von, double vdsat, double phi, double cox, double& cgs, double& cgd, double& cgb) {
    constexpr double kMagicVds = 0.025;
    const double vgst = vgs - von;
    vdsat = std::max(vdsat, kMagicVds);
    if (vgst <= -phi) {
        cgb = cox / 2; cgs = 0; cgd = 0;
    } else if (vgst <= -phi / 2) {
        cgb = -vgst * cox / (2 * phi); cgs = 0; cgd = 0;
    } else if (vgst <= 0) {
        cgb = -vgst * cox / (2 * phi);
        cgs = vgst * cox / (1.5 * phi) + cox / 3;
        const double vds = vgs - vgd;
        if (vds >= vdsat) {
            cgd = 0;
        } else {
            const double vddif = 2.0 * vdsat - vds, vddif1 = vdsat - vds, vddif2 = vddif * vddif;
            cgd = cgs * (1.0 - vdsat * vdsat / vddif2);
            cgs = cgs * (1.0 - vddif1 * vddif1 / vddif2);
        }
    } else {
        const double vds = vgs - vgd;
        if (vdsat <= vds) {
            cgs = cox / 3; cgd = 0; cgb = 0;
        } else {
            const double vddif = 2.0 * vdsat - vds, vddif1 = vdsat - vds, vddif2 = vddif * vddif;
            cgd = cox * (1.0 - vdsat * vdsat / vddif2) / 3;
            cgs = cox * (1.0 - vddif1 * vddif1 / vddif2) / 3;
            cgb = 0;
        }
    }
}

}  // namespace

bool MosDevice::fourPin() const { return comp.type == "NMOS4" || comp.type == "PMOS4"; }

int MosDevice::internalNodeCount() const { return (comp.get("rd") > 0 ? 1 : 0) + (comp.get("rs") > 0 ? 1 : 0); }

void MosDevice::read() {
    s_ = comp.type == "PMOS" || comp.type == "PMOS4" ? -1.0 : 1.0;
    // At the circuit's temperature (ngspice mos1temp.c): KP falls as (T/TNOM)^1.5, PHI and the built-in voltage
    // follow the band gap, the bulk junctions as SPICE's junction rule.
    const double tnom = comp.get("tnom") + kCtoK, ratio = temp / tnom, vt = this->vt(), vtnom = kKoverQ * tnom;
    const double eg = detail::bandGap(temp), eg1 = detail::bandGap(tnom), phi = comp.get("phi");
    const double w = comp.get("w"), leff = comp.get("l") - 2.0 * comp.get("ld");
    beta_ = comp.get("kp") / (ratio * std::sqrt(ratio)) * w / leff;
    lambda_ = comp.get("lambda");
    gamma_ = comp.get("gamma");
    phi_ = temp / kRefTemp * (phi - detail::potentialShift(tnom)) / (tnom / kRefTemp) + detail::potentialShift(temp);
    // type * tVbi: von = vbi_ + gamma sarg (vto is the PMOS's negative value)
    vbi_ = s_ * comp.get("vth") - gamma_ * std::sqrt(phi) + s_ * 0.5 * (eg1 - eg) + 0.5 * (phi_ - phi);
    grd_ = comp.get("rd") > 0 ? 1.0 / comp.get("rd") : 0.0;
    grs_ = comp.get("rs") > 0 ? 1.0 / comp.get("rs") : 0.0;
    is_ = comp.get("is") * std::exp(-eg / vt + eg1 / vtnom);
    mj_ = comp.get("mj");
    mjsw_ = comp.get("mjsw");
    const detail::JunctionAtT bottom = detail::junctionAt(comp.get("pb"), 1.0, mj_, tnom, temp);
    const detail::JunctionAtT side = detail::junctionAt(comp.get("pb"), 1.0, mjsw_, tnom, temp);
    pb_ = bottom.pot;
    fc_ = comp.get("fc");
    czbd_ = (comp.get("cbd") > 0 ? comp.get("cbd") : comp.get("cj") * comp.get("ad")) * bottom.cap;
    czbs_ = (comp.get("cbs") > 0 ? comp.get("cbs") : comp.get("cj") * comp.get("as")) * bottom.cap;
    czbdsw_ = comp.get("cjsw") * comp.get("pd") * side.cap;
    czbssw_ = comp.get("cjsw") * comp.get("ps") * side.cap;
    cgso_ = comp.get("cgso") * w;
    cgdo_ = comp.get("cgdo") * w;
    cgbo_ = comp.get("cgbo") * leff;
    cox_ = comp.get("tox") > 0 ? kEpsOx / comp.get("tox") * w * leff : 0.0;
    charged_ = czbd_ > 0 || czbs_ > 0 || czbdsw_ > 0 || czbssw_ > 0 || cgso_ > 0 || cgdo_ > 0 || cgbo_ > 0 || cox_ > 0;
    vcrit_ = vt * std::log(vt / (std::sqrt(2.0) * std::max(is_, 1e-300)));
}

void MosDevice::setup(Setup& s) {
    size_t next = 0;
    ip_[0] = comp.get("rd") > 0 ? inner[next++] : pins[0];
    ip_[1] = pins[1];
    ip_[2] = comp.get("rs") > 0 ? inner[next++] : pins[2];
    ip_[3] = fourPin() ? pins[3] : pins[2];   // a three-pin MOSFET has its bulk on the source pin, outside RS
    for (int k = 0; k < 4; ++k)
        for (int q = 0; q < 4; ++q) slots_[k][q] = s.slot(ip_[k], ip_[q]);
    if (ip_[0] != pins[0]) rd_ = detail::twoTermSlots(s, pins[0], ip_[0]);
    if (ip_[2] != pins[2]) rs_ = detail::twoTermSlots(s, pins[2], ip_[2]);
    q_ = s.states(16);
}

void MosDevice::voltages(const double* x, double j[3]) const {
    auto v = [x](int u) { return u < 0 ? 0.0 : x[u]; };
    j[0] = s_ * (v(ip_[1]) - v(ip_[2]));   // vgs
    j[1] = s_ * (v(ip_[0]) - v(ip_[2]));   // vds
    j[2] = s_ * (v(ip_[3]) - v(ip_[2]));   // vbs
}

void MosDevice::channel(const double j[3], Eval& e) const {
    const bool normal = j[1] >= 0;
    const double vgs = normal ? j[0] : j[0] - j[1], vds = normal ? j[1] : -j[1], vbs = normal ? j[2] : j[2] - j[1];
    double sarg;
    if (vbs <= 0) {
        sarg = std::sqrt(phi_ - vbs);
    } else {
        sarg = std::sqrt(phi_);
        sarg = std::max(0.0, sarg - vbs / (sarg + sarg));
    }
    const double von = vbi_ + gamma_ * sarg;
    const double vgst = vgs - von;
    e.von = von;
    e.vdsat = std::max(vgst, 0.0);
    const double arg = sarg <= 0 ? 0.0 : gamma_ / (sarg + sarg);
    double id = 0, gm = 0, gds = 0, gmbs = 0;
    if (vgst > 0) {
        const double betap = beta_ * (1.0 + lambda_ * vds);
        if (vgst <= vds) {   // saturation
            id = betap * vgst * vgst * 0.5;
            gm = betap * vgst;
            gds = lambda_ * beta_ * vgst * vgst * 0.5;
        } else {   // linear
            id = betap * vds * (vgst - 0.5 * vds);
            gm = betap * vds;
            gds = betap * (vgst - vds) + lambda_ * beta_ * vds * (vgst - 0.5 * vds);
        }
        gmbs = gm * arg;
    }
    if (normal) {
        e.id = id;
        e.dId[0] = gm; e.dId[1] = gds; e.dId[2] = gmbs;
    } else {   // the current runs from source to drain; vgs' = vgs - vds, vds' = -vds, vbs' = vbs - vds
        e.id = -id;
        e.dId[0] = -gm; e.dId[1] = gm + gds + gmbs; e.dId[2] = -gmbs;
    }
    e.normal = normal;
}

void MosDevice::load(Load& l) {
    double j[3];
    voltages(l.x, j);
    // Limit the bulk junctions as SPICE does: vbs in normal mode, vbd when drain and source have swapped.
    const double vbsOld = l.now[q_ + 2], vbdOld = vbsOld - l.now[q_ + 1];
    if (j[1] >= 0) {
        j[2] = detail::limitJunction(j[2], vbsOld, vt(), vcrit_, l.limited);
    } else {
        const double vbd = detail::limitJunction(j[2] - j[1], vbdOld, vt(), vcrit_, l.limited);
        j[2] = vbd + j[1];
    }
    for (int m = 0; m < 3; ++m) l.now[q_ + m] = j[m];
    Eval e;
    channel(j, e);
    // Into d', g, s', b (device polarity), with the slopes by vgs, vds, vbs.
    double i[4] = { e.id, 0, -e.id, 0 };
    double g[4][3] = { { e.dId[0], e.dId[1], e.dId[2] }, { 0, 0, 0 }, { -e.dId[0], -e.dId[1], -e.dId[2] }, { 0, 0, 0 } };
    const double vbd = j[2] - j[1];
    double ibd, gbd, ibs, gbs;
    bulkDiode(vbd, is_, vt(), ibd, gbd);
    bulkDiode(j[2], is_, vt(), ibs, gbs);
    // bulk-drain: into b, out of d'; d vbd = d vbs - d vds
    i[3] += ibd; i[0] -= ibd;
    g[3][2] += gbd; g[3][1] -= gbd; g[0][2] -= gbd; g[0][1] += gbd;
    i[3] += ibs; i[2] -= ibs;
    g[3][2] += gbs; g[2][2] -= gbs;
    if (charged_ && l.pass->mode == Pass::Mode::Transient) {
        const double ag = l.ag();
        double q = 0, c = 0;
        bulkCharge(vbd, czbd_, czbdsw_, pb_, mj_, mjsw_, fc_, q, c);
        l.now[q_ + 3] = q;
        const double iqbd = l.integrate(q_ + 3);
        i[3] += iqbd; i[0] -= iqbd;
        g[3][2] += ag * c; g[3][1] -= ag * c; g[0][2] -= ag * c; g[0][1] += ag * c;
        q = 0; c = 0;
        bulkCharge(j[2], czbs_, czbssw_, pb_, mj_, mjsw_, fc_, q, c);
        l.now[q_ + 5] = q;
        const double iqbs = l.integrate(q_ + 5);
        i[3] += iqbs; i[2] -= iqbs;
        g[3][2] += ag * c; g[2][2] -= ag * c;
        // The gate: Meyer (half values in the state, two time points added) plus the overlaps.
        double hgs = 0, hgd = 0, hgb = 0;
        if (cox_ > 0) {
            if (e.normal) meyer(j[0], j[0] - j[1], e.von, e.vdsat, phi_, cox_, hgs, hgd, hgb);
            else meyer(j[0] - j[1], j[0], e.von, e.vdsat, phi_, cox_, hgd, hgs, hgb);
        }
        l.now[q_ + 7] = hgs; l.now[q_ + 8] = hgd; l.now[q_ + 9] = hgb;
        const double vgs = j[0], vgd = j[0] - j[1], vgb = j[0] - j[2];
        const double pvgs = l.prev[q_], pvgd = l.prev[q_] - l.prev[q_ + 1], pvgb = l.prev[q_] - l.prev[q_ + 2];
        const double cgs = hgs + l.prev[q_ + 7] + cgso_, cgd = hgd + l.prev[q_ + 8] + cgdo_, cgb = hgb + l.prev[q_ + 9] + cgbo_;
        l.now[q_ + 10] = l.prev[q_ + 10] + (vgs - pvgs) * cgs;
        l.now[q_ + 12] = l.prev[q_ + 12] + (vgd - pvgd) * cgd;
        l.now[q_ + 14] = l.prev[q_ + 14] + (vgb - pvgb) * cgb;
        const double iqgs = l.integrate(q_ + 10), iqgd = l.integrate(q_ + 12), iqgb = l.integrate(q_ + 14);
        // into g; out of s' (gs), d' (gd), b (gb).  d vgd = d vgs - d vds, d vgb = d vgs - d vbs
        i[1] += iqgs + iqgd + iqgb; i[2] -= iqgs; i[0] -= iqgd; i[3] -= iqgb;
        const double a = ag * cgs, b = ag * cgd, c3 = ag * cgb;
        g[1][0] += a + b + c3; g[1][1] -= b; g[1][2] -= c3;
        g[2][0] -= a;
        g[0][0] -= b; g[0][1] += b;
        g[3][0] -= c3; g[3][2] += c3;
    }
    // Stamp: the companion conductances by the node coefficients of vgs, vds, vbs.
    const double coef[3][4] = { { 0, s_, -s_, 0 }, { s_, 0, -s_, 0 }, { 0, 0, -s_, s_ } };
    for (int k = 0; k < 4; ++k) {
        double ieq = s_ * i[k];
        for (int m = 0; m < 3; ++m) ieq -= s_ * g[k][m] * j[m];
        for (int q = 0; q < 4; ++q) {
            double gkq = 0;
            for (int m = 0; m < 3; ++m) gkq += s_ * g[k][m] * coef[m][q];
            if (gkq != 0) l.add(slots_[k][q], gkq);
        }
        l.rhsAdd(ip_[k], -ieq);
    }
    if (ip_[0] != pins[0]) detail::addTwoTerm(l, rd_, grd_);
    if (ip_[2] != pins[2]) detail::addTwoTerm(l, rs_, grs_);
}

double MosDevice::current(const Load& l) const {
    if (ip_[0] != pins[0]) return grd_ * (l.v(pins[0]) - l.v(ip_[0]));
    double j[3];
    voltages(l.x, j);
    Eval e;
    channel(j, e);
    double ibd, gbd;
    bulkDiode(j[2] - j[1], is_, vt(), ibd, gbd);
    double id = e.id - ibd;
    if (charged_ && l.pass->mode == Pass::Mode::Transient) id -= l.now[q_ + 4] + l.now[q_ + 13];   // the B-D and G-D charges
    return s_ * id;
}

void MosDevice::startTransient(double* prev, double* x, bool fromOperatingPoint) {
    (void) fromOperatingPoint;
    double j[3];
    voltages(x, j);
    Eval e;
    channel(j, e);
    for (int m = 0; m < 3; ++m) prev[q_ + m] = j[m];
    double q = 0, c = 0;
    bulkCharge(j[2] - j[1], czbd_, czbdsw_, pb_, mj_, mjsw_, fc_, q, c);
    prev[q_ + 3] = q; prev[q_ + 4] = 0;
    q = 0; c = 0;
    bulkCharge(j[2], czbs_, czbssw_, pb_, mj_, mjsw_, fc_, q, c);
    prev[q_ + 5] = q; prev[q_ + 6] = 0;
    double hgs = 0, hgd = 0, hgb = 0;
    if (cox_ > 0) {
        if (e.normal) meyer(j[0], j[0] - j[1], e.von, e.vdsat, phi_, cox_, hgs, hgd, hgb);
        else meyer(j[0] - j[1], j[0], e.von, e.vdsat, phi_, cox_, hgd, hgs, hgb);
    }
    prev[q_ + 7] = hgs; prev[q_ + 8] = hgd; prev[q_ + 9] = hgb;
    prev[q_ + 10] = j[0] * (2 * hgs + cgso_); prev[q_ + 11] = 0;   // as ngspice starts them: voltage times capacitance
    prev[q_ + 12] = (j[0] - j[1]) * (2 * hgd + cgdo_); prev[q_ + 13] = 0;
    prev[q_ + 14] = (j[0] - j[2]) * (2 * hgb + cgbo_); prev[q_ + 15] = 0;
}

void MosDevice::acCaps(const AcLoad& l, double j[3], Eval& e, double& cbd, double& cbs, double& cgs, double& cgd, double& cgb) const {
    voltages(l.x, j);
    channel(j, e);
    double q = 0;
    cbd = 0; cbs = 0;
    bulkCharge(j[2] - j[1], czbd_, czbdsw_, pb_, mj_, mjsw_, fc_, q, cbd);
    bulkCharge(j[2], czbs_, czbssw_, pb_, mj_, mjsw_, fc_, q, cbs);
    double hgs = 0, hgd = 0, hgb = 0;
    if (cox_ > 0) {
        if (e.normal) meyer(j[0], j[0] - j[1], e.von, e.vdsat, phi_, cox_, hgs, hgd, hgb);
        else meyer(j[0] - j[1], j[0], e.von, e.vdsat, phi_, cox_, hgd, hgs, hgb);
    }
    cgs = 2 * hgs + cgso_; cgd = 2 * hgd + cgdo_; cgb = 2 * hgb + cgbo_;
}

void MosDevice::loadAC(AcLoad& l) const {
    if (!charged_) return;
    double j[3], cbd, cbs, cgs, cgd, cgb;
    Eval e;
    acCaps(l, j, e, cbd, cbs, cgs, cgd, cgb);
    // Capacitances between terminals (d' 0, g 1, s' 2, b 3); the polarity does not matter for a capacitance.
    const std::pair<int, int> ends[5] = { { 3, 0 }, { 3, 2 }, { 1, 2 }, { 1, 0 }, { 1, 3 } };
    const double caps[5] = { cbd, cbs, cgs, cgd, cgb };
    for (int k = 0; k < 5; ++k) {
        if (caps[k] == 0) continue;
        const std::complex<double> y(0.0, l.omega * caps[k]);
        const int a = ends[k].first, b = ends[k].second;
        l.add(slots_[a][a], y); l.add(slots_[b][b], y); l.add(slots_[a][b], -y); l.add(slots_[b][a], -y);
    }
}

std::complex<double> MosDevice::currentAC(const AcLoad& l, const std::complex<double>* xac) const {
    if (ip_[0] != pins[0]) return grd_ * (detail::acV(xac, pins[0]) - detail::acV(xac, ip_[0]));
    double j[3], cbd = 0, cbs = 0, cgs = 0, cgd = 0, cgb = 0;
    Eval e;
    acCaps(l, j, e, cbd, cbs, cgs, cgd, cgb);
    double ibd, gbd;
    bulkDiode(j[2] - j[1], is_, vt(), ibd, gbd);
    auto v = [xac](int u) { return detail::acV(xac, u); };
    const std::complex<double> vd = v(ip_[0]), vg = v(ip_[1]), vs = v(ip_[2]), vb = v(ip_[3]);
    const std::complex<double> dvgs = vg - vs, dvds = vd - vs, dvbs = vb - vs, w(0.0, l.omega);
    // The channel and the drain junction (the polarity cancels: s * g * s), and the capacitive currents into d'.
    std::complex<double> id = e.dId[0] * dvgs + e.dId[1] * dvds + e.dId[2] * dvbs - gbd * (vb - vd);
    if (charged_) id += w * (cbd * (vd - vb) + cgd * (vd - vg));
    return id;
}

}  // namespace ohm::sim
