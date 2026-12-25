// src/app/ai_goal_check.cpp - ai_goal_check.h: the CHECK lines read and written, and whether a number reaches one.
#include "ai_goal_check.h"

#include "../core/sch_analysis.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <sstream>

namespace ohm {

namespace {

using By = GoalKind::By;
using MU = MeasureUnit;

const std::vector<GoalKind> kKinds = {
    { "min", "min", "minimum", By::Level, MU::Value, "minimum lowest" },
    { "max", "max", "maximum", By::Level, MU::Value, "maximum highest peakvalue" },
    { "mean", "mean", "mean", By::Level, MU::Value, "average avg dc voltage current" },
    { "pkpk", "pkpk", "peak to peak", By::Level, MU::Value, "peaktopeak pp ptp vpp ripple swing" },
    { "rms", "rms", "RMS", By::Level, MU::Value, "effective vrms" },
    { "acrms", "acrms", "RMS without DC", By::Level, MU::Value, "" },
    { "frequency", "freq", "frequency", By::Wave, MU::Freq, "freq" },
    { "period", "period", "period", By::Wave, MU::Time, "cycle" },
    { "duty", "duty", "duty", By::Wave, MU::Percent, "dutycycle" },
    { "hightime", "pwidth", "high time", By::Wave, MU::Time, "ontime pulsewidth pwidth" },
    { "lowtime", "nwidth", "low time", By::Wave, MU::Time, "offtime nwidth" },
    { "rise", "rise", "rise time", By::Wave, MU::Time, "risetime" },
    { "fall", "fall", "fall time", By::Wave, MU::Time, "falltime" },
    { "overshoot", "over", "overshoot", By::Wave, MU::Percent, "over" },
    { "settle", "", "settling time", By::First, MU::Time, "settling settlingtime settletime" },
    { "gain", "", "gain", By::Ac, MU::Count, "amplification" },
    { "gaindb", "", "gain", By::Ac, MU::Count, "" },
    { "phase", "", "phase", By::Ac, MU::Degrees, "phaseshift" },
    { "cutoff", "", "cutoff", By::Ac, MU::Freq, "cutofffrequency cornerfrequency corner" },
    { "lowcut", "", "lower cutoff", By::Ac, MU::Freq, "lowercutoff" },
    { "highcut", "", "upper cutoff", By::Ac, MU::Freq, "uppercutoff" },
    { "bandwidth", "", "bandwidth", By::Ac, MU::Freq, "" },
    { "peak", "", "strongest at", By::Ac, MU::Freq, "peakfrequency resonance resonantfrequency centerfrequency centrefrequency" },
    { "peakgain", "", "highest gain", By::Ac, MU::Count, "" },
};

std::string low(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trimmed(const std::string& s) {
    const char* cut = " \t\r\n`*";
    const size_t a = s.find_first_not_of(cut), b = s.find_last_not_of(cut);
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

const GoalKind* kindOf(const std::string& words) {
    std::string w;
    for (const char c : low(words))
        if (std::isalnum(static_cast<unsigned char>(c))) w += c;
    if (w.empty()) return nullptr;
    for (const GoalKind& k : kKinds) {
        if (w == k.key) return &k;
        std::istringstream in(k.also);
        for (std::string a; in >> a;)
            if (a == w) return &k;
    }
    return nullptr;
}

/// "2 kHz", "20 dB", "45 %", "3.3 Vpp", "20x"; `unit`: "dB" or "%" when that was behind it.
bool readNumber(std::string t, double& v, std::string& unit) {
    t = trimmed(t);
    const std::string l = low(t);
    static const char* const tails[] = { "db", "%", "percent", "degrees", "deg", "\xC2\xB0", "vpp", "vrms", "v/v", "times", "x" };
    for (const char* tail : tails) {
        const size_t n = std::string(tail).size();
        if (l.size() <= n || l.compare(l.size() - n, n, tail) != 0) continue;
        unit = std::string(tail) == "db" ? "dB" : std::string(tail) == "percent" || std::string(tail) == "%" ? "%" : "";
        t.resize(t.size() - n);
        break;
    }
    return parseValue(trimmed(t), v) && std::isfinite(v) && std::abs(v) < 1e15;
}

/// The words of a line's left side; "I ( R1 )" is one.
std::vector<std::string> wordsOf(const std::string& s) {
    std::string t;
    int deep = 0;
    for (const char c : s) {
        if (c == '(') ++deep;
        if (c == ')') deep = std::max(0, deep - 1);
        if (deep > 0 && c == ' ') continue;
        t += c;
    }
    std::vector<std::string> out;
    std::istringstream in(t);
    for (std::string w; in >> w;) out.push_back(w);
    return out;
}

/// One line without its "CHECK"; the sentence that says what is wrong, "" for nothing.
std::string readCheck(const std::string& line, GoalCheck& c) {
    std::string t = line;
    static const std::pair<const char*, const char*> same[] = { { "\xE2\x89\xA4", "<" }, { "\xE2\x89\xA5", ">" }, { "\xE2\x89\x88", "=" }, { "<=", "<" }, { ">=", ">" }, { "==", "=" } };
    for (const auto& [from, to] : same)
        if (const size_t at = t.find(from); at != std::string::npos) t.replace(at, std::string(from).size(), to);
    const size_t op = t.find_first_of("=<>");
    if (op == std::string::npos) return "it needs =, < or > and a number";
    c.op = t[op];
    std::vector<std::string> left = wordsOf(t.substr(0, op)), what;
    if (!left.empty() && low(left.front()) == "first") c.first = true, left.erase(left.begin());
    if (left.empty()) return "it names no probe";
    c.probe = left.front();
    for (size_t k = 1; k < left.size(); ++k) {
        const std::string w = low(left[k]);
        std::string unit;
        if (w == "first") {
            c.first = true;
        } else if (w == "from" && k + 1 < left.size()) {
            c.source = left[++k];
        } else if (w == "at" && k + 1 < left.size()) {
            std::string f = left[++k];
            if (k + 1 < left.size() && low(left[k + 1]).find("hz") != std::string::npos) f += left[++k];
            if (!readNumber(f, c.at, unit) || !(c.at > 0) || c.at > 1e10) return "\"" + f + "\" is no frequency";
        } else {
            what.push_back(left[k]);
        }
    }
    std::string words;
    for (const std::string& w : what) words += w;
    c.kind = kindOf(words);
    if (c.kind == nullptr) return words.empty() ? "it does not say what to measure" : "\"" + words.substr(0, 40) + "\" is nothing Melange measures";
    std::string value = t.substr(op + 1), within, unit;
    if (const size_t w = low(value).find("within"); w != std::string::npos) within = value.substr(w + 6), value.resize(w);
    if (!readNumber(value, c.target, unit)) return "\"" + trimmed(value).substr(0, 40) + "\" is no number";
    if (unit == "dB" && std::string(c.kind->key) == "gain") c.kind = kindOf("gaindb");
    c.db = std::string(c.kind->key) == "gaindb" || std::string(c.kind->key) == "peakgain";
    if (c.kind->by == By::First) c.first = true;
    if (c.kind->by == By::Ac) c.first = false;
    const bool positive = c.kind->unit == MU::Freq || c.kind->unit == MU::Time || std::string(c.kind->key) == "gain";
    if (positive && !(c.target > 0)) return "its number must be more than 0";
    if (c.kind->unit == MU::Percent && (c.target < 0 || c.target > 1000)) return "its number must be a percentage";
    // How far off is still good: what it says, but never so much that anything is.
    const double size = std::abs(c.target), most = c.db ? 1.5 : c.kind->unit == MU::Degrees ? 10 : 0.1 * size;
    double w = c.db ? 0.5 : c.kind->unit == MU::Degrees ? 5 : 0.05 * size;
    if (!within.empty()) {
        std::string wu;
        double x = 0;
        if (!readNumber(within, x, wu) || !(x > 0)) return "\"" + trimmed(within).substr(0, 40) + "\" is no tolerance";
        w = wu == "%" && c.kind->unit != MU::Percent ? x / 100 * size : x;
    }
    if (size > 0 || c.db || c.kind->unit == MU::Degrees) w = std::min(w, most);
    if (c.op == '=' && !(w > 0)) return "a target of 0 needs a tolerance, such as within 10m";
    c.within = w;
    return {};
}

std::string numberText(double v) {
    std::ostringstream o;
    o.precision(4);
    o << v;
    return o.str();
}

const Part* partNamed(const Schematic& s, const std::string& id, Part::Type type) {
    for (const Part& p : s.parts)
        if (p.type == type && low(p.comp.id) == low(id)) return &p;
    return nullptr;
}

}  // namespace

const std::vector<GoalKind>& goalKinds() { return kKinds; }

std::vector<GoalCheck> goalChecks(const std::string& answer, std::vector<std::string>& wrong) {
    std::vector<GoalCheck> out;
    std::istringstream in(answer);
    for (std::string line; std::getline(in, line);) {
        std::string t = trimmed(line);
        while (!t.empty() && (t[0] == '-' || t[0] == ' ')) t.erase(0, 1);
        if (low(t.substr(0, 6)) != "check ") continue;
        if (out.size() >= kMostChecks || wrong.size() >= kMostChecks) break;
        GoalCheck c;
        const std::string error = t.size() > 200 ? "the line is too long" : readCheck(t.substr(6), c);
        if (error.empty()) out.push_back(c);
        else wrong.push_back(t.substr(0, 80) + ": " + error);
    }
    return out;
}

std::string goalFits(GoalCheck& c, const Schematic& s) {
    const std::string l = low(c.probe);
    c.amps = false;
    if (l.size() > 3 && l[1] == '(' && l.back() == ')' && (l[0] == 'i' || l[0] == 'v')) {
        const std::string of = c.probe.substr(2, c.probe.size() - 3);
        c.amps = l[0] == 'i';
        if (const Part* p = partNamed(s, of, Part::Type::Probe); p != nullptr && l[0] == 'v') {   // V(P1) is P1
            c.probe = p->comp.id;
        } else if (c.amps) {
            const Part* q = partNamed(s, of, Part::Type::Component);
            if (q == nullptr) return "there is no part " + of + " whose current could be measured";
            c.probe = "I(" + q->comp.id + ")";
        } else {
            bool there = false;
            try {
                for (const auto& [id, nodes] : buildNetlist(s).pinNodes)
                    for (const std::string& n : nodes)
                        if (id.find('.') == std::string::npos && !n.empty() && low(n) == low(of)) c.probe = "V(" + n + ")", there = true;
            } catch (const CircuitError& e) {
                return e.what();
            }
            if (!there) return "there is no net " + of;
        }
    } else {
        const Part* p = partNamed(s, c.probe, Part::Type::Probe);
        if (p == nullptr) return "there is no probe " + c.probe;
        c.probe = p->comp.id;
    }
    if (const Part* p = partNamed(s, c.probe, Part::Type::Probe)) c.amps = !p->comp.model.empty();
    if (c.kind->by != By::Ac) return {};
    if (c.source.empty()) c.source = defaultAnalysis(Analysis::Type::AC, s).source;
    const Part* v = partNamed(s, c.source, Part::Type::Component);
    if (v == nullptr || (v->comp.type != "V" && v->comp.type != "I")) return c.source.empty() ? "there is no signal source that could be the input" : c.source + " is no signal source";
    c.source = v->comp.id;
    if (c.at == 0) c.at = v->comp.get("wave") != 0 && v->comp.get("freq") > 0 ? v->comp.get("freq") : 1000;
    return {};
}

std::string goalNumber(const GoalCheck& c, double v) {
    if (v != v) return "--";
    if (c.db) return numberText(std::round(v * 100) / 100) + " dB";
    if (c.kind->unit == MU::Count) return numberText(v) + " times";
    if (c.kind->unit == MU::Freq && v >= 0.05 && v < 1) return numberText(v) + " Hz";   // not 965 mHz
    return measureText(v, c.kind->unit, c.amps ? "A" : "V");
}

std::string goalName(const GoalCheck& c) {
    std::string t = c.probe + " " + c.kind->label;
    const std::string k = c.kind->key;
    if (k == "gain" || k == "gaindb" || k == "phase") t += " at " + spaced(formatValue(c.at, "Hz"));
    if (c.first && c.kind->by != By::First) t += " after switching on";
    return t;
}

std::string goalWant(const GoalCheck& c) {
    const std::string n = goalNumber(c, c.target);
    if (c.op == '<') return "at most " + n;
    if (c.op == '>') return "at least " + n;
    const bool share = std::abs(c.target) > 0 && !c.db && c.kind->unit != MU::Degrees && c.kind->unit != MU::Percent;
    return n + " \xC2\xB1 " + (share ? numberText(100 * c.within / std::abs(c.target)) + " %" : goalNumber(c, c.within));
}

void goalJudge(const GoalCheck& c, GoalReading& r) {
    r.reached = false;
    r.miss = 1000;
    if (!r.error.empty() || r.value != r.value) return;
    const double off = r.value - c.target;
    if (c.op == '=') {
        r.miss = std::min(999.0, std::abs(off) / c.within);
        r.reached = r.miss <= 1 + 1e-9;
        return;
    }
    const double over = c.op == '<' ? off : -off, slack = 1e-6 * std::abs(c.target);
    r.reached = over <= slack;
    r.miss = r.reached ? 0 : std::min(999.0, 1 + over / std::max(0.05 * std::abs(c.target), 1e-12));
}

bool GoalRun::all() const { return error.empty() && !readings.empty() && count() == static_cast<int>(readings.size()); }

int GoalRun::count() const {
    return static_cast<int>(std::count_if(readings.begin(), readings.end(), [](const GoalReading& r) { return r.reached; }));
}

double GoalRun::miss() const {
    if (!error.empty()) return 1e9;
    double sum = 0;
    for (const GoalReading& r : readings) sum += r.reached ? 0.01 * r.miss : 1000 + r.miss;
    return sum;
}

double goalTimeBase(double v) {
    v = std::clamp(v, 1e-7, 1.0);
    const double e = std::pow(10.0, std::floor(std::log10(v) + 1e-9));
    for (const double m : { 1.0, 2.0, 5.0 })
        if (m * e >= v * (1 - 1e-9)) return std::min(1.0, m * e);
    return std::min(1.0, 10 * e);
}

double nearestStandard(double v, int series, double* other) {
    static const double k24[24] = { 1, 1.1, 1.2, 1.3, 1.5, 1.6, 1.8, 2, 2.2, 2.4, 2.7, 3, 3.3, 3.6, 3.9, 4.3, 4.7, 5.1, 5.6, 6.2, 6.8, 7.5, 8.2, 9.1 };
    if (other != nullptr) *other = v;
    if (!(v > 0) || !std::isfinite(v)) return v;
    const double e = std::pow(10.0, std::floor(std::log10(v)));
    double below = 0, above = 0;
    for (const double decade : { 0.1, 1.0, 10.0 })
        for (int k = 0; k < 24; k += series == 12 ? 2 : 1) {   // every second one of E24 is E12
            const double x = k24[k] * decade * e;
            if (x <= v * (1 + 1e-9)) below = std::max(below, x);
            else if (above == 0 || x < above) above = x;
        }
    const bool down = v / below <= above / v;
    if (other != nullptr) *other = down ? above : below;
    return down ? below : above;
}

}  // namespace ohm
