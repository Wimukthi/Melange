// src/app/render.cpp - the Renderer: panels, buttons, the properties and the status bar, and the
// text and brush helpers every render file uses.  All drawing goes through ID2D1RenderTarget.
#include "render_internal.h"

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
    const std::wstring u = unit == "Ohm" ? L"\u03A9" : wide(unit);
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
    switch (c.kind) {
        case Kind::R: return num(c.value, "Ohm");
        case Kind::C: return num(c.value, "F");
        case Kind::L: return num(c.value, "H");
        case Kind::V:
        case Kind::I: {
            const char* unit = c.kind == Kind::V ? "V" : "A";
            if (c.wave.type == Wave::Type::DC) return num(c.wave.offset, unit);
            return num(c.wave.amplitude, unit) + L" " + num(c.wave.freq, "Hz");
        }
        case Kind::Switch: return c.closed ? L"closed" : L"open";
        default: return {};  // D, NPN, PNP, NMOS, OpAmp: the id alone is enough
    }
}

ID2D1SolidColorBrush* StyleCache::brush(ID2D1RenderTarget& rt, uint32_t argb) {
    auto it = brushes.find(argb);
    if (it != brushes.end()) return it->second.Get();
    ComPtr<ID2D1SolidColorBrush> b;
    if (FAILED(rt.CreateSolidColorBrush(colorF(argb), &b))) return nullptr;
    brushes.emplace(argb, b);
    return b.Get();
}

IDWriteTextFormat* StyleCache::format(float size, DWRITE_FONT_WEIGHT weight) {
    if (!dw) {
        if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                       reinterpret_cast<IUnknown**>(dw.GetAddressOf()))))
            return nullptr;
    }
    const FmtKey key{size, static_cast<int>(weight)};
    auto it = formats.find(key);
    if (it != formats.end()) return it->second.Get();
    ComPtr<IDWriteTextFormat> f;
    if (FAILED(dw->CreateTextFormat(L"Segoe UI", nullptr, weight, DWRITE_FONT_STYLE_NORMAL,
                                    DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", &f)))
        return nullptr;
    f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    formats.emplace(key, f);
    return f.Get();
}

void textSize(StyleCache& sc, const std::wstring& s, float size, DWRITE_FONT_WEIGHT weight, float& w, float& h) {
    w = 0.6f * size * static_cast<float>(s.size());
    h = 1.3f * size;
    IDWriteTextFormat* f = sc.format(size, weight);
    if (!f || s.empty() || !sc.dw) return;
    ComPtr<IDWriteTextLayout> layout;
    if (FAILED(sc.dw->CreateTextLayout(s.c_str(), static_cast<uint32_t>(s.size()), f, 100000.0f, 10000.0f,
                                       &layout)))
        return;
    DWRITE_TEXT_METRICS m{};
    if (FAILED(layout->GetMetrics(&m))) return;
    if (m.widthIncludingTrailingWhitespace > 0) w = m.widthIncludingTrailingWhitespace;
    if (m.height > 0) h = m.height;
}

void drawText(ID2D1RenderTarget& rt, StyleCache& sc, const std::wstring& s, float x, float y, uint32_t color,
              float size, float maxW, DWRITE_FONT_WEIGHT weight) {
    if (s.empty() || maxW <= 0) return;
    std::wstring text = s;
    float w = 0, h = 0;
    textSize(sc, text, size, weight, w, h);
    if (w > maxW) {
        while (w > maxW && size > 8.0f) {  // shrink until it fits
            size -= 0.5f;
            textSize(sc, text, size, weight, w, h);
        }
        if (w > maxW) {
            while (!text.empty() && w > maxW) {  // or shorten with an ellipsis
                text.resize(text.size() - 1);
                textSize(sc, text + L"…", size, weight, w, h);
            }
            text += L"…";
        }
    }
    IDWriteTextFormat* f = sc.format(size, weight);
    ID2D1SolidColorBrush* b = sc.brush(rt, color);
    if (!f || !b) return;
    const D2D1_RECT_F rect = {x, y, x + w + 2.0f, y + h + 2.0f};
    rt.DrawText(text.c_str(), static_cast<uint32_t>(text.size()), f, rect, b, D2D1_DRAW_TEXT_OPTIONS_NONE,
                DWRITE_MEASURING_MODE_NATURAL);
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

/// The name of a part kind for the properties title.
const wchar_t* kindName(Part::Type type, Kind kind) {
    if (type == Part::Type::Ground) return L"Ground";
    if (type == Part::Type::Probe) return L"Probe";
    switch (kind) {
        case Kind::R: return L"Resistor";
        case Kind::C: return L"Capacitor";
        case Kind::L: return L"Inductor";
        case Kind::V: return L"Voltage source";
        case Kind::I: return L"Current source";
        case Kind::D: return L"Diode";
        case Kind::NPN: return L"NPN transistor";
        case Kind::PNP: return L"PNP transistor";
        case Kind::NMOS: return L"NMOS transistor";
        case Kind::OpAmp: return L"Op-amp";
        case Kind::Switch: return L"Switch";
    }
    return L"Part";
}

bool isPaletteAct(Act a) {
    return a == Act::Select || a == Act::Wire || a == Act::PlaceKind || a == Act::PlaceGround ||
           a == Act::PlaceProbe;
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
    } else {
        SymbolSpec d;
        d.cx = cx;
        d.cy = cy;
        d.scale = 5.5;
        d.kind = b.kind;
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
    const std::vector<int>& sel = e.selectedParts();
    std::wstring value;
    bool editing = false;
    if (sel.size() == 1) {
        for (const Field& f : e.fields(sel[0])) {
            if (f.key != b.key) continue;
            value = prettyField(f);
            if (f.choice) value += L" \u25B8";  // a small marker for choice fields
            editing = s.editPart == sel[0] && s.editKey == b.key;
            break;
        }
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
                    const BodeData& bode) {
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
    else drawBodePanel(rt, sc, s, l, e, bode);

    // The properties title and help.
    const std::vector<int>& sel = e.selectedParts();
    if (sel.size() == 1 && sel[0] >= 0 && sel[0] < static_cast<int>(e.doc().parts.size())) {
        const Part& q = e.doc().parts[static_cast<size_t>(sel[0])];
        std::wstring title = kindName(q.type, q.comp.kind);
        title += L" ";
        title += wide(q.comp.id);
        drawText(rt, sc, title, l.props.x0 + 10, l.props.y0 + 9, theme::kText, theme::kFont, l.props.w() - 20);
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
        const bool hover = s.mouseX >= 0 && s.mouseY >= 0 && b.r.has(s.mouseX, s.mouseY);
        if (b.act == Act::Splitter) {
            const float cy = b.r.y0 + b.r.h() / 2;
            const float cx = (b.r.x0 + b.r.x1) / 2;
            rt.DrawLine({cx - 16, cy}, {cx + 16, cy}, sc.brush(rt, theme::kDim), 2.0f);
        } else if (isPaletteAct(b.act)) {
            drawPaletteCell(rt, sc, b, hover);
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

    const HRESULT end = rt.EndDraw();
    if (FAILED(end)) forget();
    return SUCCEEDED(end);
}

}  // namespace ohm