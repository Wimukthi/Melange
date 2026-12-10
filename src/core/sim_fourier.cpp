// src/core/sim_fourier.cpp - fourier.h: ngspice's .four (a direct transform of one period sampled on an even grid),
// a radix-2 FFT with the usual windows, and the distortion figures of a spectrum.
#include "fourier.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <numbers>

namespace ohm {
namespace {

constexpr double kPi = std::numbers::pi;

/// y at t by linear interpolation in the sorted x; the ends hold.
double interp(const std::vector<double>& x, const std::vector<double>& y, double t) {
    const auto it = std::lower_bound(x.begin(), x.end(), t);
    if (it == x.begin()) return y.front();
    if (it == x.end()) return y.back();
    const size_t k = static_cast<size_t>(it - x.begin());
    const double f = (t - x[k - 1]) / (x[k] - x[k - 1]);
    return y[k - 1] + f * (y[k] - y[k - 1]);
}

std::string sigName(const MeasureSignal& s) {
    if (s.current) return "I(" + s.a + ")";
    return s.b.empty() ? "V(" + s.a + ")" : "V(" + s.a + "," + s.b + ")";
}

const Signal& need(const Dataset& d, const std::string& name) {
    const Signal* s = d.find(name);
    if (s == nullptr) throw CircuitError(".four: the result has no " + name);
    return *s;
}

void fft(std::vector<std::complex<double>>& a) {   // in place, a.size() a power of two
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const std::complex<double> w = std::polar(1.0, -2 * kPi / static_cast<double>(len));
        for (size_t i = 0; i < n; i += len) {
            std::complex<double> wk(1.0, 0.0);
            for (size_t k = 0; k < len / 2; ++k, wk *= w) {
                const std::complex<double> u = a[i + k], v = a[i + k + len / 2] * wk;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
            }
        }
    }
}

double windowAt(Window w, size_t n, size_t count) {
    const double p = 2 * kPi * static_cast<double>(n) / static_cast<double>(count);
    switch (w) {
        case Window::Rect: return 1.0;
        case Window::Hann: return 0.5 - 0.5 * std::cos(p);
        case Window::Hamming: return 0.54 - 0.46 * std::cos(p);
        case Window::Blackman: return 0.42 - 0.5 * std::cos(p) + 0.08 * std::cos(2 * p);
        case Window::BlackmanHarris: return 0.35875 - 0.48829 * std::cos(p) + 0.14128 * std::cos(2 * p) - 0.01168 * std::cos(3 * p);
        case Window::FlatTop:
            return 0.21557895 - 0.41663158 * std::cos(p) + 0.277263158 * std::cos(2 * p) - 0.083578947 * std::cos(3 * p) + 0.006947368 * std::cos(4 * p);
    }
    return 1.0;
}

}  // namespace

FourierResult fourier(const std::vector<double>& x, const std::vector<double>& y, double f0, int harmonics, int grid, int periods) {
    if (!(f0 > 0)) throw CircuitError(".four: the fundamental must be above 0 Hz");
    if (harmonics < 2 || grid < 2 * harmonics || periods < 1) throw CircuitError(".four: at least 2 harmonics, and a grid of at least twice as many points");
    if (x.size() < 2 || x.size() != y.size()) throw CircuitError(".four: the result has too few points");
    const double span = periods / f0, end = x.back(), start = end - span;
    if (start < x.front() - 1e-12 * span) throw CircuitError(".four: the result is shorter than " + std::to_string(periods) + " period(s) of the fundamental");
    const size_t n = static_cast<size_t>(grid);
    std::vector<double> s(static_cast<size_t>(harmonics), 0.0), c(static_cast<size_t>(harmonics), 0.0);
    for (size_t i = 0; i < n; ++i) {
        const double v = interp(x, y, start + span * static_cast<double>(i) / static_cast<double>(n));
        for (size_t j = 0; j < s.size(); ++j) {
            const double a = 2 * kPi * static_cast<double>(j) * static_cast<double>(i) / static_cast<double>(n);
            s[j] += v * std::sin(a);
            c[j] += v * std::cos(a);
        }
    }
    FourierResult r;
    r.f0 = f0;
    for (size_t j = 0; j < s.size(); ++j) {
        FourierHarmonic h;
        h.freq = f0 * static_cast<double>(j);
        // ngspice's harmonic j of the grid is j / periods of the fundamental; with one period they are the same
        h.mag = j == 0 ? c[0] / static_cast<double>(n) : std::hypot(s[j], c[j]) * 2 / static_cast<double>(n);
        h.phaseDeg = j == 0 ? 0.0 : std::atan2(c[j], s[j]) * 180 / kPi;
        r.harmonics.push_back(h);
    }
    double sum = 0;
    for (size_t j = 1; j < r.harmonics.size(); ++j) {
        FourierHarmonic& h = r.harmonics[j];
        h.normMag = r.harmonics[1].mag > 0 ? h.mag / r.harmonics[1].mag : 0.0;
        h.normPhaseDeg = h.phaseDeg - r.harmonics[1].phaseDeg;
        if (j >= 2) sum += h.normMag * h.normMag;
    }
    r.thdPercent = std::sqrt(sum) * 100;
    return r;
}

