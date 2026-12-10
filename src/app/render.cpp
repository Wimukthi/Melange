// src/app/render.cpp - the Renderer: panels, buttons, the properties and the status bar, and the
// number texts every render file uses.  All drawing goes through ID2D1RenderTarget.
#include "render_internal.h"
#include "../core/sch_analysis.h"

#include "symbols.h"

#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <string>
#include <vector>

namespace ohm {

using Microsoft::WRL::ComPtr;

std::wstring wide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

namespace {

/// The number part of a formatValue result: "1.5k" becomes "1.5 k", "100u" becomes "100 µ".
/// Plain numbers, "inf" and "nan" stay as they are.
std::wstring prettyNumber(const std::string& s) {
    static const char prefixes[] = "fpnumkMGT";
    if (s.size() >= 2 && std::isdigit(static_cast<unsigned char>(s[s.size() - 2])) &&
        std::strchr(prefixes, s[s.size() - 1]) != nullptr) {
        const char p = s[s.size() - 1];
        std::wstring out = wide(s.substr(0, s.size() - 1));
        out += L" ";
        out += p == 'u' ? L'\u00B5' : static_cast<wchar_t>(p);
        return out;
    }
    return wide(s);
}

/// Number and unit: "68 k" + "Ohm" is "68 kΩ", "12" + "V" is "12 V".
std::wstring withUnit(const std::wstring& number, const std::string& unit) {
    if (unit.empty()) return number;
    std::wstring u = unit == "Ohm" ? L"\u03A9" : wide(unit);
    for (size_t at = u.find(L"degC"); at != std::wstring::npos; at = u.find(L"degC")) u.replace(at, 4, L"\u00B0C");
    const bool prefix = number.size() >= 2 && number[number.size() - 2] == L' ';
    return prefix ? number + u : number + L" " + u;
}

/// A Field's text and unit as they are shown: "68 kΩ", "50 %".
std::wstring prettyField(const Field& f) {
    if (f.key == "id") return wide(f.text);  // a name is not a number
    return withUnit(prettyNumber(f.text), f.unit);
}

}  // namespace

std::wstring num(double v, const char* unit) {
    return withUnit(prettyNumber(formatValue(v, "")), unit ? unit : "");
}

std::wstring mainValue(const Component& c) {
    const TypeInfo* ti = findType(c.type);
    if (ti == nullptr) return {};
    if (!ti->mainParam.empty()) {
        std::wstring refs;   // F H: "V1 "; K: "L1-L2 "
        for (size_t k = 0; k < c.refs.size(); ++k) refs += (k == 0 ? L"" : L"\u2013") + wide(c.refs[k]);
        if (!refs.empty()) refs += L"  ";
        for (const ParamDef& pd : ti->params)
            if (pd.name == ti->mainParam) return refs + num(c.get(pd.name) * pd.display, pd.unit.c_str());
        return refs;
    }
    if (c.type == "V" || c.type == "I") {
        Wave w;
        try {
            w = c.wave();
        } catch (const CircuitError&) {
            return L"?";   // PWL points that do not read; the simulation says why
        }
        const char* unit = c.type == "V" ? "V" : "A";
        if (w.type == Wave::Type::DC) return num(w.offset, unit);
        if (w.type == Wave::Type::Pulse)
            return num(w.v1, unit) + L"\u2192" + num(w.v2, unit) + (w.per > 0 ? L" " + num(1 / w.per, "Hz") : std::wstring(L" once"));
        if (w.type == Wave::Type::Pwl) return L"PWL " + std::to_wstring(w.points.size()) + L" points" + (w.repeat ? L", repeating" : L"");
        return num(w.amplitude, unit) + L" " + num(w.freq, "Hz");
    }
    if (c.type == "Switch") return c.get("closed") != 0 ? L"closed" : L"open";
    if (c.type == "X") return wide(c.subckt);   // the name of its definition
    if (!c.model.empty()) return wide(c.model);   // a diode or transistor from the library
    if (c.type == "B") {   // the expression, shortened
        const std::wstring e = (c.get("output") != 0 ? L"I = " : L"V = ") + wide(c.expr);
        return e.size() > 32 ? e.substr(0, 31) + L"…" : e;
    }
    return {};  // D, NPN, PNP, NMOS, OpAmp: the id alone is enough
}

namespace {

/// Draws centred text inside a rect, clipped to it.
void drawCentered(ID2D1RenderTarget& rt, StyleCache& sc, const std::wstring& s, Rc r, uint32_t color, float size,
                  DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_NORMAL) {
    float w = 0, h = 0;
    textSize(sc, s, size, weight, w, h);
    drawText(rt, sc, s, r.x0 + (r.w() - w) / 2, r.y0 + (r.h() - h) / 2, color, size, r.w(), weight);
}

/// A panel: the background and one border edge (0 top, 1 right, 2 bottom, 3 left).
void panel(ID2D1RenderTarget& rt, StyleCache& sc, Rc r, int edge) {
    rt.FillRectangle(D2D1::RectF(r.x0, r.y0, r.x1, r.y1), sc.brush(rt, theme::kPanel));
    ID2D1SolidColorBrush* line = sc.brush(rt, theme::kLine);
    if (!line) return;
    const float w = 1.0f;
    if (edge == 0) rt.DrawLine({r.x0, r.y0 + w / 2}, {r.x1, r.y0 + w / 2}, line, w);
    else if (edge == 1) rt.DrawLine({r.x1 - w / 2, r.y0}, {r.x1 - w / 2, r.y1}, line, w);
    else if (edge == 2) rt.DrawLine({r.x0, r.y1 - w / 2}, {r.x1, r.y1 - w / 2}, line, w);
    else rt.DrawLine({r.x0 + w / 2, r.y0}, {r.x0 + w / 2, r.y1}, line, w);
}

/// The name of a part for the properties title: the title of its type.
std::wstring partName(Part::Type type, const std::string& typeName) {
    if (type == Part::Type::Ground) return L"Ground";
    if (type == Part::Type::Probe) return L"Probe";
    if (type == Part::Type::Label) return L"Net label";
    if (type == Part::Type::Note) return L"Text note";
    if (const TypeInfo* ti = findType(typeName)) return wide(ti->title);
    return L"Part";
}

bool isPaletteAct(Act a) {
    return a == Act::Select || a == Act::Wire || a == Act::PlaceKind || a == Act::PlaceGround ||
           a == Act::PlaceProbe || a == Act::PlaceLabel || a == Act::PlaceNote;
}

/// A plain button: the toolbar and the scope controls.  No shortcut text: the status bar shows
/// the tip and the shortcut of the button under the mouse instead.
void drawPlainButton(ID2D1RenderTarget& rt, StyleCache& sc, const Button& b, bool hover) {
    const uint32_t fill = b.on ? theme::mix(theme::kPanel, theme::kAccent, 0.22)
                               : theme::mix(theme::kPanel, theme::kText, hover ? 0.14f : 0.07f);
    rt.FillRectangle(D2D1::RectF(b.r.x0, b.r.y0, b.r.x1, b.r.y1), sc.brush(rt, fill));
    rt.DrawRectangle(D2D1::RectF(b.r.x0 + 0.5f, b.r.y0 + 0.5f, b.r.x1 - 0.5f, b.r.y1 - 0.5f),
                     sc.brush(rt, b.on ? theme::kAccent : theme::kLine), 1.0f);
    const uint32_t color = !b.enabled ? theme::kDim : theme::mix(theme::kPanel, theme::kText, 0.85);
    drawCentered(rt, sc, wide(b.label), b.r, color, theme::kFont);
}

/// One palette cell: symbol, name and key.
void drawPaletteCell(ID2D1RenderTarget& rt, StyleCache& sc, const Button& b, bool hover) {
    uint32_t bg = theme::kPanel;
    if (b.on) bg = theme::mix(theme::kPanel, theme::kAccent, 0.2);
    else if (hover) bg = theme::mix(theme::kPanel, theme::kText, 0.08);
    rt.FillRectangle(D2D1::RectF(b.r.x0, b.r.y0, b.r.x1, b.r.y1), sc.brush(rt, bg));
    if (b.on)
        rt.DrawRectangle(D2D1::RectF(b.r.x0 + 0.5f, b.r.y0 + 0.5f, b.r.x1 - 0.5f, b.r.y1 - 0.5f),
                         sc.brush(rt, theme::kAccent), 1.0f);
    const float cx = b.r.x0 + b.r.w() / 2, cy = b.r.y0 + 19;
    const uint32_t inkColor = b.on ? theme::kAccent : theme::kText;
    if (b.act == Act::Select) {  // a small pointer
        const D2D1_POINT_2F p[4] = {{cx - 5, cy - 7}, {cx - 5, cy + 7}, {cx - 1, cy + 3}, {cx + 4, cy + 6}};
        ID2D1SolidColorBrush* ptrInk = sc.brush(rt, inkColor);
        for (int i = 0; i < 3; ++i) rt.DrawLine(p[i], p[i + 1], ptrInk, 1.6f);
        rt.DrawLine(p[3], p[0], ptrInk, 1.6f);
    } else if (b.act == Act::Wire) {  // a wire with two ends
        rt.DrawLine({cx - 14, cy}, {cx + 14, cy}, sc.brush(rt, inkColor), 2.0f);
        rt.FillEllipse(D2D1::Ellipse({cx - 14, cy}, 2.2f, 2.2f), sc.brush(rt, inkColor));
        rt.FillEllipse(D2D1::Ellipse({cx + 14, cy}, 2.2f, 2.2f), sc.brush(rt, inkColor));
    } else if (b.act == Act::PlaceLabel || b.act == Act::PlaceNote) {
        drawAnnotation(rt, sc, b.act == Act::PlaceLabel ? Part::Type::Label : Part::Type::Note, b.act == Act::PlaceLabel ? "net" : "Abc", cx - 12, cy, 0, 15,
                       inkColor);
    } else {
        SymbolSpec d;
        d.cx = cx;
        d.cy = cy;
        d.scale = 5.5;
        d.type = b.kind;
        d.probe = b.act == Act::PlaceProbe;
        d.ground = b.act == Act::PlaceGround;
        d.ink = sc.brush(rt, inkColor);
        d.width = 1.5f;
        if (d.probe) d.ink = sc.brush(rt, theme::traceColor(0));
        drawSymbol(rt, d);
    }
    drawCentered(rt, sc, wide(b.label), {b.r.x0, b.r.y0 + 30, b.r.x1, b.r.y0 + 44},
                 b.on ? theme::kText : theme::kDim, theme::kFontTiny);
    const std::wstring key = wide(b.key);
    float kw = 0, kh = 0;
    textSize(sc, key, theme::kFontTiny, DWRITE_FONT_WEIGHT_NORMAL, kw, kh);
    drawText(rt, sc, key, b.r.x1 - kw - 4, b.r.y0 + 2, theme::kDim, theme::kFontTiny, b.r.w() - 6);
}

/// One row of the properties panel: the label on the left, the value on the right, both
/// vertically centred in the row.
void drawFieldRow(ID2D1RenderTarget& rt, StyleCache& sc, const Button& b, const Editor& e, const UiState& s,
                  bool hover) {
    const PanelTarget t = panelTarget(s, e);
    std::wstring value;
    bool editing = false;
    for (const Field& f : panelFields(s, e)) {
        if (f.key != b.key) continue;
        value = prettyField(f);
        if (f.choice) value += L" \u25B8";  // a small marker for choice fields
        editing = s.editPart == (t.part >= 0 ? t.part : kAnalysisEdit) && s.editKey == b.key;
        break;
    }
    const uint32_t bg = editing ? theme::mix(theme::kPanel, theme::kAccent, 0.15)
                                : theme::mix(theme::kPanel, theme::kText, hover ? 0.10f : 0.04f);
    rt.FillRectangle(D2D1::RectF(b.r.x0, b.r.y0, b.r.x1, b.r.y1), sc.brush(rt, bg));
    if (editing)
        rt.DrawRectangle(D2D1::RectF(b.r.x0 + 0.5f, b.r.y0 + 0.5f, b.r.x1 - 0.5f, b.r.y1 - 0.5f),
                         sc.brush(rt, theme::kAccent), 1.0f);
    float lw = 0, lh = 0, vw = 0, vh = 0;
    textSize(sc, wide(b.label), theme::kFontSmall, DWRITE_FONT_WEIGHT_NORMAL, lw, lh);
    textSize(sc, value, theme::kFont, DWRITE_FONT_WEIGHT_NORMAL, vw, vh);
    drawText(rt, sc, wide(b.label), b.r.x0 + 4, b.r.y0 + (b.r.h() - lh) / 2, theme::kDim, theme::kFontSmall,
             b.r.w() * 0.5f);
    drawText(rt, sc, value, b.r.x1 - vw - 4, b.r.y0 + (b.r.h() - vh) / 2, theme::kText, theme::kFont,
             b.r.w() * 0.5f);
}

}  // namespace

struct Renderer::Impl {
    StyleCache sc;
};

Renderer::Renderer() : p(std::make_unique<Impl>()) {}
Renderer::~Renderer() = default;

void Renderer::forget() { p->sc.forget(); }

bool Renderer::draw(ID2D1RenderTarget& rt, const UiState& s, const UiLayout& l, const Editor& e, const Engine& g,
                    const BodeData& bode, const std::vector<SimRun>& runs) {
    StyleCache& sc = p->sc;
    rt.BeginDraw();
    rt.FillRectangle(D2D1::RectF(0, 0, s.w, s.h), sc.brush(rt, theme::kBg));
    panel(rt, sc, l.toolbar, 2);
    panel(rt, sc, l.palette, 1);
    panel(rt, sc, l.props, 3);
    panel(rt, sc, l.scope, 0);
    panel(rt, sc, l.status, 0);

    // The drawing area, clipped to the canvas.
    rt.PushAxisAlignedClip(D2D1::RectF(l.canvas.x0, l.canvas.y0, l.canvas.x1, l.canvas.y1),
                           D2D1_ANTIALIAS_MODE_ALIASED);
    drawCanvas(rt, sc, s, l, e, g);
    rt.PopAxisAlignedClip();

    if (s.tab == Tab::Scope) drawScopePanel(rt, sc, s, l, e, g);
    else if (s.tab == Tab::Bode) drawBodePanel(rt, sc, s, l, e, bode);
    else drawResultsPanel(rt, sc, s, l, e, runs);

    // The properties title and help.
    const std::vector<int>& sel = e.selectedParts();
    if (sel.size() == 1 && sel[0] >= 0 && sel[0] < static_cast<int>(e.doc().parts.size())) {
        const Part& q = e.doc().parts[static_cast<size_t>(sel[0])];
        std::wstring title = partName(q.type, q.comp.type);
        title += L" ";
        title += wide(q.comp.id);
        drawText(rt, sc, title, l.props.x0 + 10, l.props.y0 + 9, theme::kText, theme::kFont, l.props.w() - 20);
    } else if (const PanelTarget t = panelTarget(s, e); t.analysis >= 0) {
        const Analysis& a = e.doc().analyses[static_cast<size_t>(t.analysis)];
        drawText(rt, sc, wide(std::string("Analysis: ") + analysisName(a.type)), l.props.x0 + 10, l.props.y0 + 9, theme::kText, theme::kFont,
                 l.props.w() - 20);
        if (analysisParams(a).empty())
            drawText(rt, sc, L"It has no settings.", l.props.x0 + 10, l.props.y0 + 34, theme::kDim, theme::kFontSmall, l.props.w() - 20);
    } else if (sel.empty()) {
        static const struct {
            const wchar_t* key;
            const wchar_t* meaning;
        } kHelp[] = {
            {L"W", L"wire"},
            {L"F", L"fit the view"},
            {L"Space", L"pause the scope"},
            {L"Ctrl+R", L"rotate"},
            {L"Del", L"delete"},
            {L"Ctrl+Z", L"undo"},
            {L"Ctrl+Y", L"redo"},
            {L"Esc", L"select"},
            {L"Right click", L"what you can do there"},
        };
        float y = l.props.y0 + 12;
        drawText(rt, sc, L"Click a part to see its properties.", l.props.x0 + 10, y, theme::kDim, theme::kFontSmall,
                 l.props.w() - 20);
        y += 19;
        drawText(rt, sc, L"The most useful keys:", l.props.x0 + 10, y, theme::kDim, theme::kFontSmall,
                 l.props.w() - 20);
        y += 19;
        for (const auto& row : kHelp) {
            drawText(rt, sc, row.key, l.props.x0 + 10, y, theme::kDim, theme::kFontSmall, 64.0f);
            drawText(rt, sc, row.meaning, l.props.x0 + 80, y, theme::kDim, theme::kFontSmall, l.props.w() - 90);
            y += 19;
        }
        y += 6;
        drawText(rt, sc, L"Letters in the palette place parts.", l.props.x0 + 10, y, theme::kDim, theme::kFontSmall,
                 l.props.w() - 20);
    }

    // Every button.  The one under the mouse is drawn a little lighter.
    for (const Button& b : l.buttons) {
        const bool hover = !s.menu.open && s.mouseX >= 0 && s.mouseY >= 0 && b.r.has(s.mouseX, s.mouseY);
        if (b.act == Act::Splitter) {
            const float cy = b.r.y0 + b.r.h() / 2;
            const float cx = (b.r.x0 + b.r.x1) / 2;
            rt.DrawLine({cx - 16, cy}, {cx + 16, cy}, sc.brush(rt, theme::kDim), 2.0f);
        } else if (isPaletteAct(b.act)) {
            drawPaletteCell(rt, sc, b, hover);
        } else if (b.act == Act::PickAnalysis) {
            drawAnalysisRow(rt, sc, b, hover);
        } else if (b.act == Act::ToggleTrace) {
            drawSignalRow(rt, sc, b, hover, s.view);
        } else if (b.act == Act::Field) {
            drawFieldRow(rt, sc, b, e, s, hover);
        } else {
            drawPlainButton(rt, sc, b, hover);
        }
    }

    // The status bar: on the right, while there is a simulation, its time and step, or "stopped"
    // when it is not running.  On the left, the message, or the tip of the button under the mouse
    // with its shortcut in brackets, or what is under the mouse.  The two never overlap.
    std::wstring right;
    const bool hasSim = !g.netlist().circuit.components.empty();
    if (hasSim && g.running())
        right = L"t = " + num(g.time(), "s") + L"   step " + num(e.doc().dt, "s");
    else if (hasSim)
        right = L"stopped";
    float rightW = 0, rightH = 0;
    if (!right.empty()) {
        textSize(sc, right, theme::kFontSmall, DWRITE_FONT_WEIGHT_NORMAL, rightW, rightH);
        drawText(rt, sc, right, l.status.x1 - 10 - rightW, l.status.y0 + 4, theme::kDim, theme::kFontSmall,
                 l.status.w() - 20);
    }
    std::wstring status;
    uint32_t statusColor = theme::kDim;
    if (!s.message.empty()) {
        status = wide(s.message);
        statusColor = s.messageIsError ? theme::kError : theme::kText;
    } else {
        for (const Button& b : l.buttons)
            if (!b.tip.empty() && b.r.has(s.mouseX, s.mouseY)) {
                status = wide(b.tip);
                if (!b.shortcut.empty()) status += L" (" + wide(b.shortcut) + L")";
                break;
            }
        if (status.empty()) status = wide(describeHover(s, e, g));
    }
    if (!status.empty())
        drawText(rt, sc, status, l.status.x0 + 10, l.status.y0 + 4, statusColor, theme::kFontSmall,
                 l.status.w() - 20 - rightW - 12);

    drawMenu(rt, sc, s);
    const HRESULT end = rt.EndDraw();
    if (FAILED(end)) forget();
    return SUCCEEDED(end);
}

}  // namespace ohm