// src/app/render.cpp - the Renderer: panels, buttons, the properties and the status bar, and the
// number texts every render file uses.  All drawing goes through ID2D1RenderTarget.
#include "render_internal.h"
#include "../core/sch_analysis.h"

#include "palette.h"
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
    if (unit != nullptr && (std::strncmp(unit, "dB", 2) == 0 || std::strcmp(unit, "\xC2\xB0") == 0) && std::isfinite(v) && std::abs(v) < 1000) {   // never "194 mdB"
        wchar_t b[32];
        swprintf(b, 32, std::abs(v) < 10 ? L"%.3f" : L"%.2f", v);
        std::wstring t = b;
        while (t.back() == L'0') t.pop_back();
        if (t.back() == L'.') t.pop_back();
        return withUnit(t == L"-0" ? L"0" : t, unit);
    }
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
    if (c.type == "Gate") return wide(findType("Gate")->params[0].choices[static_cast<size_t>(c.get("kind"))]);
    if (c.type == "X") return wide(c.subckt);   // the name of its definition
    if (!c.model.empty()) return wide(c.model);   // a diode or transistor from the library
    if (c.type == "MCU") {   // the program's first statements
        std::wstring e = wide(c.expr);
        for (wchar_t& ch : e) if (ch == L'\n') ch = L';';
        if (e.empty()) return L"no program";
        return e.size() > 32 ? e.substr(0, 31) + L"…" : e;
    }
    if (c.type == "B") {   // the expression, shortened
        const std::wstring e = (c.get("output") != 0 ? L"I = " : L"V = ") + wide(c.expr);
        return e.size() > 32 ? e.substr(0, 31) + L"…" : e;
    }
    return {};  // D, NPN, PNP, NMOS, OpAmp: the id alone is enough
}

void drawCentered(ID2D1RenderTarget& rt, StyleCache& sc, const std::wstring& s, Rc r, uint32_t color, float size,
                  DWRITE_FONT_WEIGHT weight) {
    float w = 0, h = 0;
    textSize(sc, s, size, weight, w, h);
    drawText(rt, sc, s, r.x0 + (r.w() - w) / 2, r.y0 + (r.h() - h) / 2, color, size, r.w(), weight);
}

namespace {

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

bool isPaletteAct(Act a) {
    return a == Act::Select || a == Act::Wire || a == Act::PlaceKind || a == Act::PlaceGround ||
           a == Act::PlaceProbe || a == Act::PlaceLabel || a == Act::PlaceNote || a == Act::WireBus || a == Act::PlacePort || a == Act::PlaceSheet;
}

/// A plain button: the toolbar and the scope controls.  No shortcut text: the status bar shows
/// the tip and the shortcut of the button under the mouse instead.
void drawPlainButton(ID2D1RenderTarget& rt, StyleCache& sc, const Button& b, bool hover, bool icon) {
    const uint32_t fill = b.on ? theme::mix(theme::kPanel, theme::kAccent, 0.22)
                               : theme::mix(theme::kPanel, theme::kText, hover ? 0.14f : 0.07f);
    rt.FillRectangle(D2D1::RectF(b.r.x0, b.r.y0, b.r.x1, b.r.y1), sc.brush(rt, fill));
    rt.DrawRectangle(D2D1::RectF(b.r.x0 + 0.5f, b.r.y0 + 0.5f, b.r.x1 - 0.5f, b.r.y1 - 0.5f),
                     sc.brush(rt, b.on ? theme::kAccent : theme::kLine), 1.0f);
    const uint32_t color = !b.enabled ? theme::kDim : theme::mix(theme::kPanel, theme::kText, 0.85);
    if (!icon) {
        drawCentered(rt, sc, wide(b.label), b.r, color, theme::kFont);
        return;
    }
    float w = 0, h = 0;   // the icon and the text, centred together
    textSize(sc, wide(b.label), theme::kFont, DWRITE_FONT_WEIGHT_NORMAL, w, h);
    const float x = b.r.x0 + (b.r.w() - w - 22) / 2;
    drawIcon(rt, sc, b, x, b.r.y0 + (b.r.h() - 16) / 2, color);
    drawText(rt, sc, wide(b.label), x + 22, b.r.y0 + (b.r.h() - h) / 2, color, theme::kFont, b.r.w() - 24);
}

}  // namespace

/// One row of the properties panel: the label on the left, the value on the right, both
/// vertically centred in the row.
void drawFieldRow(ID2D1RenderTarget& rt, StyleCache& sc, const Button& b, const Editor& e, const UiState& s,
                  bool hover) {
    const PanelTarget t = panelTarget(s, e);
    std::wstring value;
    BoxLook look = BoxLook::Text;
    for (const Field& f : panelFields(s, e)) {
        if (f.key != b.key) continue;
        value = prettyField(f);
        if (s.editPart == (t.part >= 0 ? t.part : kAnalysisEdit) && s.editKey == b.key) look = BoxLook::Editing;
        else if (f.choice) look = BoxLook::Choice;
        else if (f.key == "model" && t.part >= 0) look = BoxLook::Dialog;
        break;
    }
    const Rc box = valueBox(b.r);
    float lw = 0, lh = 0;
    textSize(sc, wide(b.label), theme::kFontSmall, DWRITE_FONT_WEIGHT_NORMAL, lw, lh);
    drawText(rt, sc, wide(b.label), b.r.x0 + 4, b.r.y0 + (b.r.h() - lh) / 2, theme::mix(theme::kDim, theme::kText, 0.4), theme::kFontSmall,
             box.x0 - b.r.x0 - 10);
    drawValueBox(rt, sc, box, value, look, hover);
}

