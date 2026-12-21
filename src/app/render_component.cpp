// src/app/render_component.cpp - draws the component editor (component_form.h).
#include "render_internal.h"

#include "component_geom.h"
#include "help_text.h"
#include "symbols.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace ohm {

namespace {

D2D1_ROUNDED_RECT roundF(const Rc& r, float k) { return D2D1::RoundedRect(D2D1::RectF(r.x0, r.y0, r.x1, r.y1), k, k); }

void wrapped(ID2D1RenderTarget& rt, StyleCache& sc, const std::string& t, const Rc& r, uint32_t ink, float font, size_t most) {
    const std::vector<std::string> lines = wrapLines(t, static_cast<size_t>(std::max(20.0f, r.w() / (font * 0.5f))));
    for (size_t k = 0; k < lines.size() && k < most; ++k) drawText(rt, sc, wide(lines[k]), r.x0, r.y0 + (font + 5) * static_cast<float>(k), ink, font, r.w());
}

void drawModelText(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const ComponentGeom& g) {
    const ComponentForm& f = s.component;
    const bool editing = s.editPart == kSettingEdit && s.editKey == "comp:text";
    drawValueBox(rt, sc, g.text, L"", BoxLook::Editing, false);
    if (!editing && !g.text.has(s.mouseX, s.mouseY)) rt.DrawRoundedRectangle(roundF(g.text, 4), sc.brush(rt, theme::mix(theme::kPanel, theme::kText, 0.4)), 2.0f);
    if (editing) return;
    const Rc in{ g.text.x0 + 10, g.text.y0 + 8, g.text.x1 - 10, g.text.y1 - 6 };
    if (f.d.text.empty()) {
        wrapped(rt, sc, "Click here to type, or paste the maker's SPICE model: the text from .SUBCKT to .ENDS, or a .MODEL line.", in, theme::kText, theme::kFont, 4);
        wrapped(rt, sc, "Most makers offer it on the part's web page, under \"Design files\" or \"SPICE model\". A search for the part number and \"spice model\" finds it too.",
                { in.x0, in.y0 + 76, in.x1, in.y1 }, theme::kDim, theme::kFont, 5);
        return;
    }
    std::istringstream text(f.d.text);
    float y = in.y0;
    int n = 0;
    rt.PushAxisAlignedClip(D2D1::RectF(in.x0, in.y0, in.x1, in.y1), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    for (std::string line; y < in.y1 && std::getline(text, line);) {
        if (n++ < f.textTop) continue;
        const bool comment = !line.empty() && line[0] == '*', dot = !line.empty() && line[0] == '.';
        const std::wstring t = wide(line.substr(0, 200));
        float tw = 0, th = 0;
        textSize(sc, t, theme::kFontSmall, kFixedWidth, tw, th);
        drawText(rt, sc, t, in.x0, y, comment ? theme::kDim : dot ? theme::kAccent : theme::kText, theme::kFontSmall, tw + 4, kFixedWidth);
        y += 16;
    }
    rt.PopAxisAlignedClip();
}

/// The datasheet's values: what is asked, what was given, and what the model does.
void drawValues(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const ComponentGeom& g) {
    const ComponentForm& f = s.component;
    const ComponentKind* k = findKind(f.d.kind);
    if (k == nullptr) {
        drawText(rt, sc, L"What is it?", g.help.x0, g.buttons[1].r.y1 + 12, theme::kText, theme::kFont, g.help.w());
        std::string about = "Not in the list? Then choose From a SPICE model.";
        for (const Button& b : g.buttons)
            if (b.key.rfind("kind:", 0) == 0 && b.r.has(s.mouseX, s.mouseY)) about = b.tip;
        wrapped(rt, sc, about, g.help, theme::kDim, theme::kFont, 2);
        return;
    }
    if (g.values.empty()) return;
    const Rc first = g.values[0].first;
    for (const auto& [x, t] : { std::pair{ first.x0 + first.w() * 0.43f, L"Datasheet" }, { g.pageX, L"Page" }, { g.modelX, L"The model" } })
        drawText(rt, sc, t, x, first.y0 - 18, theme::kDim, theme::kFontSmall, 90);
    std::string help = "Point at a value to see where the datasheet has it. Those you leave empty get the typical value shown dim. Not in this model: " + k->missing + ".";
    size_t done = 0, good = 0;
    std::string bad;
    for (const FormCheck& c : f.checks) {
        if (!c.job.done()) continue;
        ++done;
        const KindValue& q = *k->value(c.key);
        if (c.job.ok() && c.job.result().ok) ++good;
        else if (bad.empty()) bad = q.ask + (c.job.ok() && c.job.result().error.empty() ? " is " + kindNumber(c.job.result().value) + " " + q.unit + " in the model" : ": " + (c.job.ok() ? c.job.result().error : c.job.error()));
    }
    for (const auto& [r, i] : g.values) {
        const KindValue& q = k->values[static_cast<size_t>(i)];
        const KindCheck* c = k->check(q.key);
        if (r.has(s.mouseX, s.mouseY)) {
            rt.FillRoundedRectangle(roundF({ r.x0 - 4, r.y0 - 1, r.x1 + 2, r.y1 }, 3), sc.brush(rt, theme::mix(theme::kPanel, theme::kText, 0.07)));
            if (s.mouseX >= g.modelX - 6) help = c == nullptr ? "It is a condition of the other values: nothing to measure." : "How it is measured on the model: " + c->how;
            else help = q.look;
        }
        const bool typical = f.d.given.count(q.key) == 0;
        drawText(rt, sc, wide(q.ask), r.x0 + 2, r.y0 + 4, typical ? theme::mix(theme::kDim, theme::kText, 0.4) : theme::kText, theme::kFont, r.w() * 0.42f);
        if (q.choices.empty()) drawText(rt, sc, wide(q.unit), g.unitX, r.y0 + 4, theme::kDim, theme::kFont, g.pageX - g.unitX - 4);
        if (c == nullptr) continue;
        const auto at = std::find_if(f.checks.begin(), f.checks.end(), [&](const FormCheck& x) { return x.key == q.key; });
        if (at == f.checks.end()) continue;
        if (!at->job.done()) {
            drawText(rt, sc, L"…", g.modelX, r.y0 + 4, theme::kDim, theme::kFont, 40);
            continue;
        }
        const bool measured = at->job.ok() && at->job.result().error.empty(), ok = measured && at->job.result().ok;
        double v = measured ? at->job.result().value : 0;
        if (std::fabs(v) < c->within / 100) v = 0;
        char three[32];
        std::snprintf(three, sizeof three, "%.3g", v);
        drawText(rt, sc, ok ? L"✓" : L"✗", g.modelX, r.y0 + 4, ok ? theme::kAccent : theme::kError, theme::kFont, 16);
        drawText(rt, sc, measured ? wide(kindNumber(std::atof(three))) : L"no result", g.modelX + 18, r.y0 + 4, ok ? theme::kText : theme::kError, theme::kFont, r.x1 - g.modelX - 18);
    }
    if (const int n = static_cast<int>(k->values.size()); n > g.valueCapacity) {
        const float y0 = first.y0, h = g.values.back().first.y1 - y0, x1 = g.help.x1, a = y0 + h * static_cast<float>(g.valueTop) / static_cast<float>(n);
        rt.FillRoundedRectangle(roundF({ x1 - 4, a, x1, a + h * static_cast<float>(g.valueCapacity) / static_cast<float>(n) }, 2), sc.brush(rt, theme::mix(theme::kLine, theme::kText, 0.3)));
    }
    if (!f.d.error.empty()) {
        wrapped(rt, sc, "Not yet: " + f.d.error, g.help, theme::kError, theme::kFont, 3);
        return;
    }
    wrapped(rt, sc, help, g.help, theme::kDim, theme::kFontSmall, 3);
    const std::string all = std::to_string(f.checks.size());
    if (done < f.checks.size()) drawText(rt, sc, L"Measuring the model… " + wide(std::to_string(done) + " of " + all), g.status.x0, g.status.y0, theme::kDim, theme::kFont, g.status.w());
    else if (good == done) drawText(rt, sc, L"✓  Measured on the model: all " + wide(all) + L" values come out as entered", g.status.x0, g.status.y0, theme::kAccent, theme::kFont, g.status.w());
    else drawText(rt, sc, L"✗  " + wide(std::to_string(good) + " of " + all + " values fit. " + bad), g.status.x0, g.status.y0, theme::kError, theme::kFont, g.status.w());
}

void drawSymbolBox(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const ComponentGeom& g) {
    const ComponentForm& f = s.component;
    rt.FillRoundedRectangle(roundF(g.preview, 4), sc.brush(rt, theme::kCanvas));
    rt.DrawRoundedRectangle(roundF(g.preview, 4), sc.brush(rt, theme::kLine), 1.0f);
    if (f.d.type.empty()) {
        wrapped(rt, sc, f.values ? "Its symbol shows here as soon as you have chosen what it is." : "Its symbol shows here as soon as there is a model.", { g.preview.x0 + 14, g.preview.y0 + 12, g.preview.x1 - 14, g.preview.y1 }, theme::kDim, theme::kFont, 2);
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
    if (f.values) drawValues(rt, sc, s, g);
    else drawModelText(rt, sc, s, g);
    // Under the text: does it work?
    const Rc st = g.status;
    if (f.values) {
        // drawValues says it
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
        if (b.key == "name" || b.key == "note") {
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
        } else {
            const PinSpot& p = f.d.drawing.pins[static_cast<size_t>(std::atoi(b.key.c_str() + b.key.find(':') + 1))];
            value = b.key[0] == 'l' ? p.label : p.number;
        }
        drawValueBox(rt, sc, r, guess ? L"" : wide(value), editing ? BoxLook::Editing : BoxLook::Text, hover);
        if (guess && !editing) drawText(rt, sc, wide(value), r.x0 + 8, r.y0 + 4, theme::mix(theme::kPanel, theme::kDim, 0.75), theme::kFont, r.w() - 14);
    }
    // The line at the bottom: a problem, what is under the mouse, what saving does.
    const bool bad = !s.message.empty() && s.messageIsError;
    if (tip.empty() && g.preview.has(s.mouseX, s.mouseY) && f.d.type == "X") tip = "Drag a pin to where you want it";
    const std::string foot = bad ? s.message : !f.says.empty() && tip.empty() ? f.says : !tip.empty() ? tip : "It becomes a file in Documents\\Melange\\Libraries: yours to keep, change and share.";
    wrapped(rt, sc, foot, g.foot, bad ? theme::kError : !f.says.empty() && tip.empty() ? theme::kText : theme::kDim, theme::kFontSmall, 2);
}

}  // namespace ohm
