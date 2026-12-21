// src/app/app_refs.cpp - reference traces (ui_parts.h ScopeRef): a channel's screen saved as Ref A..D, as a bench scope's
// REF memories, to compare later screens with, after a change to the circuit or in another circuit.  They stay while
// Melange runs.  Their menu: the header's Ref button and each channel's menu; drawn by render_scope.cpp (appendRefs).
#include "app_internal.h"
#include "scope_math.h"

#include <algorithm>

namespace ohm {

namespace {

MenuItem item(const std::string& label, const std::string& cmd, bool checked = false, bool enabled = true) {
    MenuItem it;
    it.label = label;
    it.cmd = cmd;
    it.checked = checked;
    it.enabled = enabled;
    return it;
}

/// The first of Ref A..D not taken; empty when all four are.
std::string freeName(const std::vector<ScopeRef>& refs) {
    for (const char* n : {"Ref A", "Ref B", "Ref C", "Ref D"})
        if (std::none_of(refs.begin(), refs.end(), [&](const ScopeRef& r) { return r.name == n; })) return n;
    return {};
}

}  // namespace

bool App::saveRef(const std::string& probe) {
    const std::string name = freeName(ui.refs);
    if (name.empty()) return false;
    std::vector<Curve> probed = scopeCurves();
    probed.erase(std::remove_if(probed.begin(), probed.end(), [&](const Curve& c) { return mathNamed(ui, c.probe) != nullptr; }), probed.end());
    const ScopeTraces all = scopeTraces(ui, ed.whole(), probed, shownPerDiv(ui, eng));
    const std::vector<Curve>& shown = all.curves;
    for (size_t k = 0; k < shown.size(); ++k) {
        if (shown[k].probe != probe || shown[k].points.empty()) continue;
        ScopeRef r;
        r.name = name;
        r.probe = probe;
        r.curve = shown[k];
        r.perDiv = shownPerDiv(ui, eng);
        r.chan = all.chans[k];
        r.view = traceView(shown[k], r.chan);
        r.colourOf = static_cast<int>(k);
        ui.refs.push_back(std::move(r));
        std::sort(ui.refs.begin(), ui.refs.end(), [](const ScopeRef& a, const ScopeRef& b) { return a.name < b.name; });
        dirtyPicture_ = true;
        return true;
    }
    return false;
}

void App::refMenu(float x, float y) {
    ui.menu = ContextMenu{};
    ui.menu.x = x;
    ui.menu.y = y;
    const std::string next = freeName(ui.refs);
    for (const Curve& c : scopeCurves())
        ui.menu.items.push_back(item(next.empty() ? "Save " + c.probe + " (all four references are kept: clear one)" : "Save " + c.probe + " as " + next,
                                     "ref:save|" + c.probe, false, !next.empty() && !c.points.empty()));
    if (!ui.refs.empty()) ui.menu.items.push_back(MenuItem{});
    for (const ScopeRef& r : ui.refs) ui.menu.items.push_back(item("Show " + r.name + " (" + r.probe + ")", "ref:show|" + r.name, r.shown));
    for (const ScopeRef& r : ui.refs)
        ui.menu.items.push_back(item("Voltage cursors on " + r.name, "cur:src|" + r.name, ui.cursors.volts && ui.cursors.source == r.name, r.shown));
    for (const ScopeRef& r : ui.refs) ui.menu.items.push_back(item("Clear " + r.name, "ref:clear|" + r.name));
    if (ui.refs.size() > 1) ui.menu.items.push_back(item("Clear all references", "ref:clear|"));
    if (ui.menu.items.empty()) ui.menu.items.push_back(item("No channel to save: add a probe", "", false, false));
    ui.menu.open = true;
    ui.menu.hot = -1;
    dirtyPicture_ = true;
}

void App::refCommand(const std::string& cmd) {
    const size_t bar = cmd.find('|');
    const std::string verb = cmd.substr(4, bar == std::string::npos ? std::string::npos : bar - 4);
    const std::string arg = bar == std::string::npos ? "" : cmd.substr(bar + 1);
    if (verb == "menu") return refMenu(ui.menu.x, ui.menu.y);   // from a channel's menu, where it was
    if (verb == "save") saveRef(arg);
    for (ScopeRef& r : ui.refs)
        if (verb == "show" && r.name == arg) r.shown = !r.shown;
    if (verb == "clear")
        ui.refs.erase(std::remove_if(ui.refs.begin(), ui.refs.end(), [&](const ScopeRef& r) { return arg.empty() || r.name == arg; }), ui.refs.end());
    dirtyPicture_ = true;
}

}  // namespace ohm
