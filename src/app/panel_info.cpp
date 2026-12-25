// src/app/panel_info.cpp - what the properties panel says under the fields: for a part, what it is and does now
// (voltage, current, power, its pins); for an analysis, what can be done next, what the shown run found and what the
// analysis is for.  Rows of overview.h; the run's figures are worked out once per run (updateFacts), not per frame.
#include "overview.h"
#include "help_text.h"
#include "label_place.h"
#include "render_internal.h"
#include "viewer_spread.h"
#include "../core/sch_analysis.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ohm {

namespace {

using Kind = OverviewRow::Kind;

std::string plain(double v, const std::string& unit) { return narrow(num(v, unit.c_str())); }

std::string level(double db, const std::string& unit) {
    char b[48];
    std::snprintf(b, sizeof b, "%.1f %s", std::abs(db) < 0.05 ? 0.0 : db, unit.c_str());
    return b;
}

using Rows = std::vector<std::pair<std::string, std::string>>;

/// A gain curve or a spectrum: its highest point, and for a gain where it is 3 dB below that.
void factsOfLevels(Rows& out, const std::string& name, const Dataset& d, const Signal& s, bool gain) {
    const size_t n = std::min(d.x.size(), s.re.size());
    const auto y = [&](size_t k) { return traceValue(s, k, gain ? YPart::Db : YPart::Value); };
    size_t top = n;
    for (size_t k = 0; k < n; ++k)
        if (std::isfinite(y(k)) && (top == n || y(k) > y(top))) top = k;
    if (top == n) {
        out.emplace_back(name, "no signal");
        return;
    }
    for (size_t k = 0; gain && k < top; ++k)   // a flat band: from its lowest frequency, not where rounding put the top
        if (y(k) >= y(top) - 0.01) top = k;
    out.emplace_back(name, level(y(top), gain ? "dB" : s.unit) + " at " + plain(d.x[top], d.xUnit));
    if (!gain) return;
    std::string edges;
    for (const double f : corners(d, s)) edges += (edges.empty() ? "" : ", ") + plain(f, d.xUnit);
    if (!edges.empty()) out.emplace_back("", "\xE2\x88\x92" "3 dB: " + edges);
}

/// A curve over time or a swept value: its range; over time its rms too.
void factsOfValues(Rows& out, const std::string& name, const Dataset& d, const Signal& s, bool time) {
    const size_t n = std::min(d.x.size(), s.re.size());
    double lo = 0, hi = 0, sum = 0;
    for (size_t k = 0; k < n; ++k) {
        lo = k == 0 ? s.re[k] : std::min(lo, s.re[k]);
        hi = k == 0 ? s.re[k] : std::max(hi, s.re[k]);
        if (k > 0) sum += (s.re[k] * s.re[k] + s.re[k - 1] * s.re[k - 1]) / 2 * (d.x[k] - d.x[k - 1]);
    }
    if (n == 0) return;
    out.emplace_back(name, plain(showV(lo), s.unit) + " to " + plain(showV(hi), s.unit));
    if (time && n > 1 && d.x[n - 1] > d.x[0]) out.emplace_back("", plain(showV(std::sqrt(sum / (d.x[n - 1] - d.x[0]))), s.unit) + " rms");
}

const char* aboutAnalysis(Analysis::Type t) {
    switch (t) {
        case Analysis::Type::OP:
            return "The steady DC state: every voltage and current once all has settled, with capacitors open and inductors shorted. "
                   "The first thing to check in a transistor circuit: is each part biased as it should be?";
        case Analysis::Type::DC:
            return "Steps one value, such as a source's voltage, and finds the steady state at each step. The plot is a transfer curve: "
                   "where the circuit clips, switches or is linear.";
        case Analysis::Type::AC:
            return "Gain and phase against frequency, for a signal so small that nothing clips. The source counts as 1 V, so 0 dB is "
                   "a gain of 1 and -20 dB a tenth. The rings mark where a gain is 3 dB below its highest. It follows every change of the circuit.";
        case Analysis::Type::Tran:
            return "What a scope would show: every voltage and current over time, from the start. Make the stop time a few periods "
                   "of the slowest signal, and the output step at most a twentieth of the fastest one's period.";
        case Analysis::Type::Noise:
            return "The noise the resistors and transistors make, at the output (onoise) and as if it all came in at the source "
                   "(inoise). Compare inoise with your signal to see what can still be told from noise.";
        case Analysis::Type::TF:
            return "Three DC figures for small signals: the gain from the source to the output, the resistance the source sees, and "
                   "the resistance the output has.";
        case Analysis::Type::Sens:
            return "How much the output moves for a small change of each value in the circuit. The largest figures show the parts "
                   "whose tolerance matters most.";
    }
    return "";
}

/// A stepped run: under each probe's name, one line for each value: a gain's top and -3 dB points, a spectrum's
/// strongest line, else the lowest and highest value.
void factsOfSteps(Rows& out, const std::string& name, const std::string& signal, const Dataset& d, bool gain, bool spectrum) {
    out.emplace_back(name, "for each " + d.stepName + ":");
    for (size_t k = 0; k < d.steps.size() && k < 12; ++k) {
        const Dataset& one = d.steps[k];
        const Signal* s = one.find(signal);
        Rows r;
        if (s != nullptr && (gain || spectrum)) factsOfLevels(r, "", one, *s, gain);
        else if (s != nullptr) factsOfValues(r, "", one, *s, false);
        std::string text = r.empty() ? "failed: " + one.stepError : r[0].second;
        if (gain && r.size() > 1) text = text.substr(0, text.find(" at ")) + ", " + r[1].second;
        out.emplace_back(" " + stepText(d, one), text);
    }
    if (d.steps.size() > 12) out.emplace_back("", "and " + std::to_string(d.steps.size() - 12) + " more: Save as CSV has all");
}

}  // namespace

