// src/core/fourier.h - the spectrum of a transient result: ngspice's .four (the harmonics of one period, with THD),
// a windowed FFT of any stretch of a signal, and the distortion figures of that spectrum (THD, SINAD, SNR, ENOB,
// SFDR).  No Windows headers.
#pragma once
#include <string>
#include <vector>
#include "analysis.h"
#include "measure.h"

namespace ohm {

/// .four F0 SIG...  as ngspice: the last `periods` periods of 1 / F0 up to the end of the result, sampled at `grid`
/// evenly spaced points by linear interpolation, and the DC value and harmonics 1 .. harmonics-1 of that.
struct FourierHarmonic {
    double freq = 0;
    double mag = 0;                 ///< peak amplitude; harmonic 0: the DC value, with its sign
    double phaseDeg = 0;            ///< relative to a sine: sin(w t + phase)
    double normMag = 0;             ///< mag / the fundamental's; 0 for DC
    double normPhaseDeg = 0;        ///< phase less the fundamental's; 0 for DC
};
struct FourierResult {
    std::string signal;             ///< as the result names it: "V(out)", "I(v1)", "V(a,b)"
    double f0 = 0;
    std::vector<FourierHarmonic> harmonics;   ///< 0 (DC) .. harmonics-1
    double thdPercent = 0;          ///< sqrt(sum of normMag^2 of harmonics 2 ..) * 100
};
/// The harmonics of y(x); throws CircuitError when the result is shorter than the periods or f0 <= 0.
FourierResult fourier(const std::vector<double>& x, const std::vector<double>& y, double f0, int harmonics = 10, int grid = 200, int periods = 1);

/// One .four line: the fundamental and the signals (v(n), v(n,m), i(part)).
struct FourierRequest {
    double f0 = 0;
    int harmonics = 10, grid = 200, periods = 1;
    std::vector<MeasureSignal> signals;
    std::string text;               ///< the line as written
};
/// Every signal of the request on a transient result; throws CircuitError for a signal the result does not have.
std::vector<FourierResult> fourierAll(const FourierRequest& r, const Dataset& d);
/// The signals a request reads, as run() names them, for Analysis::save.
std::vector<std::string> fourierSignals(const FourierRequest& r);
/// ngspice's table: "Fourier analysis for v(out):", THD, then one line per harmonic.
std::string fourierTable(const FourierResult& f);

/// A windowed FFT of y(x) between from and to: resampled by linear interpolation onto `points` even steps (0: the
/// power of two at or above the number of samples in the range, at least 8), bins 0 .. points/2.  `mag` is the peak
/// amplitude a sine on that bin would have (the window's coherent gain taken out); `power` the mean-square power of the
/// bin (the window's noise bandwidth taken out), so that the power of a tone summed over its main lobe is amplitude^2/2
/// and that of noise sums to its mean square.
enum class Window { Rect, Hann, Hamming, Blackman, BlackmanHarris, FlatTop };
struct Spectrum {
    Window window = Window::Hann;
    double binWidth = 0;            ///< Hz
    std::vector<double> freq, mag, phaseDeg, power;
};
Spectrum spectrum(const std::vector<double>& x, const std::vector<double>& y, double from, double to, Window window = Window::Hann, int points = 0);
/// The bins on each side of a tone that its main lobe covers: Rect 1, Hann and Hamming 2, Blackman 3, Blackman-Harris 4,
/// flat top 5.
int windowLobe(Window w);

/// The distortion of the tone at f0 (0: the strongest bin above DC): its amplitude, THD of `harmonics` harmonics
/// (2 .. harmonics + 1, those below half the sample rate), noise as everything else but DC, and from those SINAD, SNR,
/// ENOB = (SINAD - 1.76) / 6.02 and SFDR (to the strongest other bin).
struct Distortion {
    double f0 = 0, amplitude = 0;
    double thd = 0, thdDb = 0;      ///< ratio of the harmonics' RMS to the fundamental's, and in dB
    double sinadDb = 0, snrDb = 0, enob = 0, sfdrDb = 0;
};
Distortion distortion(const Spectrum& s, double f0 = 0, int harmonics = 9);

}  // namespace ohm