struct Renderer::Impl {
    StyleCache sc;
};

Renderer::Renderer() : p(std::make_unique<Impl>()) {}
Renderer::~Renderer() = default;

void Renderer::forget() { p->sc.forget(); }

/// The buttons of one surface.  The one under the mouse is drawn a little lighter.
void drawButtons(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Editor& e, Surface surface, const Rc* within = nullptr) {
    for (const Button& b : l.buttons) {
        if (surfaceAt(s, b.r.x0, b.r.y0) != surface || (within != nullptr && !within->has(b.r.x0 + 1, b.r.y0 + 1))) continue;
        const bool hover = !s.menu.open && !s.finder.open && sourcePart(s, e) < 0 && s.mouseX >= 0 && s.mouseY >= 0 && b.r.has(s.mouseX, s.mouseY);
        if (b.act == Act::Splitter) {
            const float cy = b.r.y0 + b.r.h() / 2;
            const float cx = (b.r.x0 + b.r.x1) / 2;
            if (b.r.w() > b.r.h()) rt.DrawLine({cx - 16, cy}, {cx + 16, cy}, sc.brush(rt, theme::kDim), 2.0f);
            else if (hover) rt.DrawLine({cx, cy - 16}, {cx, cy + 16}, sc.brush(rt, theme::kDim), 2.0f);
        } else if (b.act == Act::PanelGrip) {
            drawGrip(rt, sc, b, hover);
        } else if (isPaletteAct(b.act) || b.act == Act::PaletteGroup) {   // cut off where the palette scrolls
            const Rc& pl = l.paletteList;
            rt.PushAxisAlignedClip(D2D1::RectF(pl.x0, pl.y0, pl.x1, pl.y1), D2D1_ANTIALIAS_MODE_ALIASED);
            if (b.act == Act::PaletteGroup) drawPaletteHeading(rt, sc, b, hover && pl.has(s.mouseX, s.mouseY));
            else drawPaletteCell(rt, sc, b, hover && pl.has(s.mouseX, s.mouseY));
            rt.PopAxisAlignedClip();
        } else if (b.act == Act::PickMessage) {
            drawMessageRow(rt, sc, b, hover);
        } else if (b.act == Act::PickAnalysis) {
            drawAnalysisRow(rt, sc, b, hover);
        } else if (b.act == Act::Overview) {
            drawOverviewRow(rt, sc, b, hover);
        } else if (b.act == Act::ToggleTrace) {
            drawSignalRow(rt, sc, b, hover, s.view);
        } else if (b.act == Act::Field) {
            drawFieldRow(rt, sc, b, e, s, hover);
        } else if (b.act == Act::Channel || b.act == Act::ChannelShow || (b.act == Act::Math && (b.key == "off" || b.key == "box" || b.key.find('|') != std::string::npos))) {
            // the scope draws its channel bar (render_scope.cpp), the math box too (render_math.cpp)
        } else {
            drawPlainButton(rt, sc, b, hover, l.toolbar.has(b.r.x0, b.r.y0));
        }
    }

}

/// The panel that plays the scope panel now: its tab's drawing.
void drawTabPanel(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Editor& e, const Engine& g,
                  const std::vector<SimRun>& runs) {
    if (s.tab == Tab::Scope) drawScopePanel(rt, sc, s, l, e, g);
    else if (s.tab == Tab::Messages) drawMessagesPanel(rt, sc, s, l);
    else drawResultsPanel(rt, sc, s, l, e, runs);
}

