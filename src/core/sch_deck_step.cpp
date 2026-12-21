// src/core/sch_deck_step.cpp - the .step lines of an imported drawing or netlist (sch_deck.h): one that steps a source, the
// temperature, or a .param that is the whole value of one part becomes the step of the drawing's analyses.
#include "sch_deck.h"

#include <cctype>
#include <cmath>

#include "sim_spice.h"

namespace ohm::deck {

namespace {

/// The values: "list 1 2 3", "1 10 1", or with dec or oct "1 1k 5" (points per decade or octave).  False: none that reads.
bool stepValuesOf(const std::vector<std::string>& t, size_t k, bool dec, bool oct, StepOver& out) {
    std::vector<double> v;
    const bool list = k < t.size() && t[k] == "list";
    for (size_t j = k + (list ? 1 : 0); j < t.size(); ++j) {
        double x = 0;
        if (!spiceNumber(t[j], x)) return false;
        v.push_back(x);
    }
    if (list) {
        for (const double x : v) out.list += (out.list.empty() ? "" : " ") + spiceFmt(x);
        return !v.empty() && v.size() <= 200;
    }
    if (v.size() != 3 || v[0] == v[1]) return false;
    const double points = dec || oct ? std::floor(std::log(v[1] / v[0]) / std::log(dec ? 10.0 : 2.0) * v[2] + 1e-9) + 1
                                     : std::floor((v[1] - v[0]) / v[2] + 1e-9) + 1;
    if (!(points >= 2 && points <= 200) || !(v[2] != 0)) return false;
    out.values = dec || oct ? StepOver::Values::Ratio : StepOver::Values::Even;
    out.runs = static_cast<int>(points);
    out.from = v[0];   // the last value a step lands on, which may be short of the end
    out.to = dec || oct ? v[0] * std::pow(dec ? 10.0 : 2.0, (points - 1) / v[2]) : v[0] + (points - 1) * v[2];
    return true;
}

/// How often a word stands in a line.
int uses(const std::string& line, const std::string& word) {
    const auto inWord = [&](size_t k) { return k < line.size() && (std::isalnum(static_cast<unsigned char>(line[k])) || line[k] == '_'); };
    int n = 0;
    for (size_t at = line.find(word); at != std::string::npos; at = line.find(word, at + 1))
        if ((at == 0 || !inWord(at - 1)) && !inWord(at + word.size())) ++n;
    return n;
}

}  // namespace

void Reader::readStep(const std::vector<std::string>& t) {
    size_t k = 1;
    bool dec = false, oct = false;
    for (; k < t.size() && (t[k] == "dec" || t[k] == "oct" || t[k] == "lin"); ++k) dec = dec || t[k] == "dec", oct = oct || t[k] == "oct";
    const bool param = k + 2 < t.size() && t[k] == "param";
    if (param) ++k;
    if (k + 1 >= t.size()) return;
    const std::string what = t[k++];
    if (param) stepped_[what] = t[k] == "list" && k + 1 < t.size() ? t[k + 1] : t[k];
    StepOver s;
    s.part = what;
    const bool source = what[0] == 'v' || what[0] == 'i';
    if (step_.part.empty() && stepParam_.empty() && (param || what == "temp" || source) && stepValuesOf(t, k, dec, oct, s)) {
        if (param) stepParam_ = what;
        else if (source) s.param = "offset";
        step_ = s;
    } else if (!param) {
        notes.push_back("One point of it is drawn: " + spiceJoin(t));
    }
}

void Reader::placeStep() {
    if (stepParam_.empty()) return;
    std::string found;
    int all = 0;
    for (const Item& i : items_) {
        const std::vector<std::string> t = spiceTokens(spiceTightEquals(lower(i.line)));
        all += uses(lower(i.line), stepParam_);
        if (t.size() < 4) continue;
        std::string value = t[3];
        const char letter = t[0][0];
        if (value.size() > 2 && value[0] == letter && value[1] == '=') value = value.substr(2);
        if (std::string("rclvi").find(letter) != std::string::npos && (value == "{" + stepParam_ + "}" || value == "'" + stepParam_ + "'")) found = t[0];
    }
    for (const std::string& l : lines_)
        if (l.rfind(".param " + stepParam_ + "=", 0) != 0) all += uses(lower(l), stepParam_);
    if (!found.empty() && all == 1) {   // it is that part's value and nothing else
        step_.part = found;
        if (found[0] == 'v' || found[0] == 'i') step_.param = "offset";
    } else {
        step_ = {};
        stepParam_.clear();
    }
}

}  // namespace ohm::deck
