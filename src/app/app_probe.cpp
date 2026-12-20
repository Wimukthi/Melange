// src/app/app_probe.cpp - probing the schematic for the Results tab's viewer: in probe mode a click on a net adds its
// voltage to the active pane, a click on a part its current, and a drag from one net to another their difference;
// and computed traces (MathTrace) of the run shown.
#include "app_internal.h"
#include "viewer.h"

#include <algorithm>

namespace ohm {

namespace {

/// What is at a point of the schematic for a probe: the node of a pin, a wire, a probe or a ground; or the id of a
/// part, for its current.
struct Probed {
    std::string node, part;
};

Probed probedAt(const Editor& ed, const Netlist& net, Vec g) {
    Probed out;
    const Hit h = ed.hit(g);
    const Schematic& s = ed.doc();
    if ((h.type == Hit::Type::Pin || h.type == Hit::Type::Part) && h.index >= 0 && h.index < static_cast<int>(s.parts.size())) {
        const Part& p = s.parts[static_cast<size_t>(h.index)];
        const auto it = net.pinNodes.find(p.comp.id);
        if (p.type == Part::Type::Ground) out.node = "0";
        else if (p.type == Part::Type::Probe && net.probes.count(p.comp.id) != 0) out.node = net.probes.at(p.comp.id);
        else if (h.type == Hit::Type::Pin && it != net.pinNodes.end() && h.pin >= 0 && h.pin < static_cast<int>(it->second.size()))
            out.node = it->second[static_cast<size_t>(h.pin)];
        else out.part = ed.prefix() + p.comp.id;
    } else if (h.type == Hit::Type::Wire && h.index >= 0) {
        const std::vector<std::string> nodes = wireNodesOf(s, net);
        if (h.index < static_cast<int>(nodes.size())) out.node = nodes[static_cast<size_t>(h.index)];
    }
    return out;
}

/// "V(x)" -> "x".
std::string inner(const std::string& name) {
    return name.size() > 3 && name.back() == ')' ? name.substr(2, name.size() - 3) : name;
}

}  // namespace

bool App::probeDown(float x, float y) {
    if (!ui.view.probing || !tabShown(ui, Tab::Results)) return false;
    syncView();
    const SimRun* run = shownRun(ui, runs);
    drag_ = DragKind::None;
    if (!viewerShown(ui.view) || run == nullptr) {
        say("Probe: run an analysis that gives a plot first", true);
        return true;
    }
    probeFrom_.clear();
    try {
        const Netlist net = buildNetlist(ed.whole());
        const Probed p = probedAt(ed, sheetView(net, ed.prefix()), ui.toGrid(x, y));
        if (!p.node.empty() && p.node != "0") probeFrom_ = voltageSignal(run->data, net, p.node);
    } catch (const CircuitError& e) {
        say(e.what(), true);
        return true;
    }
    drag_ = DragKind::Probe;
    dirtyPicture_ = true;
    return true;
}

void App::probeUp(float x, float y) {
    const SimRun* run = shownRun(ui, runs);
    if (!viewerShown(ui.view) || run == nullptr) return;
    dirtyPicture_ = true;
    Probed p;
    Netlist net;
    try {
        net = buildNetlist(ed.whole());
        p = probedAt(ed, sheetView(net, ed.prefix()), ui.toGrid(x, y));
    } catch (const CircuitError& e) {
        say(e.what(), true);
        return;
    }
    const Dataset& d = run->data;
    const float dx = x - downX_, dy = y - downY_;
    const bool dragged = dx * dx + dy * dy > kTravelPx * kTravelPx;
    if (dragged && !probeFrom_.empty() && !p.node.empty()) {   // a differential probe; to ground it is the voltage itself
        const std::string to = p.node == "0" ? std::string() : voltageSignal(d, net, p.node);
        if (p.node != "0" && to.empty()) {
            say("The run has no voltage of that net", true);
            return;
        }
        if (to.empty() || to == probeFrom_) addProbed("", "", net, d, probeFrom_);
        else addMathTrace({ "V(" + inner(probeFrom_) + "," + inner(to) + ")", probeFrom_, to, "", YPart::Value });
    } else {
        addProbed(p.node, p.part, net, d);
    }
}

void App::addProbed(const std::string& node, const std::string& part, const Netlist& net, const Dataset& d, std::string add) {
    if (!add.empty()) {
        // a signal already found
    } else if (node == "0") {
        say("That is ground: 0 V", false);
        return;
    } else if (!node.empty()) {
        add = voltageSignal(d, net, node);
        if (add.empty()) say("The run has no voltage of that net", true);
    } else if (!part.empty()) {
        add = currentSignal(d, part);
        if (add.empty()) say("The run has no current of " + part, true);
    } else {
        say("Probe: click a net or a part of the schematic", false);
    }
    if (add.empty()) return;
    Viewer& v = ui.view;
    const Pane& pane = v.panes[static_cast<size_t>(std::clamp(v.active, 0, static_cast<int>(v.panes.size()) - 1))];
    if (std::find(pane.signals.begin(), pane.signals.end(), add) != pane.signals.end()) say(add + " is shown already", false);
    else if (!toggleTrace(v, add)) say("A pane shows at most 8 traces: add a pane (+ Pane) for more", true);
    else say("Added " + add, false);
}

void App::plotAt(Vec g) {
    syncView();
    const SimRun* run = shownRun(ui, runs);
    if (!viewerShown(ui.view) || run == nullptr) return;
    dirtyPicture_ = true;
    try {
        const Netlist net = buildNetlist(ed.whole());
        const Probed p = probedAt(ed, sheetView(net, ed.prefix()), g);
        addProbed(p.node, p.part, net, run->data);
    } catch (const CircuitError& e) {
        say(e.what(), true);
    }
}

void App::addMathTrace(const MathTrace& m) {
    syncView();
    const SimRun* shown = shownRun(ui, runs);
    Viewer& v = ui.view;
    if (!viewerShown(v) || shown == nullptr) {
        say("Run an analysis that gives a plot first", true);
        return;
    }
    for (SimRun& r : runs)
        if (&r == shown) try {
                addMath(r.data, m);
            } catch (const CircuitError& e) {
                say(e.what(), true);
                return;
            }
    bool known = false;
    for (const MathTrace& t : v.maths) known = known || t.name == m.name;
    if (!known) v.maths.push_back(m);
    if (std::find(v.names.begin(), v.names.end(), m.name) == v.names.end()) v.names.push_back(m.name);
    const Pane& pane = v.panes[static_cast<size_t>(std::clamp(v.active, 0, static_cast<int>(v.panes.size()) - 1))];
    if (std::find(pane.signals.begin(), pane.signals.end(), m.name) != pane.signals.end()) say(m.name + " is shown already", false);
    else if (!toggleTrace(v, m.name)) say("A pane shows at most 8 traces: add a pane (+ Pane) for more", true);
    else say("Added " + m.name, false);
    dirtyPicture_ = true;
}

}  // namespace ohm