std::vector<std::string> fourierSignals(const FourierRequest& r) {
    std::vector<std::string> out;
    for (const MeasureSignal& s : r.signals) {
        if (s.current) out.push_back("I(" + s.a + ")");
        else {
            out.push_back("V(" + s.a + ")");
            if (!s.b.empty() && s.b != "0") out.push_back("V(" + s.b + ")");
        }
    }
    return out;
}

std::vector<FourierResult> fourierAll(const FourierRequest& r, const Dataset& d) {
    if (d.type != Analysis::Type::Tran) throw CircuitError(".four needs a transient result");
    std::vector<FourierResult> out;
    for (const MeasureSignal& sg : r.signals) {
        std::vector<double> y = need(d, sg.current ? "I(" + sg.a + ")" : "V(" + sg.a + ")").re;
        if (!sg.current && !sg.b.empty() && sg.b != "0") {
            const Signal& b = need(d, "V(" + sg.b + ")");
            for (size_t k = 0; k < y.size(); ++k) y[k] -= b.re[k];
        }
        FourierResult f = fourier(d.x, y, r.f0, r.harmonics, r.grid, r.periods);
        f.signal = sigName(sg);
        out.push_back(std::move(f));
    }
    return out;
}

std::string fourierTable(const FourierResult& f) {
    char line[200];
    std::string out = "Fourier analysis for " + f.signal + ":\n";
    std::snprintf(line, sizeof line, "  No. Harmonics: %zu, THD: %g %%\n\nHarmonic Frequency   Magnitude   Phase       Norm. Mag   Norm. Phase\n",
                  f.harmonics.size(), f.thdPercent);
    out += line;
    for (size_t j = 0; j < f.harmonics.size(); ++j) {
        const FourierHarmonic& h = f.harmonics[j];
        std::snprintf(line, sizeof line, " %-7zu %-11g %-11g %-11g %-11g %-11g\n", j, h.freq, h.mag, h.phaseDeg, h.normMag, h.normPhaseDeg);
        out += line;
    }
    return out;
}

int windowLobe(Window w) {
    switch (w) {
        case Window::Rect: return 1;
        case Window::Hann:
        case Window::Hamming: return 2;
        case Window::Blackman: return 3;
        case Window::BlackmanHarris: return 4;
        case Window::FlatTop: return 5;
    }
    return 2;
}

