// Compares Melange with ngspice: every tests/reference/NAME.cir is read with readSpice, run, and compared with NAME.csv,
// which tools/make_reference.py made by running the same deck in ngspice.  Read-only.
//
// NAME.cir: a SPICE deck inside the subset of spice.h with exactly one analysis, and a comment line
//   * melange-tolerance abs=A rel=R        a value passes when |melange - ngspice| <= A + R * |ngspice|  (AC: complex difference)
// NAME.csv: the header "x,SIG,SIG..." (AC: "x,SIG.re,SIG.im,..."), then one line per point; SIG are the names of run():
//   "V(node)", "I(part)".  Transient values of Melange are interpolated linearly at the reference times.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <complex>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include "../src/core/spice.h"
#include "check.h"
using namespace ohm;
namespace fs = std::filesystem;

namespace {
std::string slurp(const fs::path& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
struct Table { std::vector<std::string> head; std::vector<std::vector<double>> rows; };
bool readCsv(const std::string& text, Table& t, std::string& why) {
    std::istringstream in(text); std::string line; bool first = true;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back(); if (line.empty()) continue;
        std::vector<std::string> cells; std::stringstream ss(line); std::string c; while (std::getline(ss, c, ',')) cells.push_back(c);
        if (first) { t.head = cells; first = false; if (t.head.empty() || t.head[0] != "x") { why = "the header must start with x"; return false; } continue; }
        if (cells.size() != t.head.size()) { why = "a row with " + std::to_string(cells.size()) + " cells"; return false; }
        std::vector<double> r; for (auto& v : cells) { char* end = nullptr; r.push_back(std::strtod(v.c_str(), &end)); if (end == v.c_str() || !std::isfinite(r.back())) { why = "not a number: " + v; return false; } } t.rows.push_back(r);
    }
    if (t.rows.empty()) { why = "no data"; return false; } return true;
}
bool tolerance(const std::string& deck, double& abs, double& rel) {
    const auto a = deck.find("melange-tolerance abs="), r = deck.find(" rel=", a == std::string::npos ? 0 : a); if (a == std::string::npos || r == std::string::npos) return false;
    char* end = nullptr; abs = std::strtod(deck.c_str() + a + 22, &end); if (end != deck.c_str() + r) return false;
    rel = std::strtod(deck.c_str() + r + 5, &end); return end != deck.c_str() + r + 5 && abs >= 0 && rel >= 0;
}
/// Melange's value of a signal at x: the point itself, or for a transient linear interpolation.
std::complex<double> valueAt(const Dataset& d, const Signal& s, double x) {
    if (d.type != Analysis::Type::Tran) {
        size_t best = 0; for (size_t k = 1; k < d.x.size(); ++k) if (std::abs(d.x[k] - x) < std::abs(d.x[best] - x)) best = k;
        return {s.re[best], s.im.empty() ? 0.0 : s.im[best]};
    }
    const auto it = std::lower_bound(d.x.begin(), d.x.end(), x); if (it == d.x.begin()) return s.re.front(); if (it == d.x.end()) return s.re.back();
    const size_t k = (size_t) (it - d.x.begin()); const double f = (x - d.x[k - 1]) / (d.x[k] - d.x[k - 1]); return s.re[k - 1] + f * (s.re[k] - s.re[k - 1]);
}
/// NAME.meas ("name value" lines from ngspice) against Melange's .meas values and noise totals, with "* melange-meas-tolerance abs= rel=".
void compareMeasures(const fs::path& cir, const std::string& deck, const SpiceDeck& d, const Dataset& got) {
    const std::string name = cir.stem().string(); const fs::path file = fs::path(cir).replace_extension(".meas");
    if (d.measures.empty() && got.totals.empty() && d.fouriers.empty()) return; if (!fs::exists(file)) { CHECK_MSG(false, name + ": no .meas reference; run  py -3 tools/make_reference.py"); return; }
    const auto t = deck.find("melange-meas-tolerance abs="); if (t == std::string::npos) { CHECK_MSG(false, name + ": no '* melange-meas-tolerance abs=A rel=R' line"); return; }
    double abs = 0, rel = 0; if (!tolerance("melange-tolerance" + deck.substr(t + 22), abs, rel)) { CHECK_MSG(false, name + ": bad melange-meas-tolerance"); return; }
    std::map<std::string, double> want; std::istringstream in(slurp(file)); std::string n; double v; while (in >> n >> v) want[n] = v;
    std::vector<MeasureResult> results = measureAll(d.measures, got);
    for (const auto& [n2, v2] : got.totals) results.push_back({ n2, v2, "" });   // the noise totals and .tf values
    std::map<std::string, double> phaseOk;   // .four phases are compared only where the harmonic is above 1e-3 of the fundamental, to 0.05 degrees
    for (const FourierRequest& fr : d.fouriers) {
        std::vector<FourierResult> fs; try { fs = fourierAll(fr, got); } catch (const CircuitError& e) { CHECK_MSG(false, name + ": " + e.what()); continue; }
        for (const FourierResult& f : fs) {
            std::string sig = f.signal; for (char& ch : sig) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            results.push_back({ "four_" + sig + "_thd", f.thdPercent, "" });
            for (size_t j = 0; j < f.harmonics.size(); ++j) {
                results.push_back({ "four_" + sig + "_mag" + std::to_string(j), f.harmonics[j].mag, "" });
                if (j > 0 && f.harmonics[j].normMag > 1e-3) { results.push_back({ "four_" + sig + "_phase" + std::to_string(j), f.harmonics[j].phaseDeg, "" }); phaseOk[results.back().name] = 1; }
            }
        }
    }
    for (const MeasureResult& r : results) {
        const auto w = want.find(r.name);
        if (w == want.end() && got.type == Analysis::Type::Sens) continue;   // ngspice's model-parameter sensitivities are not compared
        if (w == want.end()) { CHECK_MSG(false, name + ": ngspice has no " + r.name); continue; }
        if (!r.error.empty()) { CHECK_MSG(false, name + ": " + r.error); continue; }
        const bool phase = phaseOk.count(r.name) != 0;
        const double err = phase ? std::abs(std::remainder(r.value - w->second, 360.0)) : std::abs(r.value - w->second), allowed = phase ? 0.05 : abs + rel * std::abs(w->second);
        std::printf("  %-18s %-10s worst %.3g of the tolerance\n", name.c_str(), r.name.c_str(), err / allowed);
        CHECK_MSG(err <= allowed, name + " .meas " + r.name + ": Melange " + std::to_string(r.value) + ", ngspice " + std::to_string(w->second));
    }
}
void compare(const fs::path& cir) {
    const std::string name = cir.stem().string(), deck = slurp(cir); const fs::path csv = fs::path(cir).replace_extension(".csv");
    double abs = 0, rel = 0; if (!tolerance(deck, abs, rel)) { CHECK_MSG(false, name + ": no '* melange-tolerance abs=A rel=R' line"); return; }
    if (!fs::exists(csv)) { CHECK_MSG(false, name + ": no reference data; run  py -3 tools/make_reference.py  (needs ngspice)"); return; }
    Table ref; std::string why; if (!readCsv(slurp(csv), ref, why)) { CHECK_MSG(false, name + ".csv: " + why); return; }
    SpiceDeck d; try { d = readSpice(deck, cir.parent_path().string()); } catch (const CircuitError& e) { CHECK_MSG(false, name + ": " + e.what()); return; }
    if (d.analyses.size() != 1) { CHECK_MSG(false, name + ": a reference deck has exactly one analysis"); return; }
    const bool ac = d.analyses[0].type == Analysis::Type::AC; std::map<std::string, std::pair<size_t, size_t>> cols;   // signal -> (re column, im column)
    for (size_t c = 1; c < ref.head.size(); ++c) {
        std::string h = ref.head[c]; if (!ac) { cols[h] = {c, 0}; continue; }
        const bool re = h.size() > 3 && h.compare(h.size() - 3, 3, ".re") == 0, im = h.size() > 3 && h.compare(h.size() - 3, 3, ".im") == 0; if (!re && !im) { CHECK_MSG(false, name + ": AC columns end in .re or .im: " + h); return; }
        h.resize(h.size() - 3); (re ? cols[h].first : cols[h].second) = c;
    }
    Analysis a = d.analyses[0]; for (auto& [sig, c] : cols) a.save.push_back(sig);
    for (const FourierRequest& fr : d.fouriers) for (const std::string& sig : fourierSignals(fr)) if (std::find(a.save.begin(), a.save.end(), sig) == a.save.end() && !cols.count(sig)) a.save.push_back(sig);
    for (const Measure& m : d.measures) for (const std::string& sig : measureSignals(m)) if (std::find(a.save.begin(), a.save.end(), sig) == a.save.end() && !cols.count(sig)) a.save.push_back(sig);
    Dataset got; try { got = run(d.circuit, a); } catch (const CircuitError& e) { CHECK_MSG(false, name + ": " + e.what()); return; }
#pragma warning(suppress : 4996)   // getenv: only read, never kept
    if (const char* dump = std::getenv("MELANGE_REF_DUMP")) {   // a folder: write Melange's own result as NAME.melange.csv, for looking at a failure
        std::ofstream o(fs::path(dump) / (name + ".melange.csv")); o << "x"; for (auto& s : got.signals) o << "," << s.name << (ac ? ".re," + s.name + ".im" : ""); o << "\n"; o.precision(17);
        for (size_t k = 0; k < got.x.size(); ++k) { o << got.x[k]; for (auto& s : got.signals) { o << "," << s.re[k]; if (ac) o << "," << (s.im.empty() ? 0.0 : s.im[k]); } o << "\n"; }
    }
    compareMeasures(cir, deck, d, got);
    for (auto& [sig, c] : cols) {
        const Signal* s = got.find(sig); if (!s) { CHECK_MSG(false, name + ": Melange has no " + sig); continue; }
        double worst = 0, worstX = 0; std::complex<double> worstGot, worstWant; int bad = 0;
        for (auto& row : ref.rows) {
            const std::complex<double> want(row[c.first], ac ? row[c.second] : 0.0), have = valueAt(got, *s, row[0]); const double err = std::abs(have - want), allowed = abs + rel * std::abs(want);
            if (err > allowed) ++bad; if (err / allowed > worst) { worst = err / allowed; worstX = row[0]; worstGot = have; worstWant = want; }
        }
        std::printf("  %-18s %-10s worst %.3g of the tolerance\n", name.c_str(), sig.c_str(), worst);
        char msg[300]; std::snprintf(msg, sizeof msg, "%s %s: %d of %zu points outside the tolerance; worst at x = %.6g: Melange %.9g%+.9gj, ngspice %.9g%+.9gj", name.c_str(), sig.c_str(), bad, ref.rows.size(), worstX, worstGot.real(), worstGot.imag(), worstWant.real(), worstWant.imag());
        CHECK_MSG(bad == 0, msg);
    }
}
}  // namespace

TEST(reference_against_ngspice) {
    const fs::path dir = fs::path(MELANGE_SOURCE_DIR) / "tests" / "reference"; std::vector<fs::path> decks;
    for (auto& e : fs::directory_iterator(dir)) if (e.path().extension() == ".cir") decks.push_back(e.path()); std::sort(decks.begin(), decks.end());
    CHECK_MSG(decks.size() >= 10, "the reference decks are missing"); for (auto& p : decks) compare(p);
}
