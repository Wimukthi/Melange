// src/core/sim_noise.cpp - the noise analysis: the noise currents of the devices (as ngspice's *noi.c: thermal 4kT/R,
// channel thermal 4kT (2/3) gm, shot 2qI, flicker KF |I|^AF / f), and the analysis that adds up their power at the
// output, refers it to the input and integrates it over the band.
#include "sim_analysis.h"
#include "sim_devices.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>

namespace ohm {
namespace sim {
namespace {

double at(const double* x, int u) { return u < 0 ? 0.0 : x[u]; }

/// Thermal noise of a conductance g at t kelvin.
double thermal(double t, double g) { return 4.0 * kBoltz * t * std::fabs(g); }

/// Flicker noise KF |i|^AF / f; nothing when KF is 0.
double flicker(const Component& c, double i, double f) {
    const double kf = c.get("kf");
    return kf > 0 ? kf * std::pow(std::max(std::fabs(i), 1e-38), c.get("af")) / f : 0.0;
}

void add(std::vector<NoiseSource>& out, int a, int b, double psd) {
    if (psd > 0 && a != b) out.push_back({ a, b, psd });
}

}  // namespace

void ResistorDevice::noise(const double*, double, std::vector<NoiseSource>& out) const { add(out, pins[0], pins[1], thermal(temp, g_)); }

void SwitchDevice::noise(const double*, double, std::vector<NoiseSource>& out) const { add(out, pins[0], pins[1], thermal(temp, g_)); }

void DiodeDevice::noise(const double* x, double f, std::vector<NoiseSource>& out) const {
    double i = 0, g = 0;
    junction(at(x, junctionNode()) - at(x, pins[1]), i, g);
    if (!inner.empty()) add(out, pins[0], inner[0], thermal(temp, grs_));
    add(out, junctionNode(), pins[1], 2.0 * kCharge * std::fabs(i));
    add(out, junctionNode(), pins[1], flicker(comp, i, f));
}

void BjtDevice::noise(const double* x, double f, std::vector<NoiseSource>& out) const {
    double j[2];
    junctions(x, j);
    Eval e;
    evaluate(j[0], j[1], false, e);
    add(out, pins[0], ip_[0], thermal(temp, grc_));
    if (ip_[1] != pins[1]) add(out, pins[1], ip_[1], thermal(temp, e.gx));
    add(out, pins[2], ip_[2], thermal(temp, gre_));
    add(out, ip_[0], ip_[2], 2.0 * kCharge * std::fabs(e.i[0]));
    add(out, ip_[1], ip_[2], 2.0 * kCharge * std::fabs(e.i[1]));
    add(out, ip_[1], ip_[2], flicker(comp, e.i[1], f));
}

void MosDevice::noise(const double* x, double f, std::vector<NoiseSource>& out) const {
    double j[3];
    voltages(x, j);
    Eval e;
    channel(j, e);
    add(out, pins[0], ip_[0], thermal(temp, grd_));
    add(out, pins[2], ip_[2], thermal(temp, grs_));
    add(out, ip_[0], ip_[2], thermal(temp, 2.0 / 3.0 * e.dId[0]));
    if (cox_ > 0 && comp.get("kf") > 0) {
        // KF gm^2 / (f^AF Cox' W Leff), cox_ being Cox' W Leff: what ngspice 47's level 1 gives (its NLEV 2 form), checked
        // against W, L, TOX, KP, LAMBDA, AF and the frequency in tests/reference/noise_mos*.cir
        const double gm = e.dId[0];
        add(out, ip_[0], ip_[2], comp.get("kf") * gm * gm / (std::pow(f, comp.get("af")) * cox_));
    }
}

void JfetDevice::noise(const double* x, double f, std::vector<NoiseSource>& out) const {
    double j[2], id = 0, dVgs = 0, dVgd = 0;
    voltages(x, j);
    drain(j[0], j[1], id, dVgs, dVgd);
    add(out, pins[0], ip_[0], thermal(temp, grd_));
    add(out, pins[2], ip_[2], thermal(temp, grs_));
    add(out, ip_[0], ip_[2], thermal(temp, 2.0 / 3.0 * (dVgs + dVgd)));   // gm of the conducting direction
    add(out, ip_[0], ip_[2], flicker(comp, id, f));
}

namespace {

/// ngspice's Nintegrate: the integral from the last frequency to this one of a density that follows a power law
/// through the last density and this one, given by their logarithms.
double powerLaw(double dens, double lnDens, double lnLast, double f, double lastF) {
    const double lnF = std::log(f), lnLastF = std::log(lastF);
    double e = (lnDens - lnLast) / (lnF - lnLastF);
    if (std::fabs(e) < 1e-10) return dens * (f - lastF);   // ngspice's N_INTFTHRESH
    const double a = std::exp(lnDens - e * lnF);
    e += 1.0;
    if (std::fabs(e) < 1e-10) return a * (lnF - lnLastF);   // N_INTUSELOG
    return a * (std::exp(e * lnF) - std::exp(e * lnLastF)) / e;
}

double lnOf(double v) { return std::log(std::max(v, 1e-38)); }

}  // namespace

Dataset runNoise(System& s, const Analysis& a, const RunControl& control) {
    const std::vector<double> freqs = sweepValues(a.sweep);
    if (freqs.empty() || !(freqs.front() > 0)) throw CircuitError("The noise analysis needs frequencies above 0");
    const Device& src = *s.devices[static_cast<size_t>(s.deviceIndex.at(a.source))];
    const int out = s.nodeIndex.at(a.output), ref = a.outputRef.empty() ? -1 : s.nodeIndex.at(a.outputRef);
    std::vector<double> x(static_cast<size_t>(s.dim()), 0.0);
    operatingPoint(s, x);

    Dataset d;
    d.type = Analysis::Type::Noise;
    d.xName = "frequency";
    d.xUnit = "Hz";
    d.x = freqs;
    const char* inUnit = src.comp.type == "I" ? "A/sqrt(Hz)" : "V/sqrt(Hz)";
    std::vector<double> onoise2(freqs.size()), inoise2(freqs.size());
    std::map<std::string, std::vector<double>> parts;   // each part's output noise power
    SparseLU<std::complex<double>> lu(s.pattern());
    std::vector<std::complex<double>> rhs(static_cast<size_t>(s.dim()));
    std::vector<NoiseSource> sources;
    std::vector<double> lastDens;   // each source's output density at the last frequency
    double totalOut = 0, totalIn = 0;
    auto outOf = [&](const std::vector<std::complex<double>>& y) {
        const std::complex<double> zero(0.0, 0.0);
        return (out >= 0 ? y[static_cast<size_t>(out)] : zero) - (ref >= 0 ? y[static_cast<size_t>(ref)] : zero);
    };
    for (size_t k = 0; k < freqs.size(); ++k) {
        if (control.cancel && control.cancel->load()) throw Cancelled();
        if (control.progress) control.progress->store(static_cast<double>(k) / static_cast<double>(freqs.size()));
        acFactor(s, lu, src, x, freqs[k]);
        std::fill(rhs.begin(), rhs.end(), std::complex<double>(0.0, 0.0));
        src.exciteAC(rhs.data());
        lu.solve(rhs);
        const double gain2 = std::norm(outOf(rhs));
        std::map<std::pair<int, int>, double> z2;   // |transimpedance|^2 by node pair, solved once per frequency
        const double gainSqInv = gain2 > 0 ? 1.0 / gain2 : 0.0;
        size_t n = 0;   // the sources come in the same order at every frequency
        for (const std::unique_ptr<Device>& dev : s.devices) {
            sources.clear();
            dev->noise(x.data(), freqs[k], sources);
            if (sources.empty()) continue;
            double p = 0;
            for (const NoiseSource& ns : sources) {
                const auto key = std::make_pair(ns.a, ns.b);
                auto it = z2.find(key);
                if (it == z2.end()) {
                    std::fill(rhs.begin(), rhs.end(), std::complex<double>(0.0, 0.0));
                    if (ns.a >= 0) rhs[static_cast<size_t>(ns.a)] += 1.0;
                    if (ns.b >= 0) rhs[static_cast<size_t>(ns.b)] -= 1.0;
                    lu.solve(rhs);
                    it = z2.emplace(key, std::norm(outOf(rhs))).first;
                }
                const double dens = it->second * ns.psd;
                p += dens;
                // ngspice integrates every source on its own, from the last frequency; the input-referred one with the
                // power law of the output density times this frequency's 1 / gain^2
                if (n >= lastDens.size()) lastDens.resize(n + 1, 0.0);
                if (k > 0) {
                    totalOut += powerLaw(dens, lnOf(dens), lnOf(lastDens[n]), freqs[k], freqs[k - 1]);
                    if (gainSqInv > 0)
                        totalIn += powerLaw(dens * gainSqInv, lnOf(dens) + std::log(gainSqInv), lnOf(lastDens[n]) + std::log(gainSqInv), freqs[k], freqs[k - 1]);
                }
                lastDens[n++] = dens;
            }
            std::vector<double>& v = parts[dev->comp.id];
            v.resize(freqs.size());
            v[k] = p;
            onoise2[k] += p;
        }
        inoise2[k] = gain2 > 0 ? onoise2[k] / gain2 : 0.0;
    }
    auto signal = [&](const std::string& name, const char* unit, const std::vector<double>& power) {
        Signal sg;
        sg.name = name;
        sg.unit = unit;
        for (double p : power) sg.re.push_back(std::sqrt(p));
        d.signals.push_back(std::move(sg));
    };
    signal("onoise", "V/sqrt(Hz)", onoise2);
    signal("inoise", inUnit, inoise2);
    for (const auto& [id, power] : parts) signal("onoise(" + id + ")", "V/sqrt(Hz)", power);
    std::sort(d.signals.begin(), d.signals.end(), [](const Signal& p, const Signal& q) { return p.name < q.name; });
    d.totals = { { "inoise_total", std::sqrt(totalIn) }, { "onoise_total", std::sqrt(totalOut) } };
    return d;
}

}  // namespace sim
}  // namespace ohm
