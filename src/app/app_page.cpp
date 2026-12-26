// src/app/app_page.cpp - what the right panel's page of settings (page.h) does: opening one by a click on a box, a
// button, a trace, a marker or the empty screen; its buttons, which run the menus' commands; typing and the wheel.
#include "app_internal.h"
#include "engine_channels.h"
#include "page.h"
#include "render_internal.h"
#include "scope_math.h"

#include <algorithm>
#include <cmath>

namespace ohm {

namespace {

bool starts(const std::string& s, const char* with) { return s.rfind(with, 0) == 0; }

std::string triggerSource(const App& a) {
    const std::vector<std::string> ids = a.ed.probeIds();
    const std::string t = a.eng.trigger().source;
    return std::find(ids.begin(), ids.end(), t) != ids.end() ? t : ids.empty() ? std::string() : ids.front();
}

}  // namespace

void FrameDesk::open(App& a, const std::string& topic) {
    if (a.ui.topic != topic) a.ui.pageScroll = 0;
    a.ui.topic = topic;
    a.ed.clearSelection();   // a selected part has the panel
    a.dirtyPicture_ = true;
}

void FrameDesk::run(App& a, const std::string& cmd, float x, float y) {   // as the item of a menu there
    if (cmd.empty()) return;
    a.ui.menu = ContextMenu{};
    a.ui.menu.x = x;
    a.ui.menu.y = y;
    MenuItem it;
    it.label = cmd;
    it.cmd = cmd;
    a.ui.menu.items.push_back(it);
    a.runMenu(0);
}

void FrameDesk::timeStep(App& a, int steps) {
    UiState& ui = a.ui;
    if (ui.scopePaused && ui.viewSpan > 0) {   // a frozen screen: about its middle
        const double span = stepTimeBase(ui.viewSpan / 10, steps) * 10;
        a.setView(ui.viewT0 + (ui.viewSpan - span) / 2, span);
    } else {
        a.eng.setSecondsPerDiv(stepTimeBase(a.eng.secondsPerDiv(), steps));
    }
    a.dirtyPicture_ = true;
}

bool FrameDesk::pageCommand(App& a, const std::string& c) {
    if (!starts(c, "page:")) return false;
    UiState& ui = a.ui;
    const size_t bar = c.find('|');
    const std::string key = c.substr(5, bar == std::string::npos ? bar : bar - 5), val = bar == std::string::npos ? std::string() : c.substr(bar + 1);
    if (key == "open") {
        open(a, val);
    } else if (key == "close") {
        ui.topic.clear();
    } else if (key == "edit") {
        edit(a, val);
    } else if (key == "time") {
        timeStep(a, std::atoi(val.c_str()));
    } else if (key == "speed") {   // -1, 1, or one by name
        using Kind = SimSpeed::Kind;
        const SimSpeed now = a.eng.speed();
        a.eng.setSpeed(val == "normal" ? SimSpeed{} : val == "slow" ? SimSpeed{ Kind::Screen, 0.1 } : val == "fast" ? SimSpeed{ Kind::Screen, 10 } : val == "real" ? SimSpeed{ Kind::RealTime, 1 }
                       : val == "max" ? SimSpeed{ Kind::Max, 1 } : stepSpeed(now, std::atoi(val.c_str())));
        a.say("Speed: " + speedText(a.eng.speed()), false);
    } else if (key == "auto") {
        autoSet(a);
    } else if (key == "pause") {
        togglePause(a);
    } else if (key == "values") {
        ui.prefs.scopeValues = ui.prefs.scopeValues == 0 ? 1 : 0;
        a.settingsApplied(true);   // a setting: written into Melange.ini
    } else if (key == "ghosts") {
        a.command(Act::Ghosts);
    } else if (key == "src") {
        ui.measureSource = val;
        open(a, "meas");
    } else if (key == "level") {   // a fifth of a square of its trace
        ScopeTrigger t = a.eng.trigger();
        const double step = a.shownVdiv(triggerSource(a)) / 5;
        if (!(step > 0)) return true;
        if (t.autoLevel) {
            ScopeState st;
            (void)a.eng.scope(&st);
            t.level = st.level;
        }
        t.autoLevel = false;
        t.level = (std::round(t.level / step) + std::atoi(val.c_str())) * step;
        a.setTrigger(t);
    } else if (key == "trigger") {
        ScopeTrigger t = a.eng.trigger();
        t.source = val;
        if (t.mode == ScopeTrigger::Mode::Roll) t.mode = ScopeTrigger::Mode::Auto;
        a.setTrigger(t);
        open(a, "trig");
    } else if (key == "fft") {
        addSpectrum(a, val);
    } else if (key == "math") {   // the first trace is this one; what it computes is chosen there
        ui.mathDraft = ScopeMath{};
        ui.mathDraft.a = val;
        open(a, "math");
    } else if (key == "keep") {
        a.saveRef(val);
        open(a, "refs");
    } else if (key == "levels") {
        ui.cursors.source = val;
        ui.cursors.volts = true;
        open(a, "cursors");
    } else if (key == "part") {   // of an analysis's trace: what its plot shows
        const std::string name = starts(ui.topic, "trace:") ? ui.topic.substr(6) : "";
        for (size_t k = 0; k < ui.view.panes.size(); ++k) {
            const std::vector<std::string>& in = ui.view.panes[k].signals;
            if (std::find(in.begin(), in.end(), name) == in.end()) continue;
            ui.view.active = static_cast<int>(k);
            a.viewCommand(Act::ViewPart, val);
            break;
        }
    } else if (key == "viewcursors") {
        if (!ui.view.cursors) a.viewCommand(Act::ViewCursors, "");
        a.say("Drag the lines A and B over the plot: the values at each and the difference are beside it", false);
    } else if (key == "formula") {
        a.startMath();
        if (ui.editPart == kMathEdit) a.host_.typeEdit(val, false);
    }
    a.dirtyPicture_ = true;
    return true;
}

void FrameDesk::edit(App& a, const std::string& what) {   // a box of the page, typed into
    for (const PageItem& it : pageOf(a.ui, a.ed, a.eng, layoutUi(a.ui, a.ed, a.eng).props, true).items) {
        if (it.cmd != "page:edit|" + what) continue;
        if (aiBox(a, what, it.r)) return;
        if (what == "formula" || what == "newformula") {
            const std::string name = what == "formula" ? a.ui.topic.substr(5) : "";
            a.openEdit(kMathEdit, "live:" + name, it.r, name.empty() ? "" : it.text, scopeMathHelp(mathSources(a.ui, a.ed.probeIds(), name)));
            return;
        }
        EditHelp h;
        std::string text = it.text.substr(0, it.text.find("/div"));
        if (what == "vdiv") {
            h.title = "How much one square is worth";
            h.hint = "Less makes the trace taller. auto lets it follow the signal.";
            h.examples = { { "auto", "always fits" }, { "2", "2 V each square" }, { "500m", "half a volt" } };
        } else if (what == "pos") {
            text = text.substr(0, text.find(' '));
            h.title = "Squares up from the middle";
            h.hint = "A minus moves it down.";
            h.examples = { { "0", "the middle" }, { "2", "two squares up" }, { "-1.5", "one and a half down" } };
        } else if (what == "level") {
            h.title = "The level the trace has to cross";
            h.hint = "Between its lowest and its highest, or nothing crosses it.";
            h.examples = { { "auto", "the middle of the signal" }, { "0", "zero" }, { "2.5", "2.5 V" } };
        } else if (what == "trigpos") {
            text = text.substr(0, text.find(' '));
            h.title = "Where the crossing is, in % from the left";
            h.hint = "What is left of it happened before.";
            h.examples = { { "0", "the left edge" }, { "50", "the middle" } };
        } else if (what == "speed") {
            text = a.eng.speed().kind == SimSpeed::Kind::Max ? "max" : text.find_first_of("0123456789") == std::string::npos ? "1" : text.substr(text.find_first_of("0123456789"));
            h.title = "How many times faster";
            h.hint = "Less than 1 is slow motion.";
            h.examples = { { "1", "normal" }, { "1/10", "ten times slower" }, { "5", "five times faster" }, { "max", "as fast as possible" } };
        } else {
            h.title = "How long one square lasts";
            h.hint = "The screen is ten squares wide.";
            h.examples = { { "1m", "a millisecond" }, { "20u", "20 microseconds" }, { "0.5", "half a second" } };
        }
        a.openEdit(kSettingEdit, "page:" + what, it.r, text, h);
        return;
    }
}

namespace {
/// "2", "0.1", "1/10" or "max" typed as the speed; real time stays real time.  False: it is none.
bool typedSpeed(Engine& g, const std::string& text) {
    if (text == "max" || text == "Max") {
        g.setSpeed({ SimSpeed::Kind::Max, 1 });
        return true;
    }
    const size_t slash = text.find('/');
    double over = 0, under = 1;
    if (!parseValue(text.substr(0, slash), over) || (slash != std::string::npos && !parseValue(text.substr(slash + 1), under)) || !(under > 0) || !(over / under >= 0.001 && over / under <= 1000))
        return false;
    SimSpeed s = g.speed();
    if (s.kind == SimSpeed::Kind::Max) s.kind = SimSpeed::Kind::Screen;
    s.factor = over / under;
    g.setSpeed(s);
    return true;
}
}  // namespace

void FrameDesk::typed(App& a, const std::string& key, std::string text) {
    a.dirtyPicture_ = true;
    if (aiBoxTyped(a, key.substr(5), text)) return;
    if (const size_t k = text.find("/div"); k != std::string::npos) text.resize(k);
    if (text.empty()) return;
    const std::string what = key.substr(5);
    if (what == "vdiv" || what == "pos") {
        const std::string& topic = a.ui.topic;
        if (starts(topic, "ch:") || starts(topic, "math:")) a.setChannel(topic.substr(topic.find(':') + 1), what, text);
        return;
    }
    ScopeTrigger t = a.eng.trigger();
    if (what == "level" && (text == "auto" || text == "Auto")) {
        t.autoLevel = true;
        a.setTrigger(t);
        return;
    }
    if (what == "speed") {
        if (!typedSpeed(a.eng, text)) a.say("The speed: a number from 0.001 to 1000, such as 2 or 1/10, or max", true);
        return;
    }
    if (what == "trigpos" && text.back() == '%') text.pop_back();
    double v = 0;
    if (!parseValue(text, v)) {
        a.say("Not a number: " + text + " (such as 2, 500m or 20u)", true);
    } else if (what == "time") {
        if (!(v >= 0.99e-7 && v <= 1)) a.say("One square can last from 100 ns to 1 s", true);
        else if (a.ui.scopePaused && a.ui.viewSpan > 0) a.setView(a.ui.viewT0 + a.ui.viewSpan / 2 - v * 5, v * 10);
        else a.eng.setSecondsPerDiv(v);
    } else if (what == "trigpos") {
        if (v < 0 || v > 100) return a.say("From 0 % (the left edge) to 100 % (the right edge)", true);
        t.pos = v / 100;
        a.setTrigger(t);
    } else {
        t.autoLevel = false;
        t.level = v;
        a.setTrigger(t);
    }
}

bool FrameDesk::wheel(App& a, float x, float y, int steps) {
    const UiLayout l = layoutUi(a.ui, a.ed, a.eng);
    if (l.valuesOver > 0 && l.values.has(x, y)) {   // the table of values: two rows a notch
        a.ui.valuesScroll = std::clamp(std::min(a.ui.valuesScroll, l.valuesOver) - static_cast<float>(steps) * 2 * theme::kValueRowH, 0.0f, l.valuesOver);
        a.dirtyPicture_ = true;
        return true;
    }
    const Rc panel = l.props;
    if (!panel.has(x, y) || pageTopic(a.ui, a.ed).empty()) return false;
    const Page p = pageOf(a.ui, a.ed, a.eng, panel, false);
    for (const PageItem& it : p.items) {   // over a value: away from the person is more
        if (it.kind != PageItem::Kind::Box || !it.r.has(x, y)) continue;
        for (int k = 0; k < std::min(std::abs(steps), 20); ++k)
            for (const PageItem& now : pageOf(a.ui, a.ed, a.eng, panel, false).items)
                if (now.cmd == it.cmd) {
                    run(a, steps > 0 ? now.more : now.less, x, y);
                    break;
                }
        return true;
    }
    a.ui.pageScroll = std::clamp(std::min(a.ui.pageScroll, p.over) - static_cast<float>(steps) * 44, 0.0f, p.over);
    a.dirtyPicture_ = true;
    return true;
}

void FrameDesk::released(App& a, MouseButton b, float x, float y) {
    UiState& ui = a.ui;
    using D = App::DragKind;
    const float dx = x - a.downX_, dy = y - a.downY_;
    if (b != MouseButton::Left || b != a.dragButton_ || dx * dx + dy * dy > kTravelPx * kTravelPx) return;
    if (a.drag_ == D::Channel) return open(a, (mathNamed(ui, ui.chanDrag) != nullptr ? "math:" : "ch:") + ui.chanDrag);
    if (a.drag_ == D::TrigLevel || a.drag_ == D::TrigPos) return open(a, "trig");
    if (a.drag_ == D::ScopeCursor) return open(a, "cursors");
    if (a.drag_ == D::ViewMaybe && !ui.view.cursors && !a.viewSpace_) return open(a, "");   // an analysis's empty plot: the analysis itself
    if ((a.drag_ != D::Maybe && a.drag_ != D::ScopePan) || ui.tab != Tab::Scope) return;
    const UiLayout l = layoutUi(ui, a.ed, a.eng);
    for (const Button& bt : l.buttons)
        if (bt.r.has(x, y) && bt.act != Act::PanelGrip) return;
    if (l.fft.h() > 0 && l.fft.has(x, y))
        for (const ScopeMath& m : ui.maths)
            if (m.op == ScopeMath::Op::FFT && m.shown) return open(a, "math:" + m.name);
    if (!l.plot.has(x, y)) return;
    std::string best;   // the trace within 7 pixels of the click
    float bestD = 7;
    if (!ui.xy.on) {
        const Schematic whole = a.ed.whole();
        for (const Curve& c : a.scopeCurves()) {
            const Channel ch = scopeChannel(ui, whole, c.probe);
            if (!ch.shown || c.points.empty()) continue;
            const TraceView v = traceView(c, ch);
            const auto yOf = [&](double value) { return l.plot.y0 + l.plot.h() / 2 - static_cast<float>(v.y(value) * (l.plot.h() / 8.0)); };
            for (const Curve::Point& q : c.points) {
                if (std::abs(l.plot.x0 + static_cast<float>(q.x) * l.plot.w() / 10 - x) > 5) continue;
                const float y1 = yOf(q.lo), y2 = yOf(q.hi);
                const float d = std::max({ std::min(y1, y2) - y, y - std::max(y1, y2), 0.0f });
                if (d < bestD) bestD = d, best = c.probe;
            }
        }
    }
    open(a, best.empty() ? "screen" : (mathNamed(ui, best) != nullptr ? "math:" : "ch:") + best);
}

}  // namespace ohm