bool Renderer::draw(ID2D1RenderTarget& rt, const UiState& s, const UiLayout& l, const Editor& e, const Engine& g,
                    const std::vector<SimRun>& runs, Surface surface, Engine::Hold* hold, PanelPass* second) {
    StyleCache& sc = p->sc;
    rt.BeginDraw();
    if (surface != Surface::Main) {   // a detached panel: only it, shifted to the window's origin
        const Rc a = surfaceRect(s, surface);
        rt.SetTransform(D2D1::Matrix3x2F::Translation(-a.x0, -a.y0));
        rt.FillRectangle(D2D1::RectF(a.x0, a.y0, a.x1, a.y1), sc.brush(rt, theme::kPanel));
        if (surface == Surface::Props) drawPropsText(rt, sc, s, l, e, g);
        else if (surface == Surface::Palette) drawPaletteHead(rt, sc, l);
        else drawTabPanel(rt, sc, s, l, e, g, runs);
        drawButtons(rt, sc, s, l, e, surface);
        if (surface == Surface::Scope) drawSplitIcons(rt, sc, s, l, nullptr);
        if (surface == Surface::Palette) drawPaletteScroll(rt, sc, l, s);
        if (surfaceAt(s, s.edit.anchor.x0, s.edit.anchor.y0) == surface) drawEditCard(rt, sc, s);
        drawTip(rt, sc, s, l, surface);
        if (s.menu.open && surfaceAt(s, s.menu.x, s.menu.y) == surface) drawMenu(rt, sc, s);
        rt.SetTransform(D2D1::Matrix3x2F::Identity());
        if (hold != nullptr) hold->release();   // all read: the simulation runs on while the frame waits for the display
        const HRESULT end = rt.EndDraw();
        if (FAILED(end)) forget();
        return SUCCEEDED(end);
    }
    rt.FillRectangle(D2D1::RectF(0, 0, s.w, s.h), sc.brush(rt, theme::kBg));
    panel(rt, sc, l.toolbar, 2);
    const bool paletteHere = !s.docks.floating(Surface::Palette), scopeHere = !s.docks.floating(Surface::Scope),
               propsHere = !s.docks.floating(Surface::Props);
    if (paletteHere) drawPanelBack(rt, sc, s, l.palette, Surface::Palette);
    if (propsHere) drawPanelBack(rt, sc, s, l.props, Surface::Props);
    if (scopeHere) drawPanelBack(rt, sc, s, l.scope, Surface::Scope);
    if (paletteHere) drawPaletteHead(rt, sc, l);
    panel(rt, sc, l.status, 0);

    // The drawing area, clipped to the canvas.
    rt.PushAxisAlignedClip(D2D1::RectF(l.canvas.x0, l.canvas.y0, l.canvas.x1, l.canvas.y1),
                           D2D1_ANTIALIAS_MODE_ALIASED);
    drawCanvas(rt, sc, s, l, e, g);
    drawStart(rt, sc, l.canvas, e);
    drawToolHint(rt, sc, s, l.canvas);
    rt.PopAxisAlignedClip();

    if (scopeHere) drawTabPanel(rt, sc, s, l, e, g, runs);
    if (propsHere) drawPropsText(rt, sc, s, l, e, g);
    drawButtons(rt, sc, s, l, e, Surface::Main);
    if (scopeHere) drawSplitIcons(rt, sc, s, l, &l.scope);
    if (paletteHere) drawPaletteScroll(rt, sc, l, s);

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
    if (s.docks.drag.tab != Tab::Scope) {   // a tab is being dragged
        status = tabDragHint(s);
        statusColor = theme::kAccent;
    } else if (s.dockDrag != Surface::Main) {   // a panel's window is being moved
        status = s.dockTarget == Dock::Float ? std::wstring(L"Move it onto a marker or to an edge of the window to dock it there; let go elsewhere to keep it in its window")
                                             : L"Let go to dock it " + std::wstring(s.dockTarget == Dock::Left ? L"on the left" : s.dockTarget == Dock::Right ? L"on the right"
                                                                                    : s.dockTarget == Dock::Top ? L"on top" : s.dockTarget == Dock::Beside ? L"beside the scope" : L"below the drawing");
        statusColor = theme::kAccent;
    } else if (!s.message.empty()) {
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

    // The second tabbed panel, docked: drawn while it plays the scope panel (s is the App's state, swapped meanwhile).
    if (second != nullptr && s.docks.present(Surface::Tabs) && !s.docks.floating(Surface::Tabs)) {
        const UiLayout l2 = second->enter();
        drawPanelBack(rt, sc, s, l2.scope, Surface::Scope);
        drawTabPanel(rt, sc, s, l2, e, g, runs);
        drawButtons(rt, sc, s, l2, e, Surface::Main, &l2.scope);
        drawSplitIcons(rt, sc, s, l2, &l2.scope);
        if (l2.scope.has(s.mouseX, s.mouseY)) drawTip(rt, sc, s, l2, Surface::Main);
        second->leave();
    }
    drawSource(rt, sc, s, e);
    if (s.finder.open) drawFinder(rt, sc, s);
    if (s.settings.open) drawSettings(rt, sc, s);
    if (s.aboutOpen) drawAbout(rt, sc, s);
    if (surfaceAt(s, s.edit.anchor.x0, s.edit.anchor.y0) == Surface::Main) drawEditCard(rt, sc, s);
    drawTip(rt, sc, s, l, Surface::Main);
    if (s.menu.open && surfaceAt(s, s.menu.x, s.menu.y) == Surface::Main) drawMenu(rt, sc, s);
    drawDockMarkers(rt, sc, s);
    if (hold != nullptr) hold->release();
    const HRESULT end = rt.EndDraw();
    if (FAILED(end)) forget();
    return SUCCEEDED(end);
}

}  // namespace ohm