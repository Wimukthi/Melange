// src/app/render_component.cpp - draws the component editor (component_form.h).
#include "render_internal.h"

#include "component_geom.h"
#include "help_text.h"
#include "render_component.h"
#include "symbols.h"

#include <algorithm>
#include <cmath>

namespace ohm {

namespace {

void drawSymbolBox(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const ComponentGeom& g) {
    const ComponentForm& f = s.component;
    rt.FillRoundedRectangle(roundF(g.preview, 4), sc.brush(rt, theme::kCanvas));
    rt.DrawRoundedRectangle(roundF(g.preview, 4), sc.brush(rt, theme::kLine), 1.0f);
    if (f.d.type.empty()) {
        wrapped(rt, sc, f.ask ? "Its symbol shows here as soon as there is an answer." : f.values ? "Its symbol shows here as soon as you have chosen what it is." : f.drawing ? "Its symbol shows here as soon as you have chosen a drawing." : "Its symbol shows here as soon as there is a model.", { g.preview.x0 + 14, g.preview.y0 + 12, g.preview.x1 - 14, g.preview.y1 }, theme::kDim, theme::kFont, 2);
        return;
    }
    SymbolSpec d;
    d.type = f.d.type;
    d.ink = sc.brush(rt, theme::kPart);
    if (f.d.type != "X") {
        d.cx = (g.preview.x0 + g.preview.x1) / 2;
        d.cy = (g.preview.y0 + g.preview.y1) / 2 - 10;
        d.scale = 24;
        drawSymbol(rt, d);
        const TypeInfo* ti = findType(f.d.type);
        drawCentered(rt, sc, L"A .MODEL line: Melange draws it as its " + wide(ti != nullptr ? ti->title : f.d.type), { g.preview.x0, g.preview.y1 - 26, g.preview.x1, g.preview.y1 - 6 },
                     theme::kDim, theme::kFontSmall);
        return;
    }
    d.chip = &f.d.drawing;
    d.cx = static_cast<float>(g.cx);
    d.cy = static_cast<float>(g.cy);
    d.scale = g.scale;
    d.width = symbolStrokeWidth(g.scale);
    drawSymbol(rt, d);
    drawPinTexts(rt, sc, f.d.drawing, d.cx, d.cy, g.scale, 0);
    const int hot = f.drag >= 0 ? f.drag : componentPinAt(s, g, s.mouseX, s.mouseY);
    int row = -1;   // the pin whose row the mouse is on
    for (const auto& [r, k] : g.rows)
        if (r.has(s.mouseX, s.mouseY)) row = k;
    for (size_t k = 0; k < f.d.drawing.pins.size(); ++k) {
        const Pt p = chipPin(f.d.drawing, f.d.drawing.pins[k]);
        const bool on = static_cast<int>(k) == hot || static_cast<int>(k) == row;
        const D2D1_ELLIPSE e = D2D1::Ellipse({ d.cx + static_cast<float>(p.x * g.scale), d.cy + static_cast<float>(p.y * g.scale) }, on ? 6.0f : 3.5f, on ? 6.0f : 3.5f);
        rt.FillEllipse(e, sc.brush(rt, on ? theme::kAccent : theme::kPart));
    }
}

}  // namespace

void drawComponentForm(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s) {
    const ComponentForm& f = s.component;
    if (!f.open) return;
    const ComponentGeom g = componentGeom(s);
    dialogBox(rt, sc, s, g.box, 0x80000000u);
    drawText(rt, sc, f.part.empty() ? std::wstring(L"New component") : L"Edit " + wide(f.part) + L" as your own component", g.box.x0 + 18, g.box.y0 + 14, theme::kText, 16, g.box.w() - 36,
             DWRITE_FONT_WEIGHT_SEMI_BOLD);
    for (const auto& [r, t] : g.headings) drawText(rt, sc, wide(t), r.x0, r.y0, theme::kText, theme::kFont, r.w(), DWRITE_FONT_WEIGHT_SEMI_BOLD);
    if (f.ask) drawAsk(rt, sc, s, g);
    else if (f.values) drawValues(rt, sc, s, g);
    else if (f.drawing) drawDrawings(rt, sc, s, g);
    else drawModelText(rt, sc, s, g);
    // Under the text: does it work?
    const Rc st = g.status;
    if (f.values || f.ask) {
        // drawValues or drawAsk says it
    } else if (f.drawing && f.picked < 0) {
        // nothing chosen yet
    } else if (f.d.ready()) {
        const TypeInfo* ti = findType(f.d.type);
        const std::string what = f.d.type == "X" ? std::to_string(f.d.pins.size()) + (f.d.pins.size() == 1 ? " pin" : " pins") : ti != nullptr ? ti->title : f.d.type;
        drawText(rt, sc, L"✓  Melange can simulate it: " + wide(what), st.x0, st.y0, theme::kAccent, theme::kFont, st.w());
        if (!f.d.warnings.empty()) wrapped(rt, sc, "Good to know: " + f.d.warnings[0] + (f.d.warnings.size() > 1 ? " (and " + std::to_string(f.d.warnings.size() - 1) + " more)" : ""),
                                           { st.x0, st.y0 + 20, st.x1, st.y1 }, theme::kDim, theme::kFontSmall, 2);
    } else if (!f.d.text.empty()) {
        wrapped(rt, sc, "Not yet: " + f.d.error, st, theme::kError, theme::kFont, 3);
    }
    drawSymbolBox(rt, sc, s, g);
    if (!g.rows.empty()) {   // the columns' names
        const float y = g.preview.y1 + 5, x = g.rows[0].first.x0, w = g.rows[0].first.w();
        for (const auto& [at, t] : { std::pair{ 0.0f, L"In the model" }, { 0.25f, L"Shown as" }, { 0.60f, L"Pin no." }, { 0.78f, L"Where" } })
            drawText(rt, sc, t, x + w * at, y, theme::kDim, theme::kFontSmall, w * 0.24f);
    }
    for (const auto& [r, k] : g.rows) {
        if (r.has(s.mouseX, s.mouseY)) rt.FillRoundedRectangle(roundF({ r.x0 - 4, r.y0 - 1, r.x1 + 2, r.y1 }, 3), sc.brush(rt, theme::mix(theme::kPanel, theme::kText, 0.07)));
        drawText(rt, sc, wide(f.d.pins[static_cast<size_t>(k)]), r.x0 + 4, r.y0 + 4, theme::kText, theme::kFont, r.w() * 0.23f);
    }
    if (const int n = static_cast<int>(f.d.pins.size()); g.capacity > 0 && n > g.capacity && !g.rows.empty()) {
        const float y0 = g.rows.front().first.y0, h = g.rows.back().first.y1 - y0, x1 = g.preview.x1, a = y0 + h * static_cast<float>(g.top) / static_cast<float>(n);
        rt.FillRoundedRectangle(roundF({ x1 - 4, a, x1, a + h * static_cast<float>(g.capacity) / static_cast<float>(n) }, 2), sc.brush(rt, theme::mix(theme::kLine, theme::kText, 0.3)));
    }
    std::string tip;
    for (const Button& b : g.buttons) {
        const bool hover = b.r.has(s.mouseX, s.mouseY);
        if (hover) tip = b.tip;
        if (b.kind != "box") {
            drawDialogButton(rt, sc, b, hover);
            continue;
        }
        const bool editing = s.editPart == kSettingEdit && s.editKey == "comp:" + b.key;
        Rc r = b.r;
        std::string value;
        bool guess = false;   // shown dim: what it is when nothing is entered
        const ComponentKind* k = f.values ? findKind(f.d.kind) : nullptr;
        if (b.key == "part") {
            value = f.d.name;
            if (value.empty()) guess = true, value = "the part number, such as OPA1656";
        } else if (b.key == "aikey" || b.key == "aiurl") {
            value = aiBoxText(f, b.key, guess);
        } else if (b.key == "name" || b.key == "note") {
            drawText(rt, sc, wide(b.label), r.x0, r.y0 + 7, theme::kText, theme::kFont, 80);
            r.x0 += 84;
            r.y0 += 2, r.y1 -= 2;
            value = b.key == "name" ? f.d.name : f.d.note;
            if (k != nullptr && value.empty()) guess = true, value = b.key == "name" ? "the part number" : kindNote(*k, f.d);
        } else if (b.key.rfind("value:", 0) == 0 || b.key.rfind("page:", 0) == 0) {
            const std::string key = b.key.substr(b.key.find(':') + 1);
            const auto it = f.d.given.find(key);
            guess = it == f.d.given.end();
            value = b.key[0] == 'p' ? (guess ? "" : it->second.page) : guess ? k->value(key)->typical : it->second.text;
            if (k->value(key)->lines > 1 && b.key[0] == 'v') {
                drawValueText(rt, sc, s, b, value, guess, editing);
                continue;
            }
        } else {
            const PinSpot& p = f.d.drawing.pins[static_cast<size_t>(std::atoi(b.key.c_str() + b.key.find(':') + 1))];
            value = b.key[0] == 'l' ? p.label : p.number;
        }
        drawValueBox(rt, sc, r, guess ? L"" : wide(value), editing ? BoxLook::Editing : BoxLook::Text, hover);
        if (b.key.rfind("page:", 0) == 0 && value == "guess" && !editing)   // to be looked at
            rt.DrawRoundedRectangle(roundF(r, 4), sc.brush(rt, theme::kError), 1.5f);
        if (guess && !editing) drawText(rt, sc, wide(value), r.x0 + 8, r.y0 + 4, theme::mix(theme::kPanel, theme::kDim, 0.75), theme::kFont, r.w() - 14);
    }
    if (s.editPart == kSettingEdit && s.editKey.rfind("comp:value:", 0) == 0)
        if (const KindValue* q = findKind(f.d.kind) == nullptr ? nullptr : findKind(f.d.kind)->value(s.editKey.substr(11)); q != nullptr && q->lines > 1) {
            rt.FillRectangle(D2D1::RectF(s.edit.input.x0 - 4, s.edit.input.y0 - 4, s.edit.input.x1 + 4, s.edit.input.y1 + 4), sc.brush(rt, theme::kPanel));
            drawValueBox(rt, sc, s.edit.input, L"", BoxLook::Editing, false);
        }
    // The line at the bottom: a problem, what is under the mouse, what saving does.
    const bool bad = !s.message.empty() && s.messageIsError;
    if (tip.empty() && g.preview.has(s.mouseX, s.mouseY) && f.d.type == "X") tip = "Drag a pin to where you want it";
    const std::string foot = bad ? s.message : !f.says.empty() && tip.empty() ? f.says : !tip.empty() ? tip : "It becomes a file in Documents\\Melange\\Libraries: yours to keep, change and share.";
    wrapped(rt, sc, foot, g.foot, bad ? theme::kError : !f.says.empty() && tip.empty() ? theme::kText : theme::kDim, theme::kFontSmall, 2);
}

}  // namespace ohm
