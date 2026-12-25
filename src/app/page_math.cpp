// src/app/page_math.cpp - the pages of the scope's math (page.h): "math", where a new trace or spectrum is made from the
// others, and one page for each that is there ("math:M1"): what it shows, its scale, what to do with it.
#include "page_parts.h"

#include "formula.h"
#include "scope_math.h"

namespace ohm {

namespace {

using Op = ScopeMath::Op;
struct Kind { Op op; const char* why; const char* says; };
const Kind kKinds[] = { { Op::Add, "both together", "Both together." },
                        { Op::Sub, "the difference: the voltage across a part", "The difference: with a probe at each end of a part, the voltage across it." },
                        { Op::Mul, "voltage times current: the power", "Voltage times current gives the power." },
                        { Op::Div, "how many times bigger one is: the gain", "How many times bigger one is: the gain." } };

/// a and b as the screen reads them: those chosen when they are there, else the first and the second.
ScopeMath resolved(ScopeMath m, const Ids& ids) {
    if (!has(ids, m.a)) m.a = ids.empty() ? "" : ids[0];
    if (!has(ids, m.b)) m.b = ids.size() > 1 ? (ids[0] == m.a ? ids[1] : ids[0]) : m.a;
    return m;
}

void pick(PageRows& p, const std::string& label, const std::string& cmd, const Ids& ids, const std::string& now) {
    std::vector<PageChoice> n;
    for (const std::string& id : ids) n.push_back(choice(id, cmd + "|" + id, id == now));
    p.choices(label, n);
}

void spectrumPage(PageRows& p, const ScopeMath& m, const Ids& ids) {
    p.text("Which frequencies are in the trace, and how strong each one is.");
    pick(p, "Of the trace", "math:a|" + m.name, ids, resolved(m, ids).a);
    const std::string log = "math:log|" + m.name;
    p.choices("Frequencies across", { choice("In decades", log, m.logFreq, "10, 100, 1000 Hz equally far apart: for wide ranges"),
                                      choice("Evenly", log, !m.logFreq, "Each hertz as wide as the next: for harmonics") });
    static const char* fit[] = { "Sharpest peaks, but they smear when the screen does not hold whole periods.", "Good for most signals.",
                                 "Like Hann, with a little less smear close by.", "Little smear: small peaks beside big ones.",
                                 "Least smear: very small peaks beside big ones.", "Truest heights: to read how strong a peak is." };
    std::vector<PageChoice> w;
    for (int i = 0; i < 6; ++i) w.push_back(choice(windowName(i), "math:win|" + m.name + "|" + std::to_string(i), m.window == i, fit[i]));
    p.choices("Window: how the ends are smoothed", w);
    p.text(fit[std::clamp(m.window, 0, 5)]);
    p.text("For finer steps between frequencies, show more time on the screen.");
}

}  // namespace

void newMathPage(PageRows& p, const UiState& s, const Editor& e) {
    const Ids ids = traceIds(s, e.probeIds());
    p.text("A new trace worked out from the ones on the screen, all the time.");
    if (ids.empty()) return p.text("Add a trace first: + Add under the screen.");
    const bool room = s.maths.size() < kMaxMaths;
    if (!room) p.text("Eight are there, which is the most: remove one first.");
    ScopeMath d = resolved(s.mathDraft, ids);
    if (ids.size() > 1) {
        p.heading("From two traces");
        pick(p, "First trace", "math:a|", ids, d.a);
        pick(p, "Second trace", "math:b|", ids, d.b);
        for (const Kind& k : kKinds) {
            d.op = k.op;
            p.act("Add " + mathLabel(d, ids), k.why, std::string("math:new|") + mathOpKey(k.op), room);
        }
    } else {
        p.text("To combine two traces, add a second one: + Add under the screen.");
    }
    p.heading("Or a formula");
    p.box("", "Type one, such as 2 * " + ids[0], "newformula", "Click, then type: examples to pick from appear beside it", room);
    p.act("Write it for me", "an AI does, from your words", "ai:write|new", room);
    p.heading("Or the frequencies in a trace");
    for (const std::string& id : ids)
        if (std::none_of(s.maths.begin(), s.maths.end(), [&](const ScopeMath& m) { return m.op == Op::FFT && resolved(m, ids).a == id; }))
            p.act("Add the spectrum of " + id, "how strong each frequency is", "page:fft|" + id, room);
    if (s.maths.empty()) return;
    p.heading("There already");
    for (const ScopeMath& m : s.maths)
        p.act(m.op == Op::FFT ? "Spectrum of " + resolved(m, ids).a : m.name + " = " + mathLabel(m, mathSources(s, e.probeIds(), m.name)), "its settings", "page:open|math:" + m.name);
}

void mathPage(PageRows& p, const std::string& name, const UiState& s, const Editor& e, const Engine& g, bool values) {
    const ScopeMath* at = mathNamed(s, name);
    if (at == nullptr) return;
    const Ids ids = mathSources(s, e.probeIds(), name);
    const ScopeMath& m = *at;
    const bool room = s.maths.size() < kMaxMaths;
    const std::string show = "math:show|" + name, gone = "math:remove|" + name;
    if (m.op == Op::FFT) {
        spectrumPage(p, m, ids);
        p.heading("With this spectrum");
        p.act("Add another", "of a second trace, over this one", "page:open|math", room);
        p.act(m.shown ? "Hide it" : "Show it again", "the square in its box does the same", show);
        p.act("Remove it", "its trace stays", gone);
        return;
    }
    ScopeMath o = resolved(m, ids);
    std::vector<PageChoice> c;
    std::string says = "Worked out at every moment of the screen.";
    for (const Kind& k : kKinds) {
        o.op = k.op;
        c.push_back(choice(mathLabel(o, ids), "math:op|" + name + "|" + mathOpKey(k.op), m.op == k.op, k.says, ids.size() > 1));
        if (m.op == k.op) says = k.says;
    }
    c.push_back(choice("A formula", "math:op|" + name + "|formula", m.op == Op::Formula, "The same written out, to change as you like"));
    p.choices("What it shows", c);
    Channel ch = scopeChannel(s, e.whole(), name);
    double vpd = ch.vdiv;
    if (values) {
        const ScopeTraces t = scopeTraces(s, e.whole(), s.scopePaused ? s.frozen : g.scope(), shownPerDiv(s, g));
        for (size_t k = 0; k < t.curves.size(); ++k)
            if (t.curves[k].probe == name) {
                ch = t.chans[k];
                if (!t.curves[k].points.empty()) vpd = t.views[k].vpd;
            }
    }
    if (m.op == Op::Formula) {
        const std::string wrong = formulaProblem(m.expr, ids);
        p.box("Formula", m.expr, "formula", "Click to change it", true);
        p.text(wrong.empty() ? says : wrong + ".");
    } else {
        p.text(says);
        if (ids.size() > 1) {
            pick(p, "First trace", "math:a|" + name, ids, o.a);
            pick(p, "Second trace", "math:b|" + name, ids, o.b);
        }
    }
    scaleRows(p, name, ch, vpd);
    p.heading("With this trace");
    p.act("Measure it", "its frequency, RMS, mean ...", "page:src|" + name);
    p.act("Show its spectrum (FFT)", "which frequencies are in it", "page:fft|" + name);
    p.act("Combine it with another", "a new trace from both", "page:math|" + name, room);
    p.act("Keep a copy of it", "to compare with after a change", "page:keep|" + name, s.refs.size() < kMaxRefs);
    p.act("Read values on it", "two level lines to drag", "page:levels|" + name);
    p.act(m.shown ? "Hide it" : "Show it again", "the square in its box does the same", show);
    p.act("Remove it", "the traces it is made of stay", gone);
}

}  // namespace ohm