std::string stepText(const Dataset& whole, const Dataset& run) { return plain(run.stepValue, whole.stepUnit); }

void updateFacts(UiState& s, const std::vector<SimRun>& runs, const Schematic& doc) {
    const SimRun* r = shownRun(s, runs);
    RunFacts& f = s.facts;
    if (r == nullptr) {
        if (f.run != 0) f = {};
        return;
    }
    if (f.run == r->id && f.running == r->running) return;
    f = {};
    f.run = r->id;
    f.analysis = r->analysis;
    f.running = r->running;
    f.failed = !r->running && !r->error.empty();
    if (r->running || f.failed) {
        f.error = r->error;
        return;
    }
    const Dataset& d = r->data;
    const bool gain = !d.signals.empty() && !d.signals.front().im.empty();
    f.plots = plotsRun(r);
    f.spectrum = !gain && !d.signals.empty() && d.xUnit == "Hz" && d.signals.front().unit.rfind("dB", 0) == 0;
    f.transient = r->type == Analysis::Type::Tran;
    f.stepped = !d.steps.empty();
    f.random = d.spread == Dataset::Spread::Random;
    f.histogram = !d.samples.empty();
    if (f.histogram) {
        factsOfHistogram(f.rows, d);
        return;
    }
    if (f.plots) f.rows.emplace_back("Points", std::to_string(d.x.size()) + (f.stepped ? " in each of " + std::to_string(d.steps.size()) + (isSpread(d) ? " builds" : " runs") : ""));
    if (r->seconds > 0) f.rows.emplace_back("Took", plain(r->seconds, "s"));
    for (const auto& [name, v] : d.totals) {
        if (r->type == Analysis::Type::Sens || f.stepped) break;   // one for each value of each part: the table has them
        const char* label = name == "transfer_function" ? "Gain" : name == "input_impedance" ? "Input" : name == "output_impedance" ? "Output"
                            : name == "onoise_total" ? "Output" : name == "inoise_total" ? "Input" : name.c_str();
        std::string unit = name.find("impedance") != std::string::npos ? "\xCE\xA9" : "";
        const bool noise = name.find("noise") != std::string::npos;   // its density's unit, without the "/sqrt(Hz)"
        if (const Signal* density = noise ? d.find(name.substr(0, name.find('_'))) : nullptr; density != nullptr)
            unit = density->unit.substr(0, density->unit.find('/'));
        f.rows.emplace_back(label, plain(v, unit) + (noise ? "  rms in all" : ""));
    }
    if (isSpread(d)) {
        const auto failed = std::count_if(d.steps.begin(), d.steps.end(), [](const Dataset& o) { return !o.stepError.empty(); });
        if (failed > 0) f.rows.emplace_back("Failed", std::to_string(failed) + " of " + std::to_string(d.steps.size()) + " builds");
        if (r->type != Analysis::Type::Sens) factsOfBuilds(f.rows, "", figuresOf(d, ""), d);
    }
    size_t shown = 0;
    for (const Part& p : doc.parts) {
        if (p.type != Part::Type::Probe || shown >= 6) continue;
        const Signal* sig = d.find(probeSignal(p));
        if (sig == nullptr || sig->re.empty()) continue;
        ++shown;
        if (isSpread(d)) factsOfBuilds(f.rows, p.comp.id, figuresOf(d, sig->name), d);
        else if (f.stepped) factsOfSteps(f.rows, p.comp.id, sig->name, d, gain, f.spectrum);
        else if (gain || f.spectrum) factsOfLevels(f.rows, p.comp.id, d, *sig, gain);
        else if (r->type == Analysis::Type::OP && d.x.size() == 1) f.rows.emplace_back(p.comp.id, plain(showV(sig->re[0]), sig->unit));
        else factsOfValues(f.rows, p.comp.id, d, *sig, f.transient);
    }
}

