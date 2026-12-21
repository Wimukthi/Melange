// src/app/picture.cpp - the circuit and the plots as pictures to keep or print: the window's own drawing code, recorded,
// in the colours of paper.
#include "picture.h"
#include "scope_cursors.h"
#include "values.h"

#include <algorithm>
#include <utility>

#include "render_internal.h"
#include "settings.h"
#include "symbols.h"
#include "viewer.h"

namespace ohm {

namespace {

/// While it lives, the colours are those of paper: the Paper scheme's, on white, with the wires as dark as the parts.
class Colours {
public:
    explicit Colours(bool paper) {
        for (const ColourDef& c : colourDefs()) was_.emplace_back(c.value, *c.value);
        if (!paper) return;
        const std::vector<Scheme>& all = schemes();
        const auto it = std::find_if(all.begin(), all.end(), [](const Scheme& k) { return k.name == "Paper"; });
        for (const ColourDef& c : colourDefs()) {
            if (it != all.end()) *c.value = it->colours.at(c.key);
            else if (theme::lightness(*c.value) > 0.5) *c.value = theme::mix(*c.value, 0xFF000000u, 0.5);   // the file is gone: light ink gets darker
        }
        if (it == all.end()) {
            for (uint32_t* c : { &theme::kText, &theme::kPart, &theme::kLabel, &theme::kCursor }) *c = 0xFF1F2933u;
            for (uint32_t* c : { &theme::kGrid, &theme::kPlotGrid, &theme::kLine }) *c = 0xFFD6D9DDu;
        }
        theme::kCanvas = theme::kPlot = theme::kPanel = theme::kBg = 0xFFFFFFFFu;
        theme::kWireIdle = theme::kWireZero = theme::kPart;
    }
    ~Colours() {
        for (const auto& [p, v] : was_) *p = v;
    }
    Colours(const Colours&) = delete;
    Colours& operator=(const Colours&) = delete;

private:
    std::vector<std::pair<uint32_t*, uint32_t>> was_;
};

/// Cuts the picture to what is drawn, with a margin.
void trim(Picture& p, float margin) {
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (const PicShape& s : p.shapes)
        for (const PicPt& q : s.pts) {
            x0 = std::min(x0, q.x - s.width / 2);
            y0 = std::min(y0, q.y - s.width / 2);
            x1 = std::max(x1, q.x + s.width / 2);
            y1 = std::max(y1, q.y + s.width / 2);
        }
    if (x1 < x0) return;
    const float dx = margin - x0, dy = margin - y0;
    for (PicShape& s : p.shapes) {
        for (PicPt& q : s.pts) q.x += dx, q.y += dy;
        s.clip = { s.clip.x0 + dx, s.clip.y0 + dy, s.clip.x1 + dx, s.clip.y1 + dy };
    }
    for (PicText& t : p.texts) t.x += dx, t.y += dy;
    p.w = x1 - x0 + 2 * margin;
    p.h = y1 - y0 + 2 * margin;
}

std::string nameOf(const UiState& s, const Editor& e) {
    if (!e.doc().title.empty()) return e.doc().title;
    return s.fileName.empty() ? std::string("Circuit") : s.fileName;
}

/// The window's state without what only the mouse and a running window show.
UiState still(const UiState& s, bool paper) {
    UiState out = s;
    out.mouseX = out.mouseY = -1;
    out.mode = Mode::Select;
    out.boxing = out.view.boxing = false;
    out.prefs.grid = 3;
    out.prefs.dots = 0;
    if (paper) out.prefs.glow = 0;
    return out;
}

}  // namespace

Picture circuitPicture(const UiState& s, const Editor& e, const Engine& g) {
    Picture p;
    if (e.doc().parts.empty() && e.doc().wires.empty()) return p;
    const bool paper = s.prefs.exportColours == 0;
    const Colours colours(paper);
    UiState u = still(s, paper);
    u.zoom = 18;
    if (paper) u.prefs.wireWidth = symbolStrokeWidth(u.zoom);
    u.originX = u.originY = 0;
    Editor shown;   // the same sheet, with nothing selected
    shown.load(e.whole());
    shown.show(e.path());
    const Engine idle;
    UiLayout l;
    l.canvas = { -1e6f, -1e6f, 1e6f, 1e6f };
    p.title = nameOf(s, e);
    p.background = theme::kCanvas;
    if (!record(p, [&](ID2D1RenderTarget& rt, StyleCache& sc) { drawCanvas(rt, sc, u, l, shown, paper ? idle : g); })) return Picture{};
    if (!p.shapes.empty()) p.shapes.erase(p.shapes.begin());   // the canvas itself
    for (PicShape& k : p.shapes) k.roundCaps = !k.fill;   // wires that meet at a corner close it
    trim(p, 24);
    return p;
}

Picture plotPicture(const UiState& s, const Editor& e, const Engine& g, const std::vector<SimRun>& runs) {
    Picture p;
    const bool paper = s.prefs.exportColours == 0;
    const SimRun* run = s.tab == Tab::Results ? shownRun(s, runs) : nullptr;
    const std::vector<Curve>& curves = s.scopePaused ? s.frozen : g.scope();
    const bool any = std::any_of(curves.begin(), curves.end(), [](const Curve& c) { return !c.points.empty(); });
    if (s.tab == Tab::Results ? run == nullptr || run->running || !run->error.empty()
                              : !any)
        return p;
    const Colours colours(paper);
    UiState u = still(s, paper);
    p.w = 1120;
    p.h = 640;
    p.title = nameOf(s, e);
    p.background = theme::kPanel;
    UiLayout l;
    l.scope = { 12, 12, p.w - 12, p.h - 12 };
    const float top = l.scope.y0 + 26;
    bool table = false;
    const bool ok = record(p, [&](ID2D1RenderTarget& rt, StyleCache& sc) {
        if (run != nullptr) {
            drawText(rt, sc, wide(p.title + "   " + run->title), 20, 14, theme::kText, theme::kFont, p.w - 40);
            Viewer v = u.view;
            if (e.prefix().empty()) syncViewer(v, run, e.doc());
            else syncViewer(v, run, e.whole());
            v.boxing = false;
            table = !viewerShown(v);
            v.active = -1;
            if (table) drawResultTable(rt, sc, { 20, top + 8, p.w - 20, p.h - 12 }, run->data);
            else drawViewer(rt, sc, v, { 12, top - 12, p.w - 12, p.h - 12 }, run->data, static_cast<float>(u.prefs.traceWidth));
        } else {
            std::vector<ValueBlock> blocks = valueBlocks(u, e.whole(), e.probeIds(), nullptr);
            const float x0 = l.scope.x0 + 8, x1 = l.scope.x1 - 8, tall = placeValues(blocks, x1 - x0);
            l.values = { x0, l.scope.y1 - tall, x1, l.scope.y1 };   // all of it: a picture does not scroll
            l.plot = { x0, top, x1, l.values.y0 - 12 };
            double perDiv = 0, zeroDiv = 0;
            cursorTimeBase(u, g, perDiv, zeroDiv);
            drawText(rt, sc, wide(p.title) + L"   " + num(perDiv, "s") + L"/div", 20, 14, theme::kText, theme::kFont, p.w - 40);
            drawScopePanel(rt, sc, u, l, e, g);
        }
    });
    if (!ok) return Picture{};
    if (table) trim(p, 20);
    return p;
}

}  // namespace ohm
