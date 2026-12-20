// src/app/app_measure.cpp - the scope's measurements with the mouse: the Measure menu in pages (the channel, amplitude
// measurements, time measurements, between channels), and the statistics, gathered once per new screen.  Saved with
// the file like the trigger, not undone.
#include "app_internal.h"

#include "engine_channels.h"
#include "engine_measure.h"

#include <algorithm>

namespace ohm {

namespace {

const char* const kAmplitude[] = {"max", "min", "pkpk", "top", "base", "amp", "mean", "cmean", "rms", "crms", "acrms"};
const char* const kTime[] = {"freq", "period", "pwidth", "nwidth", "duty", "nduty", "rise", "fall", "over", "pre", "edges"};

MenuItem item(const std::string& label, const std::string& cmd, bool checked = false, bool enabled = true) {
    MenuItem it;
    it.label = label;
    it.cmd = cmd;
    it.checked = checked;
    it.enabled = enabled;
    return it;
}

bool has(const UiState& ui, const ScopeMeasure& m) { return std::find(ui.measures.begin(), ui.measures.end(), m) != ui.measures.end(); }

}  // namespace

std::string measureSource(const App& a) {
    const std::vector<std::string> ids = a.ed.probeIds();
    if (std::find(ids.begin(), ids.end(), a.ui.measureSource) != ids.end()) return a.ui.measureSource;
    return ids.empty() ? std::string() : ids.front();
}

void measureMenu(App& a, float x, float y, const std::string& page) {
    UiState& ui = a.ui;
    const std::vector<std::string> ids = a.ed.probeIds();
    const std::string src = measureSource(a);
    const bool full = ui.measures.size() >= kMaxMeasures;
    ui.menu = ContextMenu{};
    ui.menu.x = x;
    ui.menu.y = y;
    std::vector<MenuItem>& m = ui.menu.items;
    if (page == "amp" || page == "time") {
        m.push_back(item("\xE2\x80\xB9 Back", "meas:page|"));
        m.push_back(MenuItem{});
        const auto add = [&](const char* key) {
            const MeasureInfo* info = measureInfo(key);
            const bool on = has(ui, {key, src, ""});
            m.push_back(item(std::string(info->label) + " of " + src, std::string("meas:add|") + key, on, on || !full));
        };
        if (page == "amp") for (const char* k : kAmplitude) add(k);
        else for (const char* k : kTime) add(k);
    } else if (page == "two") {
        m.push_back(item("\xE2\x80\xB9 Back", "meas:page|"));
        m.push_back(MenuItem{});
        for (const std::string& other : ids) {
            if (other == src) continue;
            for (const char* k : {"delay", "phase"}) {
                const bool on = has(ui, {k, src, other});
                m.push_back(item(std::string(measureInfo(k)->label) + " from " + src + " to " + other, std::string("meas:add|") + k + "|" + other, on, on || !full));
            }
        }
        if (m.size() == 2) m.push_back(item("Place a second probe first", "", false, false));
    } else {
        for (const std::string& id : ids) m.push_back(item("Measure " + id, "meas:src|" + id, id == src));
        if (!ids.empty()) m.push_back(MenuItem{});
        m.push_back(item("Amplitude: max, min, RMS, mean\xE2\x80\xA6", "meas:page|amp", false, !ids.empty()));
        m.push_back(item("Time: frequency, rise, duty\xE2\x80\xA6", "meas:page|time", false, !ids.empty()));
        m.push_back(item("Between two channels: delay, phase\xE2\x80\xA6", "meas:page|two", false, ids.size() > 1));
        m.push_back(MenuItem{});
        m.push_back(item("Reset the statistics", "meas:reset", false, !ui.measures.empty()));
        m.push_back(item("Remove every measurement", "meas:clear", false, !ui.measures.empty()));
    }
    ui.menu.open = true;
    ui.menu.hot = -1;
    a.redraw();
}

void setMeasures(App& a, const std::vector<ScopeMeasure>& m) {
    a.ui.measures = m;
    if (a.ui.measures.size() > kMaxMeasures) a.ui.measures.resize(kMaxMeasures);
    a.ui.measureStats.assign(a.ui.measures.size(), ScopeStats{});
    a.redraw();
}

void measureCommand(App& a, const std::string& cmd) {
    UiState& ui = a.ui;
    const std::string rest = cmd.substr(5);   // after "meas:"
    const size_t bar = rest.find('|');
    const std::string key = rest.substr(0, bar), val = bar == std::string::npos ? std::string() : rest.substr(bar + 1);
    const float x = ui.menu.x, y = ui.menu.y;
    if (key == "page") {
        measureMenu(a, x, y, val);
    } else if (key == "src") {
        ui.measureSource = val;
        measureMenu(a, x, y, "");
    } else if (key == "add") {   // a second click on one that is there removes it
        const size_t b2 = val.find('|');
        const ScopeMeasure m{val.substr(0, b2), measureSource(a), b2 == std::string::npos ? std::string() : val.substr(b2 + 1)};
        std::vector<ScopeMeasure> next = ui.measures;
        const auto it = std::find(next.begin(), next.end(), m);
        if (it != next.end()) next.erase(it);
        else if (next.size() < kMaxMeasures) next.push_back(m);
        std::vector<ScopeStats> stats;   // the others keep their statistics
        for (const ScopeMeasure& n : next) {
            const auto old = std::find(ui.measures.begin(), ui.measures.end(), n);
            stats.push_back(old == ui.measures.end() ? ScopeStats{} : ui.measureStats[static_cast<size_t>(old - ui.measures.begin())]);
        }
        ui.measures = std::move(next);
        ui.measureStats = std::move(stats);
        a.redraw();
    } else if (key == "remove") {
        const size_t i = static_cast<size_t>(std::atoi(val.c_str()));
        if (i < ui.measures.size()) {
            ui.measures.erase(ui.measures.begin() + static_cast<std::ptrdiff_t>(i));
            ui.measureStats.erase(ui.measureStats.begin() + static_cast<std::ptrdiff_t>(i));
        }
        a.redraw();
    } else if (key == "reset") {
        ui.measureStats.assign(ui.measures.size(), ScopeStats{});
        a.redraw();
    } else if (key == "clear") {
        setMeasures(a, {});
    }
}

void measureTick(App& a) {
    UiState& ui = a.ui;
    if (ui.measures.empty() || ui.scopePaused || !a.eng.running()) return;
    ScopeState st;
    const std::vector<Curve> curves = a.eng.scope(&st);
    if (curves.empty() || st.t0 == ui.measureT0) return;   // once per new screen
    ui.measureT0 = st.t0;
    if (ui.measureStats.size() != ui.measures.size()) ui.measureStats.assign(ui.measures.size(), ScopeStats{});
    for (size_t i = 0; i < ui.measures.size(); ++i) ui.measureStats[i].add(measureNow(ui.measures[i], curves, a.eng.secondsPerDiv()));
}

}  // namespace ohm