void analysisInfo(RowList& l, const UiState& s, const Analysis& a, int index) {
    const RunFacts& f = s.facts;
    const bool mine = f.run != 0 && f.analysis == index;
    const auto found = [&] {
        if (mine && f.failed) {
            l.add(Kind::Heading, L"The last run stopped");
            l.text(f.error);
        } else if (mine && !f.running && !f.rows.empty()) {
            l.add(Kind::Heading, f.spectrum ? L"The strongest frequencies" : L"What the run found");
            for (const auto& [k, v] : f.rows)
                if (!l.add(Kind::Key, wide(k), wide(v))) break;
        }
    };
    if (spreads(a)) {   // what is special about them first: a small window has no room for the rest
        if (mine && !f.running && (f.random || f.histogram)) l.add(Kind::Row, L"Histogram of a figure\u2026", L"", "do:hist");
        if (a.step.pick != StepOver::Pick::Worst) l.add(Kind::Row, L"Other random builds", L"", "do:reseed");
        found();
    }
    l.add(Kind::Heading, L"Actions");
    if (mine && f.running) {
        l.add(Kind::Row, L"Cancel the run", L"", "do:cancel");
    } else {
        l.add(Kind::Row, !mine ? L"Run it" : f.histogram ? L"Back to all the builds" : f.spectrum ? L"Back to the time plot" : L"Run it again", L"F5", "do:run");
        if (mine && f.transient && f.plots) l.add(Kind::Row, L"Spectrum (FFT) of this run", L"", "do:spectrum");
        if (mine && f.plots) {
            l.add(Kind::Row, L"Show all of it", L"", "do:fit");
            l.add(Kind::Row, L"Save as CSV", L"", "do:csv");
        }
    }
    if (!spreads(a)) found();
    l.add(Kind::Heading, f.spectrum && mine ? L"What a spectrum shows" : L"What this analysis does");
    l.text(f.spectrum && mine ? "The frequencies the signal is made of. The tallest line is the main tone; lines at 2, 3, 4 times its "
                                "frequency are its distortion. A longer transient run tells close frequencies apart better."
                              : aboutAnalysis(a.type));
    if (spreads(a))
        l.text(mine && f.histogram ? "A histogram: each bar counts the builds with a value in its width. Turn the cursors on to see how many lie between two limits."
               : a.step.pick == StepOver::Pick::Worst    ? "Worst case: every part at the end of its tolerance that pushes the result furthest. Hardly any real board is that far off; if the ends are fine, all are."
                                 : "Monte Carlo: the circuit built many times, every value by chance within its tolerance, as a batch of real boards would be. The drawing itself does not change.");
    else if (!a.step.part.empty())
        l.text(a.type == Analysis::Type::OP || a.type == Analysis::Type::TF || (a.type == Analysis::Type::Sens && !a.sensAc)
                   ? "Stepping: it runs once for each value, and the plot shows each result against that value."
                   : "Stepping: it runs once for each value, and the plot shows one curve for each. The drawing itself does not change.");
    l.text("Rest the mouse on a setting to see what it means.");
}