Spectrum spectrum(const std::vector<double>& x, const std::vector<double>& y, double from, double to, Window window, int points) {
    if (x.size() < 2 || x.size() != y.size()) throw CircuitError("The spectrum needs a result with at least 2 points");
    if (!(to > from)) throw CircuitError("The spectrum needs a range with an end after its start");
    size_t n = 8;
    if (points > 0) {
        if (points < 8 || (points & (points - 1)) != 0 || points > (1 << 24)) throw CircuitError("The spectrum's points must be a power of two from 8 to 16,777,216");
        n = static_cast<size_t>(points);
    } else {
        const size_t inRange = static_cast<size_t>(std::upper_bound(x.begin(), x.end(), to) - std::lower_bound(x.begin(), x.end(), from));
        while (n < inRange && n < (size_t{ 1 } << 24)) n <<= 1;
    }
    std::vector<std::complex<double>> a(n);
    double sumW = 0, sumW2 = 0;
    for (size_t i = 0; i < n; ++i) {
        const double w = windowAt(window, i, n);
        sumW += w;
        sumW2 += w * w;
        a[i] = w * interp(x, y, from + (to - from) * static_cast<double>(i) / static_cast<double>(n));
    }
    fft(a);
    Spectrum s;
    s.window = window;
    s.binWidth = 1.0 / (to - from);
    const double dn = static_cast<double>(n), cg = sumW / dn, enbw = dn * sumW2 / (sumW * sumW);
    for (size_t k = 0; k <= n / 2; ++k) {
        const double side = k == 0 || k == n / 2 ? 1.0 : 2.0;   // the negative frequencies fold onto the positive ones
        s.freq.push_back(static_cast<double>(k) * s.binWidth);
        s.mag.push_back(std::abs(a[k]) * side / (dn * cg));
        s.phaseDeg.push_back(std::atan2(a[k].real(), -a[k].imag()) * 180 / kPi);
        s.power.push_back(std::norm(a[k]) * side / (dn * dn * cg * cg * enbw));
    }
    return s;
}

Distortion distortion(const Spectrum& s, double f0, int harmonics) {
    const int lobe = windowLobe(s.window);
    const int last = static_cast<int>(s.power.size()) - 1;
    if (last < 2 * lobe + 2) throw CircuitError("The spectrum is too short for its window");
    std::vector<char> used(s.power.size(), 0);
    auto take = [&](int centre) {   // the power of a tone's main lobe, each bin counted once
        double p = 0;
        for (int k = std::max(0, centre - lobe); k <= std::min(last, centre + lobe); ++k)
            if (!used[static_cast<size_t>(k)]) {
                used[static_cast<size_t>(k)] = 1;
                p += s.power[static_cast<size_t>(k)];
            }
        return p;
    };
    take(0);   // DC
    int k0 = 0;
    if (f0 > 0) {
        k0 = static_cast<int>(std::lround(f0 / s.binWidth));
        if (k0 <= lobe || k0 > last) throw CircuitError("The fundamental is outside the spectrum");
    } else {
        for (int k = lobe + 1; k <= last; ++k)
            if (k0 == 0 || s.power[static_cast<size_t>(k)] > s.power[static_cast<size_t>(k0)]) k0 = k;
        f0 = k0 * s.binWidth;
    }
    Distortion d;
    d.f0 = f0;
    const double p1 = take(k0);
    d.amplitude = std::sqrt(2 * p1);
    double ph = 0;
    for (int h = 2; h <= harmonics + 1; ++h) {
        const int kh = static_cast<int>(std::lround(h * f0 / s.binWidth));
        if (kh > last) break;
        ph += take(kh);
    }
    double noise = 0, spur = 0;
    for (int k = 0; k <= last; ++k) {
        if (!used[static_cast<size_t>(k)]) noise += s.power[static_cast<size_t>(k)];
        if (std::abs(k - k0) > lobe && k > lobe) spur = std::max(spur, s.mag[static_cast<size_t>(k)]);
    }
    const double tiny = 1e-300;
    d.thd = p1 > 0 ? std::sqrt(ph / p1) : 0.0;
    d.thdDb = 20 * std::log10(std::max(d.thd, 1e-20));
    d.sinadDb = 10 * std::log10(std::max(p1, tiny) / std::max(ph + noise, tiny));
    d.snrDb = 10 * std::log10(std::max(p1, tiny) / std::max(noise, tiny));
    d.enob = (d.sinadDb - 1.76) / 6.02;
    d.sfdrDb = 20 * std::log10(std::max(s.mag[static_cast<size_t>(k0)], tiny) / std::max(spur, tiny));
    return d;
}

}  // namespace ohm
