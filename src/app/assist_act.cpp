// src/app/assist_act.cpp - assist.h: what the person does with the assistant: its light bulbs, its card, the keys (Ctrl+.
// opens the fixes of a mark, Ctrl+Space what can come next at the pin under the mouse), a wire let go in an empty place.
#include <algorithm>
#include <cstdlib>

#include "ai_work.h"
#include "app_internal.h"
#include "assist.h"

namespace ohm {

namespace {

constexpr size_t kMostNext = 7;

HelpLevel level(const UiState& s) { return static_cast<HelpLevel>(std::clamp(static_cast<int>(s.prefs.helpLevel), 0, 2)); }

void close(UiState& ui) {
    ui.assist.card = {};
    ui.assist.ghost = {};
}

/// The chosen row's ghost.
void choose(App& a, int row) {
    AssistState& st = a.ui.assist;
    st.card.hot = row;
    st.ghost = {};
    a.redraw();
    if (row < 0) return;
    const AssistGeom g = assistGeom(a.ui, a.ed);
    if (row >= static_cast<int>(g.rows.size())) return;
    const std::string& c = g.rows[static_cast<size_t>(row)].second.cmd;
    const size_t k = static_cast<size_t>(std::atoi(c.c_str() + std::min(c.size(), c.find('|') + 1)));
    if (c.rfind("hint:next|", 0) == 0 && k < st.card.next.size()) {
        st.ghost = st.card.next[k].ghost;
    } else if (c.rfind("hint:fix|", 0) == 0) {
        const AssistState::Trying* t = st.trying(st.card.mark, k);
        if (t != nullptr && t->job.done() && t->trial->error.empty()) st.ghost = assistNew(a.ed.whole(), t->trial->after, a.ed.sheet());
    }
}

void openMark(App& a, const AssistMark& m) {
    AssistState& st = a.ui.assist;
    st.card = {};
    st.card.what = AssistCard::What::Mark;
    st.card.part = m.part;
    st.card.mark = m.id;
    st.card.why = m.found >= 0 && level(a.ui) == HelpLevel::Learning && assistTimes(a.ui, st.found[static_cast<size_t>(m.found)].rule->key) < 3;
    choose(a, -1);
}

void take(App& a, Schematic after, const std::string& rule, const std::string& what) {
    close(a.ui);
    a.ui.wireStarted = false;
    assistCount(a.ui, rule);
    FrameDesk::assistKeep(a);
    aiAdopt(a, std::move(after), what + "  (Ctrl+Z takes it back)");
}

/// The first pin of a part on the net at this point; the one there itself when there is one.
HintPin pinAt(const Editor& e, Pt at, bool& ground) {
    Schematic s = e.doc();
    s.sheets.clear();
    s.real = false;
    Part probe, g;
    probe.type = Part::Type::Probe;
    probe.comp.id = "P?";
    probe.pos = at;
    g.type = Part::Type::Ground;
    g.comp.id = "GND?";
    g.pos = { -999999, -999999 };
    s.parts.push_back(probe);
    s.parts.push_back(g);
    HintPin found;
    ground = false;
    try {
        const Netlist n = buildNetlist(s);
        const std::string node = n.pinNodes.at("P?").at(0);
        ground = node == "0";
        for (const Part& p : e.doc().parts) {
            if (p.type != Part::Type::Component) continue;
            const auto nodes = n.pinNodes.find(p.comp.id);
            if (nodes == n.pinNodes.end()) continue;
            const std::vector<Pt> pins = pinPositions(p);
            for (size_t k = 0; k < nodes->second.size() && k < pins.size(); ++k) {
                if (nodes->second[k] != node) continue;
                if (pins[k] == at) return { p.comp.id, static_cast<int>(k) };
                if (found.part.empty()) found = { p.comp.id, static_cast<int>(k) };
            }
        }
    } catch (const std::exception&) {
        return {};   // the checks of the circuit say what is wrong with it
    }
    return found;
}

/// The way out of a part at this pin, one step.
Pt outward(const Part& p, int pin) {
    const Pt at = pinPositions(p)[static_cast<size_t>(pin)];
    const Box b = partBox(p);
    const double dx = at.x - (b.x0 + b.x1) / 2, dy = at.y - (b.y0 + b.y1) / 2;
    if (std::abs(dx) / std::max(b.x1 - b.x0, 1.0) >= std::abs(dy) / std::max(b.y1 - b.y0, 1.0)) return { dx < 0 ? -1 : 1, 0 };
    return { 0, dy < 0 ? -1 : 1 };
}

}  // namespace

void FrameDesk::assistKeep(App& a) { a.settingsApplied(true); }

bool FrameDesk::assistNextAt(App& a, AssistEnd end) {
    AssistState& st = a.ui.assist;
    if (st.book == nullptr) assistTick(a, 0);
    close(a.ui);
    end.prefix = a.ed.prefix();
    const Schematic now = a.ed.whole();
    std::vector<AssistNext> all;
    for (const HintFound& f : findHints(*st.book, a.ed.library(), now, end.prefix, &end.from)) {
        if (assistOff(a.ui, f.rule->key)) continue;
        for (size_t k = 0; k < f.fixes.size() && all.size() < kMostNext; ++k) {
            if (std::any_of(all.begin(), all.end(), [&](const AssistNext& n) { return n.found.fixes[n.fix].title == f.fixes[k].title || n.found.fixes[n.fix].lines == f.fixes[k].lines; })) continue;
            AssistNext n;
            std::string error;
            n.after = assistPut(now, a.ed.library(), a.ed.sheet(), end, f.fixes[k].lines, error);
            if (!error.empty()) continue;   // no room for it here
            n.ghost = assistNew(now, n.after, a.ed.sheet());
            n.found = f;
            n.fix = k;
            all.push_back(std::move(n));
        }
    }
    if (all.empty()) return false;
    // The card belongs to the drawing as it is now.
    st.structure = a.ed.structureRevision();
    st.value = a.ed.valueRevision();
    st.prefix = end.prefix;
    st.quiet = 0;
    st.due = true;
    st.looked = nullptr;
    st.trials.clear();
    st.card.what = AssistCard::What::Next;
    st.card.end = std::move(end);
    st.card.next = std::move(all);
    choose(a, 0);
    return true;
}

void FrameDesk::assistPulled(App& a, Schematic before, Pt from) {
    if (level(a.ui) == HelpLevel::Quiet || a.ui.wireBus) return;
    const Pt at = a.ui.wireStart;
    int ends = 0;   // loose: one wire ends here and no pin is here
    for (const Wire& w : a.ed.doc().wires) {
        if (w.bus) continue;
        const bool on = at.x >= std::min(w.a.x, w.b.x) && at.x <= std::max(w.a.x, w.b.x) && at.y >= std::min(w.a.y, w.b.y) && at.y <= std::max(w.a.y, w.b.y);
        ends += on ? (w.a == at || w.b == at ? 1 : 2) : 0;
        if (on && !(from == at)) continue;
        if (w.a == at) from = w.b;   // pulled that way
        else if (w.b == at) from = w.a;
    }
    if (ends != 1) return;
    for (const Part& p : a.ed.doc().parts)
        for (const Pt& q : pinPositions(p))
            if (q == at) return;
    AssistEnd end;
    bool ground = false;
    end.from = pinAt(a.ed, at, ground);
    if (end.from.part.empty() || ground) return;
    end.at = at;
    const int dx = at.x - from.x, dy = at.y - from.y;
    const bool upright = dx == 0 || (dy != 0 && a.ui.wireHorizontalFirst);
    end.way = upright ? Pt{ 0, dy < 0 ? -1 : 1 } : Pt{ dx < 0 ? -1 : 1, 0 };
    end.before = std::move(before);
    end.wire = true;
    (void)assistNextAt(a, std::move(end));
}

bool FrameDesk::assistDown(App& a, MouseButton b, float x, float y) {
    AssistState& st = a.ui.assist;
    if (st.card.open()) {
        const AssistGeom g = assistGeom(a.ui, a.ed);
        if (g.card.has(x, y)) {
            if (b != MouseButton::Left) return true;
            for (const auto& [r, row] : g.rows)
                if (r.has(x, y) && row.enabled) {
                    const std::string cmd = row.cmd;
                    (void)assistCommand(a, cmd);
                    break;
                }
            return true;
        }
        close(a.ui);   // a press elsewhere closes it and does what it always does
        a.redraw();
    }
    if (b != MouseButton::Left || a.ui.mode != Mode::Select || !a.layout().canvas.has(x, y)) return false;
    for (const AssistMark& m : st.marks)
        for (const Part& p : a.ed.doc().parts)
            if (p.comp.id == m.part && assistBulb(a.ui, p).has(x, y)) {
                const AssistMark mark = m;
                openMark(a, mark);
                return true;
            }
    return false;
}

void FrameDesk::assistMove(App& a, float x, float y) {
    AssistState& st = a.ui.assist;
    if (!st.card.open()) return;
    const AssistGeom g = assistGeom(a.ui, a.ed);
    if (!g.card.has(x, y)) return;   // the row chosen last stays
    for (size_t k = 0; k < g.rows.size(); ++k)
        if (g.rows[k].first.has(x, y) && st.card.hot != static_cast<int>(k)) return choose(a, static_cast<int>(k));
}

bool FrameDesk::assistKey(App& a, int k, Mods m) {
    AssistState& st = a.ui.assist;
    if (st.book == nullptr) return false;
    if (st.card.open()) {
        const AssistGeom g = assistGeom(a.ui, a.ed);
        const int n = static_cast<int>(g.rows.size());
        if (k == App::kEscape) {
            close(a.ui);
            a.redraw();
            return true;
        }
        if ((k == App::kUp || k == App::kDown) && n > 0) {
            int at = st.card.hot;
            for (int step = 0; step < n; ++step) {
                at = at < 0 ? (k == App::kDown ? 0 : n - 1) : (at + (k == App::kDown ? 1 : n - 1)) % n;
                if (g.rows[static_cast<size_t>(at)].second.enabled) break;
            }
            choose(a, at);
            return true;
        }
        if (k == App::kTab || k == App::kEnter) {
            const int at = std::max(st.card.hot, 0);
            if (at < n && g.rows[static_cast<size_t>(at)].second.enabled) (void)assistCommand(a, std::string(g.rows[static_cast<size_t>(at)].second.cmd));
            return true;
        }
        close(a.ui);   // any other key closes it and does what it always does
        a.redraw();
    }
    if (m.ctrl && k == App::kDot) {   // the mark of the part under the mouse, of the selected one, or the first
        if (st.marks.empty()) return tell(a, "Nothing to fix: the drawing has no mark"), true;
        const AssistMark* mark = nullptr;
        const Hit h = a.ui.mouseX < 0 ? Hit{} : a.ed.hit(a.ui.toGrid(a.ui.mouseX, a.ui.mouseY));
        if (h.type == Hit::Type::Part || h.type == Hit::Type::Pin) mark = st.markOf(a.ed.doc().parts[static_cast<size_t>(h.index)].comp.id);
        if (mark == nullptr && a.ed.selectedParts().size() == 1) mark = st.markOf(a.ed.doc().parts[static_cast<size_t>(a.ed.selectedParts()[0])].comp.id);
        const AssistMark chosen = mark == nullptr ? st.marks.front() : *mark;
        openMark(a, chosen);
        choose(a, 0);
        return true;
    }
    if (m.ctrl && k == App::kSpace) {   // the pin under the mouse, or an open one of the selected part
        AssistEnd end;
        const std::vector<Part>& parts = a.ed.doc().parts;
        const Hit h = a.ui.mouseX < 0 ? Hit{} : a.ed.hit(a.ui.toGrid(a.ui.mouseX, a.ui.mouseY));
        int part = h.type == Hit::Type::Pin ? h.index : -1, pin = h.pin;
        if (part < 0 && a.ed.selectedParts().size() == 1) {
            part = a.ed.selectedParts()[0];
            const Netlist& n = a.eng.netlist();
            const auto nodes = n.pinNodes.find(parts[static_cast<size_t>(part)].comp.id);
            pin = 0;
            for (size_t i = 0; nodes != n.pinNodes.end() && i < nodes->second.size(); ++i) {
                size_t on = 0;
                for (const Component& c : n.circuit.components) on += static_cast<size_t>(std::count(c.nodes.begin(), c.nodes.end(), nodes->second[i]));
                if (on == 1) { pin = static_cast<int>(i); break; }
            }
        }
        if (part < 0 || parts[static_cast<size_t>(part)].type != Part::Type::Component) return tell(a, "Rest the mouse on a pin, then press Ctrl+Space: what can come next there"), true;
        const Part& p = parts[static_cast<size_t>(part)];
        end.from = { p.comp.id, pin };
        end.at = pinPositions(p)[static_cast<size_t>(pin)];
        end.way = outward(p, pin);
        end.before = a.ed.whole();
        if (!assistNextAt(a, std::move(end))) tell(a, "Nothing comes to mind for this pin: Ctrl+F searches all parts");
        return true;
    }
    return false;
}

void FrameDesk::assistTyping(App& a, const std::string& text) {
    if (a.ui.editPart < 0 || a.ui.edit.title.empty()) return;
    bool wrong = false;
    std::string live = assistTyped(a.ui, a.ed, a.ui.editPart, a.ui.editKey, text, wrong);
    if (live == a.ui.edit.live && wrong == a.ui.edit.liveWrong) return;
    a.ui.edit.live = std::move(live);
    a.ui.edit.liveWrong = wrong;
    a.redraw();
}

bool FrameDesk::assistCommand(App& a, const std::string& c) {
    if (c.rfind("hint:", 0) != 0) return false;
    AssistState& st = a.ui.assist;
    const size_t bar = c.find('|');
    const std::string key = c.substr(5, bar == std::string::npos ? bar : bar - 5), what = bar == std::string::npos ? std::string() : c.substr(bar + 1);
    const size_t k = static_cast<size_t>(std::max(0, std::atoi(what.c_str())));
    const AssistMark* m = st.mark(st.card.mark);
    a.redraw();
    if (key == "about") {
        close(a.ui);
        st.card.what = AssistCard::What::About;
        st.card.part = what;
        choose(a, -1);
    } else if (key == "mark") {
        if (const AssistMark* of = st.markOf(what)) openMark(a, AssistMark(*of));
    } else if (key == "why") {
        st.card.why = true;
        choose(a, st.card.what == AssistCard::What::Next ? st.card.hot : -1);
    } else if (key == "next") {
        if (k >= st.card.next.size()) return true;
        AssistNext n = std::move(st.card.next[k]);
        take(a, std::move(n.after), n.found.rule->key, "Added: " + n.found.fixes[n.fix].title);
    } else if (key == "ask") {
        const AssistCard card = st.card;
        const HintFound* about = st.aboutOf(card.part);
        std::string q = about == nullptr ? "What does " + card.part + " do in this circuit?" : "What does " + card.part + " do in this circuit? Melange says: " + *about->aboutPart(card.part) + ".";
        if (card.what == AssistCard::What::Mark && m != nullptr) q = "Melange says: " + m->text + ". Why is that so here, and what is the best way to change it?";
        if (card.what == AssistCard::What::Next) q = "I am drawing on from pin " + std::to_string(card.end.from.pin + 1) + " of " + card.end.from.part + ". What could come next there, and why?";
        close(a.ui);
        a.ui.wireStarted = false;
        run(a, "ai:open|ask", 0, 0);
        a.ui.room.ask.typed = q;
        run(a, "ai:ask|typed", 0, 0);
    } else if (key == "find") {
        close(a.ui);
        a.ui.wireStarted = false;
        a.openFinder(-1);
    } else if (key == "fix" && m != nullptr && m->found >= 0) {
        const HintFound f = st.found[static_cast<size_t>(m->found)];
        if (k >= f.fixes.size()) return true;
        const AssistState::Trying* t = st.trying(m->id, k);
        AssistTrial done = t != nullptr && t->job.done() ? *t->trial : assistDo(a.ed.whole(), a.ed.library(), f.fixes[k].lines);
        if (!done.error.empty()) return a.say("That cannot be done here: " + done.error, true), true;
        take(a, std::move(done.after), f.rule->key, "Done: " + f.fixes[k].title);
    } else if (key == "hide" && m != nullptr) {
        st.hidden.insert(m->id);
        close(a.ui);
    } else if (key == "never" && m != nullptr && m->found >= 0) {
        const std::string rule = st.found[static_cast<size_t>(m->found)].rule->key;
        if (!assistOff(a.ui, rule)) a.ui.prefs.tipsOff += rule + " ";
        close(a.ui);
        assistKeep(a);
        tell(a, "This tip is off. Settings, page Editing, has \"Show every tip again\"");
    } else if (key == "all") {
        a.ui.prefs.tipsOff.clear();
        st.hidden.clear();
        assistKeep(a);
        tell(a, "Every tip is on again");
    } else if (key == "messages") {
        close(a.ui);
        a.showTab(Tab::Messages);
    }
    return true;
}

}  // namespace ohm