void partInfo(RowList& l, const Part& p, const Schematic& doc, const Library& lib, const Engine& g) {
    const LedLight led = p.type == Part::Type::Component ? ledLight(p.comp, lib) : LedLight{};
    const bool comp = p.type == Part::Type::Component;
    if (comp && !isBlock(p)) {
        const std::vector<Pt> pins = pinPositions(p);
        const double i = g.current(p.comp.id);
        l.add(Kind::Heading, g.running() ? L"Now" : L"When it stopped");
        if (pins.size() == 2) {
            const double v = g.pinVoltage(p.comp.id, 0) - g.pinVoltage(p.comp.id, 1);
            l.add(Kind::Key, L"Voltage", num(showV(v), "V"));
            l.add(Kind::Key, L"Current", num(showA(i), "A"));
            const double w = v * i;
            const bool source = p.comp.type == "V" || p.comp.type == "I";
            l.add(Kind::Key, L"Power", num(std::abs(w) < 1e-12 ? 0.0 : source ? std::abs(w) : w, "W") +
                                           (!source || std::abs(w) < 1e-12 ? L"" : w < 0 ? L"  delivered" : L"  taken in"));
            const auto value = p.comp.params.find("value");
            if ((p.comp.type == "C" || p.comp.type == "L") && value != p.comp.params.end()) {
                const double x = p.comp.type == "C" ? v : i;
                l.add(Kind::Key, L"Stored", num(value->second * x * x / 2, "J"));
            }
            if (led.led) {
                const double part = led.at(g.averageCurrent(p.comp.id)) * 100;
                l.add(Kind::Key, L"Light", (part > 0 && part < 1 ? L"under 1" : std::to_wstring(static_cast<int>(std::lround(part)))) +
                                               std::wstring(L" % of that at ") + num(led.full, "A"));
                if (led.unseen) l.add(Kind::Text, L"The eye does not see this light; a phone's camera does.");
            }
        } else if (p.comp.type != "K" && p.comp.type != "X") {
            l.add(Kind::Key, L"Current", num(showA(i), "A"));
        }
        if (const PartStress* st = doc.real ? g.stressOf(p.comp.id) : nullptr; st != nullptr) {
            const std::string unit = st->what == "power" ? "W" : st->what == "voltage" ? "V" : "A";
            l.add(Kind::Key, L"Load", std::to_wstring(static_cast<int>(std::lround(st->ratio * 100))) + L" % of " + num(st->rating, unit.c_str()));
            if (st->heats) l.add(Kind::Key, L"Temperature", std::to_wstring(static_cast<int>(std::lround(st->temp))) + L" \u00B0C");
            if (st->burnt) l.add(Kind::Text, L"It burnt out: Restart puts a new one in.");
        }
    }
    const auto nodes = g.netlist().pinNodes.find(p.comp.id);
    if (comp && nodes != g.netlist().pinNodes.end() && !nodes->second.empty()) {
        l.add(Kind::Heading, L"Pins: net and voltage");
        for (size_t k = 0; k < nodes->second.size(); ++k) {
            const std::string& node = nodes->second[k];
            std::string pin = pinTitle(p, k);
            if (pin.empty()) pin = "Pin " + std::to_string(k + 1);
            const std::string net = netTitle(doc, node);
            if (!l.add(Kind::Key, wide(pin), (net.empty() ? L"" : wide(net) + L"   ") + num(showV(g.nodeVoltage(node)), "V"))) break;
        }
    }
    const std::string what = isPort(p) ? "A pin of the sheet's block in the drawing above."
                             : isBlock(p) ? "A block that stands for a sheet with a circuit of its own. Double-click it to go inside."
                             : p.type == Part::Type::Ground ? placeTip(Act::PlaceGround, "")
                             : p.type == Part::Type::Probe ? placeTip(Act::PlaceProbe, "")
                             : p.type == Part::Type::Label ? placeTip(Act::PlaceLabel, "")
                             : p.type == Part::Type::Note ? placeTip(Act::PlaceNote, "") : placeTip(Act::PlaceKind, led.led ? "LED" : p.comp.type);
    if (!what.empty()) {
        l.add(Kind::Heading, L"What it is");
        l.text(what);
    }
    if (l.add(Kind::Heading, L"Keys")) {
        l.add(Kind::Key, L"Ctrl+R", L"rotate");
        if (comp) l.add(Kind::Key, L"Ctrl+M", L"mirror");
        l.add(Kind::Key, L"Del", L"delete");
        l.add(Kind::Key, L"Right click", L"everything else");
    }
}

}  // namespace ohm
