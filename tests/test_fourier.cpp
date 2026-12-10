// tests/test_fourier.cpp - fourier.h on signals whose answer is exact: the harmonics of a sum of sines, the FFT's
// amplitudes and powers with each window, THD and SFDR of a coherent tone, the ENOB of a quantised sine, .four read
// from a deck and run, and the errors.  .four against ngspice is tests/reference/four_*.cir.
#include <cmath>
#include <numbers>
#include "check.h"
#include "../src/core/spice.h"

using namespace ohm;

namespace {

constexpr double kPi = std::numbers::pi;

/// n samples of f(t) at t = k dt.
template <class F>
void sample(size_t n, double dt, F f, std::vector<double>& x, std::vector<double>& y) {
    x.clear();
    y.clear();
    for (size_t k = 0; k < n; ++k) {
        x.push_back(static_cast<double>(k) * dt);
        y.push_back(f(x.back()));
    }
}

bool near(double got, double want, double tol) { return std::fabs(got - want) <= tol; }

}  // namespace

TEST(fourier_harmonics) {   // 0.5 + 2 sin(wt) + 0.2 cos(2wt) - 0.1 sin(3wt), sampled on the .four grid itself
    std::vector<double> x, y;
    const double f0 = 1e3, w = 2 * kPi * f0;
    sample(601, 1 / f0 / 200, [&](double t) { return 0.5 + 2 * std::sin(w * t) + 0.2 * std::cos(2 * w * t) - 0.1 * std::sin(3 * w * t); }, x, y);
    const FourierResult r = fourier(x, y, f0);
    CHECK(r.harmonics.size() == 10);
    CHECK(near(r.harmonics[0].mag, 0.5, 1e-12) && near(r.harmonics[1].mag, 2, 1e-12) && near(r.harmonics[1].phaseDeg, 0, 1e-9));
    CHECK(near(r.harmonics[2].mag, 0.2, 1e-12) && near(r.harmonics[2].phaseDeg, 90, 1e-9) && near(r.harmonics[2].normMag, 0.1, 1e-12));
    CHECK(near(r.harmonics[3].mag, 0.1, 1e-12) && near(std::fabs(r.harmonics[3].phaseDeg), 180, 1e-9));
    CHECK(near(r.harmonics[4].mag, 0, 1e-12) && near(r.harmonics[5].freq, 5e3, 1e-9));
    CHECK(near(r.thdPercent, 100 * std::hypot(0.1, 0.05), 1e-9));
    CHECK(fourierTable(r).find("THD") != std::string::npos);
    THROWS(fourier(x, y, 0));
    THROWS(fourier(x, y, 100));   // the result is 3 ms long, shorter than 10 ms
    THROWS(fourier(x, y, f0, 1));
}

