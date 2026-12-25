// src/app/page.cpp - page.h: which page is shown, how its items are placed, and the page of an analysis's trace.
#include "page.h"

#include "scope_math.h"

#include "render_internal.h"
#include "theme.h"
#include "viewer.h"

#include <algorithm>

namespace ohm {

namespace {

bool starts(const std::string& s, const char* with) { return s.rfind(with, 0) == 0; }

float letters(const std::string& s) {
    size_t n = 0;
    for (const char c : s) n += (static_cast<unsigned char>(c) & 0xC0) != 0x80;
    return static_cast<float>(n);
}

/// What a signal's name says.
std::string saysWhat(const std::string& n) {
    if (starts(n, "Zin(")) return "The input's resistance to the signal, over frequency.";
    if (starts(n, "Zout(")) return "The output's own resistance, over frequency.";
    if (n.size() < 4 || n[1] != '(' || n.back() != ')') return "A trace made from others by a formula.";
    const std::string of = n.substr(2, n.size() - 3);
    return n[0] == 'I' ? "The current through " + of + "." : of.find(',') == std::string::npos ? "The voltage at " + of + "." : "The voltage between two points.";
}

void tracePage(PageRows& p, const std::string& name, const UiState& s) {
    const Viewer& v = s.view;
    p.text(saysWhat(name));
    const bool hidden = hiddenTrace(v, name);
    p.choices("In the plot", { { "Shown", hidden ? "add:hide|" + name : "", !hidden, true, "Draw this trace" },
                               { "Hidden", hidden ? "" : "add:hide|" + name, hidden, true, "Leave it out; it keeps its place and colour" } });
    const Pane* pane = nullptr;
    for (const Pane& q : v.panes)
        if (pane == nullptr && std::find(q.signals.begin(), q.signals.end(), name) != q.signals.end()) pane = &q;
    if (pane != nullptr && v.complex) {
        static const char* names[] = { "dB", "Phase", "Size", "Real", "Imaginary" };
        static const char* why[] = { "How strong, in decibels: 0 dB is as strong as the source, -20 dB a tenth.", "How far it lags or leads the source, in degrees.",
                                     "How strong, as a plain number.", "The part in step with the source.", "The part a quarter turn away from the source." };
        static const YPart parts[] = { YPart::Db, YPart::Phase, YPart::Mag, YPart::Re, YPart::Im };
        std::vector<PageChoice> c;
        std::string says;
        for (int k = 0; k < 5; ++k) {
            const bool on = pane->part == parts[k] || (k == 0 && pane->part == YPart::Value);
            c.push_back({ names[k], on ? "" : "page:part|" + std::to_string(k), on, true, why[k] });
            if (on) says = why[k];
        }
        p.choices("Its plot shows", c);
        p.text(says);
    }
    p.heading("With this trace");
    p.act("Read its values", "two lines to drag over the plot", "page:viewcursors");
    p.act("Combine it with another", "a formula: add, divide, a gain in dB", "page:formula|" + name);
    if (s.facts.transient && !s.facts.spectrum) p.act("Show its spectrum (FFT)", "which frequencies are in this run", "an:spectrum");
    p.act("Give it a plot of its own", "below, with a scale of its own", "newpane:" + name, v.panes.size() < 6);
    p.act("Remove it from the plot", "+ Add brings it back", "add:drop|" + name);
}

}  // namespace

PageItem& PageRows::add(PageItem::Kind kind, const std::string& t, Rc r) {
    PageItem it;
    it.kind = kind;
    it.text = t;
    it.r = r;
    out.push_back(std::move(it));
    return out.back();
}

void PageRows::heading(const std::string& t) {
    y += 8;
    add(PageItem::Kind::Heading, t, { x0, y, x1, y + 20 });
    y += 24;
}

void PageRows::text(const std::string& utf8) { wrap(utf8, PageItem::Kind::Text); }

void PageRows::said(const std::string& utf8, bool mine) {
    for (size_t at = 0; at < utf8.size();) {
        const size_t end = std::min(utf8.find('\n', at), utf8.size());
        std::string line = utf8.substr(at, end - at), plain;
        at = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        const size_t from = line.find_first_not_of(" #");
        if (from == std::string::npos) continue;
        line.erase(0, from);
        if (line.rfind("- ", 0) == 0 || line.rfind("* ", 0) == 0) line = "\xE2\x80\xA2 " + line.substr(2);
        for (size_t k = 0; k < line.size(); ++k)   // the marks of bold and code
            if (line.compare(k, 2, "**") == 0) ++k;
            else if (line[k] != '`') plain += line[k];
        if (!plain.empty()) wrap(plain, mine ? PageItem::Kind::Mine : PageItem::Kind::Said);
    }
}

void PageRows::wrap(const std::string& utf8, PageItem::Kind kind) {   // about 5.2 px a letter
    const float room = std::max(20.0f, (x1 - x0) / (kind == PageItem::Kind::Text ? 5.25f : 5.6f));
    std::string line;
    const auto put = [&]() {
        add(kind, line, { x0, y, x1, y + 16 });
        y += 16;
        line.clear();
    };
    for (size_t at = 0; at < utf8.size();) {
        const size_t end = std::min(utf8.find(' ', at), utf8.size());
        const std::string word = utf8.substr(at, end - at);
        if (!line.empty() && letters(line) + 1 + letters(word) > room) put();
        line += (line.empty() ? "" : " ") + word;
        at = end + 1;
    }
    if (!line.empty()) put();
    y += 4;
}

void PageRows::choices(const std::string& label, const std::vector<PageChoice>& c) {
    if (!label.empty()) {
        add(PageItem::Kind::Label, label, { x0, y, x1, y + 18 });
        y += 19;
    }
    float x = x0;
    for (const PageChoice& k : c) {
        const float w = std::min(letters(k.text) * 6.3f + 18, x1 - x0);
        if (x + w > x1 + 0.5f && x > x0) x = x0, y += 27;
        PageItem& it = add(PageItem::Kind::Chip, k.text, { x, y, x + w, y + 24 });
        it.cmd = k.cmd;
        it.on = k.on;
        it.enabled = k.enabled;
        it.tip = k.tip;
        x += w + 4;
    }
    y += 30;
}

void PageRows::stepper(const std::string& label, const std::string& value, const std::string& edit, const std::string& less, const std::string& more,
                       const std::string& tip, const PageChoice* extra) {
    add(PageItem::Kind::Label, label, { x0, y, x1, y + 18 });
    y += 19;
    const float end = extra != nullptr ? x1 - (letters(extra->text) * 6.3f + 18) - 6 : x1;
    PageItem& a = add(PageItem::Kind::Chip, "\xE2\x88\x92", { x0, y, x0 + 26, y + 26 });
    a.cmd = less;
    a.tip = "One step less";
    PageItem& b = add(PageItem::Kind::Box, value, { x0 + 29, y, end - 29, y + 26 });
    b.cmd = "page:edit|" + edit;
    b.tip = tip;
    b.less = less;
    b.more = more;
    PageItem& c = add(PageItem::Kind::Chip, "+", { end - 26, y, end, y + 26 });
    c.cmd = more;
    c.tip = "One step more";
    if (extra != nullptr) {
        PageItem& d = add(PageItem::Kind::Chip, extra->text, { end + 6, y, x1, y + 26 });
        d.cmd = extra->cmd;
        d.on = extra->on;
        d.enabled = extra->enabled;
        d.tip = extra->tip;
    }
    y += 32;
}

void PageRows::box(const std::string& label, const std::string& value, const std::string& edit, const std::string& tip, bool enabled) {
    if (!label.empty()) {
        add(PageItem::Kind::Label, label, { x0, y, x1, y + 18 });
        y += 19;
    }
    PageItem& b = add(PageItem::Kind::Box, value, { x0, y, x1, y + 26 });
    b.cmd = "page:edit|" + edit;
    b.tip = tip;
    b.enabled = enabled;
    y += 32;
}

void PageRows::act(const std::string& t, const std::string& note, const std::string& cmd, bool enabled) {
    PageItem& it = add(PageItem::Kind::Do, t, { x0, y, x1, y + 36 });
    it.note = note;
    it.cmd = cmd;
    it.enabled = enabled;
    it.tip = t + ": " + note;
    y += 39;
}

std::string pageTopic(const UiState& s, const Editor& e) {
    const std::string& t = s.topic;
    if (starts(t, "ai:") && e.selectedParts().empty() && e.selectedWires().empty()) return t;
    if (t.empty() || !e.selectedParts().empty() || !e.selectedWires().empty()) return "";
    if (starts(t, "trace:")) {
        if (!tabShown(s, Tab::Results) || !viewerShown(s.view)) return "";
        for (const TraceBox& b : traceBoxes(s.view))
            if (b.name == t.substr(6)) return t;
        return "";
    }
    if (!tabShown(s, Tab::Scope)) return "";
    if (starts(t, "math:")) return mathNamed(s, t.substr(5)) != nullptr ? t : "";
    if (!starts(t, "ch:")) return t;
    const std::vector<std::string> ids = e.probeIds();
    return std::find(ids.begin(), ids.end(), t.substr(3)) != ids.end() ? t : "";
}

Page pageOf(const UiState& s, const Editor& e, const Engine& g, Rc panel, bool values) {
    Page page;
    const std::string topic = pageTopic(s, e);
    if (topic.empty()) return page;
    PageRows p;
    p.x0 = panel.x0 + 10;
    p.x1 = panel.x1 - 10;
    {
        PageItem& close = p.add(PageItem::Kind::Close, "\xC3\x97", { panel.x1 - 30, panel.y0 + 6, panel.x1 - 8, panel.y0 + 28 });
        close.cmd = "page:close";
        close.tip = "Close these settings (Esc)";
    }
    p.add(PageItem::Kind::Title, "", { p.x0, panel.y0 + 7, panel.x1 - 34, panel.y0 + 28 });
    p.y = panel.y0 + 36;
    if (starts(topic, "trace:")) {
        const std::string name = topic.substr(6);
        p.out.back().text = name;
        for (const TraceBox& b : traceBoxes(s.view))
            if (b.name == name) p.out.back().colour = b.index;
        tracePage(p, name, s);
    } else if (!aiPage(p, topic, s, e, g) && !scopePage(p, topic, s, e, g, values)) {
        return page;
    }
    // What is in sight: whole items between the title and the panel's own button; a line at the end says there is more.
    const float top = panel.y0 + 34, foot = panel.y1 - 40;
    page.over = std::max(0.0f, p.y - foot);
    if (page.over > 0) page.over += 18;
    const float bottom = page.over > 0 ? foot - 18 : foot, down = std::clamp(s.pageScroll, 0.0f, page.over);
    for (PageItem& it : p.out) {
        if (it.kind != PageItem::Kind::Title && it.kind != PageItem::Kind::Close) {
            it.r.y0 -= down;
            it.r.y1 -= down;
            if (it.r.y0 < top - 1 || it.r.y1 > bottom + 1) continue;
        }
        page.items.push_back(std::move(it));
    }
    if (page.over > 0) {
        PageItem more;
        more.text = down < page.over - 1 ? "\xE2\x96\xBE  More below: turn the wheel here" : "\xE2\x96\xB4  Turn the wheel to go back up";
        more.r = { p.x0, foot - 16, p.x1, foot };
        page.items.push_back(more);
    }
    return page;
}

}  // namespace ohm
