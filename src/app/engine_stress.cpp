// src/app/engine_stress.cpp - Real mode's magic smoke: every rated part's load against its rating (lib/Real parts.ini),
// averaged over about half a screen; a part at its burning point for a whole screen burns out and opens.
#include "engine_internal.h"

#include <cmath>

namespace ohm {

namespace {

/// The parameters that make a burnt part an open circuit; the type keeps its pins, so the simulator only updates it.
Component burntOf(const Component& c) {
    Component b = c;
    if (c.type == "R") b.set("value", 1e12);
    else if (c.type == "C") b.set("value", 1e-18);
    else if (c.type == "D") b.set("is", 1e-30).set("bv", 0).set("rs", 1e12);   // the series resistance opens it
    else if (c.type == "NPN" || c.type == "PNP") b.set("is", 1e-30).set("rc", 1e12).set("re", 1e12);
    else if (c.type == "NMOS" || c.type == "PMOS") b.set("kp", 1e-20).set("rd", 1e12).set("rs", 1e12);
    return b;
}

char kindOf(const std::string& type) {
    if (type == "NPN" || type == "PNP") return 'Q';
    if (type == "NMOS" || type == "PMOS") return 'M';
    return type.empty() ? '?' : type[0];
}

}  // namespace

void Engine::Impl::rateParts() {
    rated.clear();
    events.clear();
    if (realKinds.empty()) return;
    for (const Component& c : components) {
        if (c.id.find('#') != std::string::npos || c.nodes.size() < 2) continue;   // a real part's own parts
        const RealKind* k = realKindOf(c, realKinds);
        if (k == nullptr) continue;
        std::map<std::string, double> v;
        try {
            v = realValues(*k, c);
        } catch (const CircuitError&) {
            continue;   // the restart reported it already
        }
        const auto num = [&](const char* key) {
            const auto it = v.find(key);
            return it == v.end() ? 0.0 : it->second;
        };
        Rated r;
        r.kind = kindOf(c.type);
        r.nodes = c.nodes;
        r.original = c;
        r.s.id = c.id;
        r.ratingP = num("power");
        r.ratingI = num(c.type == "L" ? "isat" : "amps");
        r.ratingV = num("volts");
        r.rth = num("rth");
        if (r.ratingP <= 0 && r.ratingI <= 0 && r.ratingV <= 0 && r.rth <= 0) continue;
        r.s.canBurn = r.kind != 'L' && r.kind != 'V';
        r.tau = num("tau");
        r.tmax = num("tmax");
        r.s.heats = r.rth > 0;
        r.s.temp = r.s.ambient = r.tempSet = net.circuit.temp;
        rated.push_back(std::move(r));
    }
}

void Engine::Impl::heat(Rated& r, double power) {
    // The part warms towards rth x power above the air with its thermal time constant.  Real ones take seconds, which
    // the live view (a screen in 2 s) would hardly show at a fast time base: the time constant is at most two screens,
    // so the warming is seen at any time base and the temperature it settles at is the real one.
    const double tauEff = std::max(sliceW, std::min(r.tau > 0 ? r.tau : 1.0, 20.0 * spDiv));
    r.s.temp += std::min(1.0, sliceW / tauEff) * (r.s.ambient + r.rth * power - r.s.temp);
    if (std::abs(r.s.temp - r.tempSet) < 0.02) return;   // the models are read again only when it has moved
    r.tempSet = r.s.temp;
    try {
        sim->setTemperature(r.s.id, r.s.temp);
        if (!ghosts.empty()) ghostTemps.emplace_back(r.s.id, r.s.temp);   // the builds share the heat, near enough (between chunks)
    } catch (const CircuitError&) {
    }
}

void Engine::Impl::rate() {
    const double tau = 5.0 * spDiv;              // averages over about half a screen
    const double a = std::min(1.0, sliceW / tau);
    const double screen = 10.0 * spDiv;
    for (Rated& r : rated) {
        if (r.s.burnt) continue;
        double i = 0, vd = 0;
        try {
            i = sim->current(r.s.id);
            const std::string& hi = r.nodes[0];
            const std::string& lo = r.kind == 'Q' || r.kind == 'M' ? r.nodes[2] : r.nodes[1];   // C-E, D-S
            vd = sim->voltage(hi) - sim->voltage(lo);
        } catch (const CircuitError&) {
            continue;
        }
        r.avgP += a * (std::abs(vd * i) - r.avgP);
        r.avgI += a * (std::abs(i) - r.avgI);
        r.peakV = std::max(std::abs(vd), r.peakV * (1.0 - a));
        r.peakI = std::max(std::abs(i), r.peakI * (1.0 - a));
        if (r.s.heats) heat(r, std::abs(vd * i));
        // The quantity nearest its limit: power and current on average (heat), a capacitor's voltage and an
        // inductor's current at their peak (breakdown, saturation).
        PartStress& s = r.s;
        s.ratio = 0;
        const auto consider = [&](const char* what, double value, double rating, double burnAt) {
            if (rating <= 0 || value / rating <= s.ratio) return;
            s.what = what;
            s.value = value;
            s.rating = rating;
            s.ratio = value / rating;
            s.burnAt = burnAt;
        };
        consider("power", r.avgP, r.ratingP, 2);
        consider("voltage", r.peakV, r.ratingV, 1.5);
        consider("current", r.kind == 'L' ? r.peakI : r.avgI, r.ratingI, 2);
        if (s.ratio >= 1 && !r.noted) {
            r.noted = true;
            events.push_back(s);
        }
        if (!s.canBurn) continue;
        r.over = s.ratio >= s.burnAt ? r.over + sliceW : 0;
        const bool cooked = r.s.heats && r.tmax > 0 && r.s.temp > r.tmax;   // too hot to survive, whatever its rating
        if (cooked) {
            s.what = "temperature";
            s.value = r.s.temp;
            s.rating = r.tmax;
        }
        if (r.over < screen && !cooked) continue;
        s.burnt = true;
        updateOne(*this, burntOf(r.original));
        events.push_back(s);
    }
}

std::vector<PartStress> Engine::stress() const {
    const Hold hold(*this);
    std::vector<PartStress> out;
    for (const Impl::Rated& r : p->rated) {
        if (r.s.id.compare(0, p->prefix.size(), p->prefix) != 0) continue;   // on another sheet
        out.push_back(r.s);
        out.back().id = r.s.id.substr(p->prefix.size());
    }
    return out;
}

const PartStress* Engine::stressOf(const std::string& part) const {   // the caller holds the engine while it reads it
    const Hold hold(*this);
    for (const Impl::Rated& r : p->rated)
        if (r.s.id == p->prefix + part) return &r.s;
    return nullptr;
}

void Engine::replace(const std::string& part) {
    const Hold hold(*this);
    Impl& I = *p;
    for (Impl::Rated& r : I.rated) {
        if (r.s.id != I.prefix + part || !r.s.burnt) continue;
        Impl::updateOne(I, r.original);
        r.s.burnt = false;
        r.over = r.avgP = r.avgI = r.peakV = r.peakI = 0;
        r.noted = false;
        r.s.temp = r.s.ambient;   // a new one is cold
        r.tempSet = r.s.ambient + 1;
        I.heat(r, 0);
        r.s.ratio = 0;
    }
}

std::vector<PartStress> Engine::takeStressEvents() {
    const Hold hold(*this);
    std::vector<PartStress> out = std::move(p->events);
    p->events.clear();
    for (PartStress& s : out)
        if (s.id.compare(0, p->prefix.size(), p->prefix) == 0) s.id = s.id.substr(p->prefix.size());
    return out;
}

}  // namespace ohm
