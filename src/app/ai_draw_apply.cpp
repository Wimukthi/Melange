// src/app/ai_draw_apply.cpp - ai_draw.h: the drawn circuit on the page as a small picture, opened as a new document, or
// put beside the drawing that is there, with names of its own.
#include "ai_draw.h"

#include "app_internal.h"
#include "component_geom.h"
#include "page.h"
#include "render_internal.h"

#include <algorithm>
#include <cctype>
#include <climits>
#include <map>
#include <set>

namespace ohm {

struct DrawPreview {
    UiState ui;                                 ///< no window's: only its zoom, place and settings are used
    Editor sheet;
    Engine idle;
    Box box;
};

namespace {

/// Half a grid unit around everything that is drawn.
Box around(const Schematic& s) {
    Box b{ 1e9, 1e9, -1e9, -1e9 };
    const auto add = [&](double x0, double y0, double x1, double y1) { b = { std::min(b.x0, x0), std::min(b.y0, y0), std::max(b.x1, x1), std::max(b.y1, y1) }; };
    for (const Part& p : s.parts) {
        Box q = partBox(p);
        if (p.type == Part::Type::Probe) q.x1 += 3, q.y0 -= 2.5;   // its name
        add(q.x0, q.y0, q.x1, q.y1);
    }
    for (const Wire& w : s.wires) add(std::min(w.a.x, w.b.x), std::min(w.a.y, w.b.y), std::max(w.a.x, w.b.x), std::max(w.a.y, w.b.y));
    if (b.x1 < b.x0) return {};
    return { b.x0 - 0.5, b.y0 - 0.5, b.x1 + 0.5, b.y1 + 0.5 };
}

std::string low(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

/// A name that is not taken: "out", "out_2" ...
std::string freeName(const std::string& name, std::set<std::string>& taken) {
    std::string n = name;
    for (int k = 2; !taken.insert(low(n)).second; ++k) n = name.substr(0, 34) + "_" + std::to_string(k);
    return n;
}

using Names = std::map<std::string, std::string>;   ///< lower case -> the new name

/// A formula with the nets in its v(...) and the parts in its i(...) called by their new names.
std::string renamed(const std::string& e, const Names& nets, const Names& parts) {
    std::string out;
    for (size_t p = 0; p < e.size();) {
        const char f = static_cast<char>(std::tolower(static_cast<unsigned char>(e[p])));
        const bool word = p > 0 && (std::isalnum(static_cast<unsigned char>(e[p - 1])) || e[p - 1] == '_');
        const size_t close = (f == 'v' || f == 'i') && !word && p + 1 < e.size() && e[p + 1] == '(' ? e.find(')', p) : std::string::npos;
        if (close == std::string::npos) {
            out += e[p++];
            continue;
        }
        out += e.substr(p, 2);
        std::string arg;
        for (size_t q = p + 2; q <= close; ++q) {
            if (e[q] != ',' && e[q] != ')') {
                arg += e[q];
                continue;
            }
            std::erase(arg, ' ');
            const Names& in = f == 'v' ? nets : parts;
            const auto it = in.find(low(arg));
            out += (it == in.end() ? arg : it->second) + e[q];
            arg.clear();
        }
        p = close + 1;
    }
    return out;
}

/// The page again, after a document came or its sheet changed; the whole circuit in sight.
void settled(App& a, const std::string& said) {
    fitView(a.ui, a.ed, a.eng);
    const Rc c = layoutUi(a.ui, a.ed, a.eng).canvas;   // a little smaller: the names beside the outermost parts
    const float k = 0.92f, x = (c.x0 + c.x1) / 2, y = (c.y0 + c.y1) / 2;
    a.ui.zoom *= k;
    a.ui.originX = x + (a.ui.originX - x) * k;
    a.ui.originY = y + (a.ui.originY - y) * k;
    FrameDesk::open(a, "ai:draw");
    a.ui.room.draw.placed = said;
}

}  // namespace

std::shared_ptr<const DrawPreview> drawPreview(const Schematic& s, const UiState& like) {
    auto v = std::make_shared<DrawPreview>();
    v->sheet.load(s);
    v->box = around(s);
    v->ui.prefs = like.prefs;
    v->ui.prefs.grid = 3;   // none
    v->ui.prefs.dots = v->ui.prefs.glow = v->ui.prefs.showNames = v->ui.prefs.showValues = 0;
    return v;
}

void drawPreviewRow(PageRows& p, const std::shared_ptr<const DrawPreview>& v) {
    if (v == nullptr || v->sheet.doc().parts.empty()) return;
    const double w = v->box.x1 - v->box.x0, h = v->box.y1 - v->box.y0;
    const float high = std::clamp(static_cast<float>((p.x1 - p.x0) * h / w), 70.0f, 210.0f);
    PageItem& it = p.add(PageItem::Kind::Drawn, "", { p.x0, p.y, p.x1, p.y + high });
    it.draw = [v, w, h](ID2D1RenderTarget& rt, StyleCache& sc, const Rc& r) {
        UiState u = v->ui;
        UiLayout l;
        l.canvas = r;
        u.zoom = std::min(r.w() / w, r.h() / h);
        u.originX = (r.x0 + r.x1) / 2 - (v->box.x0 + w / 2) * u.zoom;
        u.originY = (r.y0 + r.y1) / 2 - (v->box.y0 + h / 2) * u.zoom;
        rt.PushAxisAlignedClip(D2D1::RectF(r.x0, r.y0, r.x1, r.y1), D2D1_ANTIALIAS_MODE_ALIASED);
        drawCanvas(rt, sc, u, l, v->sheet, v->idle);
        rt.PopAxisAlignedClip();
    };
    p.y += high + 6;
}

void drawOpen(App& a) {
    AiDrawState& d = a.ui.room.draw;
    if (!d.shown || !d.last.drawn) return;
    const int before = d.documents;
    a.newFile();   // asks about changes that are not saved
    if (d.documents == before) return;
    Schematic s = d.last.sheet;
    const double div = s.secondsPerDiv;
    aiAdopt(a, std::move(s), "Opened. It is not saved yet");
    a.eng.setSecondsPerDiv(div);
    settled(a, "It is open, and not saved yet. Say below what should be different.");
}

void drawAdd(App& a) {
    const AiDrawState& d = a.ui.room.draw;
    if (!d.shown || !d.last.drawn || !a.ed.prefix().empty() || a.ed.doc().parts.empty()) return;
    aiAdopt(a, drawingBeside(a.ed.whole(), d.last.sheet), "Added beside your drawing. Undo takes it away");
    settled(a, "It is beside your drawing. Undo takes it away.");
}

Schematic drawingBeside(const Schematic& base, const Schematic& more) {
    Schematic out = base;
    std::set<std::string> ids, labels;
    for (const Part& p : base.parts) {
        ids.insert(low(p.comp.id));
        if (p.type == Part::Type::Label) labels.insert(low(p.comp.expr));
    }
    for (const Analysis& q : base.analyses) labels.insert(low(q.output));
    Names nets, parts;
    for (const Part& p : more.parts) {   // a prefix and the next number: R3, not R1_2
        std::string stem = p.comp.id;
        while (stem.size() > 1 && std::isdigit(static_cast<unsigned char>(stem.back()))) stem.pop_back();
        std::string id = p.comp.id;
        for (int k = 1; ids.count(low(id)) != 0; ++k) id = stem + (std::isdigit(static_cast<unsigned char>(stem.back())) ? "_" : "") + std::to_string(k);
        ids.insert(low(id));
        parts[low(p.comp.id)] = id;
        if (p.type == Part::Type::Label && p.comp.expr != "0" && nets.count(low(p.comp.expr)) == 0) nets[low(p.comp.expr)] = freeName(p.comp.expr, labels);
    }
    // Below what is there, or to its right: where the whole stays closest to the shape of a screen.
    const Box a = around(base), b = around(more);
    const double right = (a.x1 - a.x0) + (b.x1 - b.x0), down = (a.y1 - a.y0) + (b.y1 - b.y0);
    const bool below = right / std::max(a.y1 - a.y0, b.y1 - b.y0) > 1.8 * std::max(a.x1 - a.x0, b.x1 - b.x0) / down;
    const Pt by = below ? snapPt({ a.x0 - b.x0, a.y1 - b.y0 + 5 }) : snapPt({ a.x1 - b.x0 + 6, a.y0 - b.y0 });
    const auto moved = [&](Pt p) { return Pt{ p.x + by.x, p.y + by.y }; };
    for (Part p : more.parts) {
        p.comp.id = parts[low(p.comp.id)];
        p.pos = moved(p.pos);
        if (p.type == Part::Type::Label && p.comp.expr != "0") p.comp.expr = nets[low(p.comp.expr)];
        if (p.type == Part::Type::Probe && !p.comp.model.empty()) p.comp.model = parts[low(p.comp.model)];
        for (std::string& r : p.comp.refs)
            if (const auto it = parts.find(low(r)); it != parts.end()) r = it->second;
        if (p.type == Part::Type::Component && p.comp.type == "B") p.comp.expr = renamed(p.comp.expr, nets, parts);
        out.parts.push_back(std::move(p));
    }
    for (const Wire& w : more.wires) out.wires.push_back({ moved(w.a), moved(w.b), w.bus });
    for (const Subcircuit& s : more.subckts)
        if (std::none_of(out.subckts.begin(), out.subckts.end(), [&](const Subcircuit& h) { return low(h.name) == low(s.name); })) out.subckts.push_back(s);
    out.dt = std::min(base.dt, more.dt);   // the faster of the two needs it
    if (out.title.empty()) out.title = more.title;
    return out;
}

}  // namespace ohm
