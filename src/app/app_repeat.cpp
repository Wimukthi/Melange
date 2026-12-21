// src/app/app_repeat.cpp - the list of analyses (analyses.h) and "Repeat it" of an analysis: once, once for each of
// several values of a part, or for many real builds.  Its chips are in the right panel (page_repeat.cpp).
#include "analyses.h"
#include "app_internal.h"
#include "render_internal.h"

#include "../core/sch_analysis.h"

#include <algorithm>

namespace ohm {

const std::vector<AnalysisChoice>& analysisChoices() {
    static const auto type = [](Analysis::Type t) { return "an:" + std::to_string(static_cast<int>(t)); };
    static const std::vector<AnalysisChoice> all = {
        { "Transient", "voltages and currents over time", "What happens, exactly, from the moment it is switched on?", type(Analysis::Type::Tran) },
        { "AC sweep (Bode plot)", "gain and phase; follows every change", "Which frequencies get through, and how strongly?", type(Analysis::Type::AC) },
        { "DC sweep", "a source stepped: transfer curves", "What does the output do as an input rises step by step?", type(Analysis::Type::DC) },
        { "Operating point", "the DC voltages and currents", "What are all the voltages and currents at rest?", type(Analysis::Type::OP) },
        { "Spectrum (FFT)", "the frequencies in a transient run", "Which frequencies is the signal made of?", "an:spectrum" },
        { "Noise", "the noise at the output, by frequency", "How much does it hiss, and which part is to blame?", type(Analysis::Type::Noise) },
        { "Transfer function", "gain, input and output resistance", "What are its gain, input and output resistance?", type(Analysis::Type::TF) },
        { "Sensitivity", "which parts matter most", "Which part's value matters most?", type(Analysis::Type::Sens) },
    };
    return all;
}

/// The parts whose values an analysis can step, a page of them, the temperature first.
static void partsMenu(App& a, size_t from) {
    constexpr size_t kPage = 14;
    const std::vector<Analysis>& all = a.ed.doc().analyses;
    const std::string now = a.ui.analysis >= 0 && a.ui.analysis < static_cast<int>(all.size()) ? all[static_cast<size_t>(a.ui.analysis)].step.part : "";
    std::vector<MenuItem> m;
    const auto add = [&](const std::string& label, const std::string& what, const std::string& cmd, bool on) {
        MenuItem it;
        it.label = label;
        it.shortcut = what;
        it.cmd = cmd;
        it.checked = on;
        m.push_back(it);
    };
    if (from == 0) {
        add("Temperature", "of the whole circuit", "rep:part|temp", now == "temp");
        m.push_back(MenuItem{});
    } else {
        add("\xE2\x80\xB9 Back", "", "rep:values|0", false);
    }
    size_t k = 0;
    for (const Part& p : a.ed.doc().parts) {
        if (p.type != Part::Type::Component || isBlock(p) || stepParams(p.comp).empty()) continue;
        const std::string id = a.ed.prefix() + p.comp.id;
        const TypeInfo* t = findType(p.comp.type);
        if (k >= from && k < from + kPage) {
            const std::string value = narrow(mainValue(p.comp));
            add(id, (t != nullptr ? t->title : p.comp.type) + (value.empty() ? "" : ", now " + value), "rep:part|" + id, now == id);
        }
        ++k;
    }
    if (k > from + kPage) add("More\xE2\x80\xA6", std::to_string(k - from - kPage) + " more", "rep:values|" + std::to_string(from + kPage), false);
    ContextMenu menu;
    menu.x = a.ui.menu.x;
    menu.y = a.ui.menu.y;
    menu.items = std::move(m);
    menu.open = true;
    a.ui.menu = std::move(menu);
}

bool FrameDesk::repeat(App& a, const std::string& c) {
    if (c.rfind("rep:", 0) != 0) return false;
    const size_t bar = c.find('|');
    const std::string key = c.substr(4, bar == std::string::npos ? bar : bar - 4), val = bar == std::string::npos ? std::string() : c.substr(bar + 1);
    if (key == "values") {
        partsMenu(a, static_cast<size_t>(std::max(0, std::atoi(val.c_str()))));
    } else if (key == "part") {
        a.stepPart(val);
    } else if (key == "real") {
        a.stepPart("tolerance");
    } else if (key == "once") {
        std::string error;
        if (!a.ed.setAnalysisField(a.ui.analysis, "step", "", error)) a.say(error, true);   // it runs again by itself
    } else if (key == "parts") {   // Ideal or Real: every analysis is of the parts chosen here
        a.command(Act::RealMode);
        const int i = a.ui.analysis;
        const bool ran = std::any_of(a.runs.begin(), a.runs.end(), [i](const SimRun& r) { return r.analysis == i; });
        if (tabShown(a.ui, Tab::Results) && i >= 0 && i < static_cast<int>(a.ed.doc().analyses.size()) && ran &&
            a.ed.doc().analyses[static_cast<size_t>(i)].type != Analysis::Type::AC) a.runAnalysis(i);   // the AC sweep follows by itself
    }
    a.dirtyPicture_ = true;
    return true;
}

}  // namespace ohm