TEST(fft_windows_and_distortion) {
    std::vector<double> x, y;
    const size_t n = 1024;
    const double dt = 1e-6, fbin = 1 / (n * dt);
    // a coherent tone on bin 16 with 1 % third harmonic and DC: every window gives the amplitudes and THD
    sample(n, dt, [&](double t) { return 0.3 + std::sin(2 * kPi * 16 * fbin * t) + 0.01 * std::sin(2 * kPi * 48 * fbin * t + 1); }, x, y);
    for (Window win : { Window::Rect, Window::Hann, Window::Hamming, Window::Blackman, Window::BlackmanHarris, Window::FlatTop }) {
        const Spectrum s = spectrum(x, y, 0, n * dt, win, static_cast<int>(n));
        CHECK(s.freq.size() == n / 2 + 1 && near(s.binWidth, fbin, 1e-9));
        CHECK(near(s.mag[16], 1, 1e-9) && near(s.mag[48], 0.01, 1e-9) && near(s.mag[0], 0.3, 1e-9));
        const Distortion d = distortion(s);
        CHECK_MSG(near(d.f0, 16 * fbin, 1e-9) && near(d.amplitude, 1, 1e-6), std::to_string(d.amplitude));
        CHECK_MSG(near(d.thd, 0.01, 1e-6) && near(d.thdDb, -40, 1e-3) && near(d.sfdrDb, 40, 1e-3), std::to_string(d.thd));
        CHECK(d.snrDb > 150);   // nothing but the tones
    }
    // between bins (16.37) with Hann: the main lobe still holds the tone's power
    sample(n, dt, [&](double t) { return std::sin(2 * kPi * 16.37 * fbin * t); }, x, y);
    const Distortion h = distortion(spectrum(x, y, 0, n * dt, Window::Hann, static_cast<int>(n)));
    CHECK_MSG(near(h.amplitude, 1, 0.01) && near(h.f0, 16 * fbin, 1e-9), std::to_string(h.amplitude));
    // a 10-bit quantised full-scale sine over 127 cycles: ENOB 10
    const double q = 2.0 / 1024;
    sample(4096, dt, [&](double t) { return q * std::round((1 - q / 2) * std::sin(2 * kPi * 127 / (4096 * dt) * t) / q); }, x, y);
    const Distortion e = distortion(spectrum(x, y, 0, 4096 * dt, Window::Rect, 4096));
    CHECK_MSG(near(e.enob, 10, 0.1), std::to_string(e.enob));
    // the default number of points is the power of two at or above the samples in the range
    CHECK(spectrum(x, y, 0, 1000 * dt).freq.size() == 513);
    THROWS(spectrum(x, y, 0, 1e-3, Window::Hann, 1000));
    THROWS(spectrum(x, y, 1e-3, 1e-3));
}

TEST(four_in_a_deck) {
    const SpiceDeck deck = readSpice("t\nV1 in 0 SIN(1 2 1k)\nR1 in out 1k\nR2 out 0 1k\n.tran 1u 3m\n.four 1k v(out) v(in,out) i(v1)\n.end\n");
    CHECK(deck.fouriers.size() == 1 && deck.fouriers[0].signals.size() == 3 && deck.fouriers[0].f0 == 1e3);
    const std::vector<std::string> sigs = fourierSignals(deck.fouriers[0]);
    CHECK((sigs == std::vector<std::string>{ "V(out)", "V(in)", "V(out)", "I(v1)" }));
    const Dataset d = run(deck.circuit, deck.analyses.at(0));
    const std::vector<FourierResult> fs = fourierAll(deck.fouriers[0], d);
    CHECK(fs.size() == 3 && fs[0].signal == "V(out)" && fs[1].signal == "V(in,out)" && fs[2].signal == "I(v1)");
    if (fs.size() != 3) return;
    // half of 1 + 2 sin: the 1 us steps cost about (w dt)^2 / 12 of the amplitude in the interpolation
    CHECK_MSG(near(fs[0].harmonics[0].mag, 0.5, 1e-6) && near(fs[0].harmonics[1].mag, 1, 1e-5) && fs[0].thdPercent < 1e-3, std::to_string(fs[0].harmonics[1].mag));
    CHECK(near(fs[1].harmonics[1].mag, 1, 1e-5));
    CHECK(near(fs[2].harmonics[1].mag, 1e-3, 1e-8) && near(std::fabs(fs[2].harmonics[1].phaseDeg), 180, 0.01));   // into the + pin
    const std::string body = "t\nV1 in 0 SIN(0 1 1k)\nR1 in 0 1k\n.tran 1u 3m\n";
    THROWS(readSpice(body + ".four\n.end\n"));
    THROWS(readSpice(body + ".four 1k\n.end\n"));
    THROWS(readSpice(body + ".four 0 v(in)\n.end\n"));
    THROWS(readSpice(body + ".four 1k in\n.end\n"));
    THROWS(readSpice(body + ".four 1k i(r1,r2)\n.end\n"));
    const SpiceDeck bad = readSpice(body + ".four 1k v(nowhere)\n.end\n");
    THROWS(fourierAll(bad.fouriers[0], run(bad.circuit, bad.analyses[0])));
    THROWS(fourierAll(deck.fouriers[0], Dataset{}));   // not a transient result
}
