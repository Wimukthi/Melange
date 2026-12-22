// src/app/render_settings.cpp - the Settings and About dialogs.
#include "beside.h"
#include "render_internal.h"

#include "symbols.h"
#include "version.h"

#include <algorithm>

namespace ohm {

void wrapped(ID2D1RenderTarget& rt, StyleCache& sc, const std::string& t, const Rc& r, uint32_t ink, float font, size_t most);   // render_component.h

namespace {

D2D1_RECT_F rectF(const Rc& r) { return D2D1::RectF(r.x0, r.y0, r.x1, r.y1); }
D2D1_ROUNDED_RECT roundF(const Rc& r, float k) { return D2D1::RoundedRect(rectF(r), k, k); }

uint32_t colourNow(const std::string& key) {
    for (const ColourDef& d : colourDefs())
        if (key == d.key) return *d.value;
    return 0xFF000000u;
}

/// A small circuit and a small graph in a scheme's colours.
template <class ColourOf>
void preview(ID2D1RenderTarget& rt, StyleCache& sc, const Rc& r, ColourOf colour) {
    const auto ink = [&](const char* key) { return sc.brush(rt, colour(key)); };
    rt.PushAxisAlignedClip(rectF(r), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    const float mid = r.x0 + r.w() * 0.54f;
    rt.FillRectangle(rectF(r), ink("canvas"));
    for (float x = r.x0 + 6; x < mid; x += 11)
        for (float y = r.y0 + 6; y < r.y1; y += 11) rt.FillRectangle(D2D1::RectF(x - 0.7f, y - 0.7f, x + 0.7f, y + 0.7f), ink("grid"));
    const float top = r.y0 + r.h() * 0.3f, bottom = r.y0 + r.h() * 0.82f, x0 = r.x0 + r.w() * 0.07f, x1 = r.x0 + r.w() * 0.46f, xm = (x0 + x1) / 2;
    const float u = std::clamp(r.w() / 40, 2.6f, 5.5f);
    SymbolSpec d;
    d.scale = u;
    d.width = 1.5f;
    d.ink = ink("part");
    d.type = "R";
    d.cx = xm;
    d.cy = top;
    drawSymbol(rt, d);
    d.type = "C";
    d.rot = 1;
    d.cx = x1;
    d.cy = (top + bottom) / 2;
    drawSymbol(rt, d);
    rt.DrawLine({ x0, top }, { xm - 2 * u, top }, ink("wire-positive"), 1.8f);
    rt.DrawLine({ xm + 2 * u, top }, { x1, top }, ink("wire-negative"), 1.8f);
    rt.DrawLine({ x1, top }, { x1, d.cy - 2 * u }, ink("wire-negative"), 1.8f);
    rt.DrawLine({ x1, d.cy + 2 * u }, { x1, bottom }, ink("wire-zero"), 1.8f);
    rt.DrawLine({ x0, bottom }, { x1, bottom }, ink("wire-zero"), 1.8f);
    rt.DrawLine({ x0, top }, { x0, bottom }, ink("bus"), 3.0f);
    for (int k = 0; k < 2; ++k) rt.FillEllipse(D2D1::Ellipse({ x0 + (xm - x0) * (0.2f + 0.3f * static_cast<float>(k)), top }, 2, 2), ink("current"));
    const Rc p{ mid, r.y0, r.x1, r.y1 };
    rt.FillRectangle(rectF(p), ink("plot"));
    for (int k = 1; k < 4; ++k) {
        const float q = static_cast<float>(k) / 4;
        rt.DrawLine({ p.x0 + p.w() * q, p.y0 }, { p.x0 + p.w() * q, p.y1 }, ink(k == 2 ? "plot-axis" : "plot-grid"), 1);
        rt.DrawLine({ p.x0, p.y0 + p.h() * q }, { p.x1, p.y0 + p.h() * q }, ink(k == 2 ? "plot-axis" : "plot-grid"), 1);
    }
    const char* traces[] = { "trace1", "trace2", "trace3" };
    for (int t = 0; t < 3; ++t) {
        D2D1_POINT_2F last{};
        for (int k = 0; k <= 40; ++k) {
            const float q = static_cast<float>(k) / 40, ft = static_cast<float>(t);
            const D2D1_POINT_2F at{ p.x0 + q * p.w(), p.y0 + p.h() * (0.5f - (0.36f - 0.1f * ft) * std::sin(q * 9.4f + 1.1f * ft)) };
            if (k > 0) rt.DrawLine(last, at, ink(traces[t]), 1.6f);
            last = at;
        }
    }
    rt.PopAxisAlignedClip();
}

void label(ID2D1RenderTarget& rt, StyleCache& sc, const std::wstring& t, const Rc& r, uint32_t ink, float at) {   // at: 0 left, 0.5 centre, 1 right
    float w = 0, h = 0;
    textSize(sc, t, theme::kFont, DWRITE_FONT_WEIGHT_NORMAL, w, h);
    w = std::min(w, r.w() - 16);
    drawText(rt, sc, t, r.x0 + 8 + (r.w() - 16 - w) * at, r.y0 + (r.h() - h) / 2, ink, theme::kFont, r.w() - 16);
}

void drawSettingRow(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Button& b, bool hover) {
    rt.FillRoundedRectangle(roundF(b.r, 4), sc.brush(rt, theme::mix(theme::kPanel, theme::kText, hover ? 0.10 : 0.04)));
    label(rt, sc, wide(b.label), b.r, theme::kText, 0);
    const SettingDef* d = settingDef(b.key);
    if (d != nullptr && d->kind == SettingDef::Kind::Toggle) {
        const float x1 = b.r.x1 - 10, cy = (b.r.y0 + b.r.y1) / 2;
        const Rc pill{ x1 - 36, cy - 9, x1, cy + 9 };
        rt.FillRoundedRectangle(roundF(pill, 9), sc.brush(rt, b.on ? theme::kAccent : theme::mix(theme::kPanel, theme::kText, 0.22)));
        rt.FillEllipse(D2D1::Ellipse({ b.on ? x1 - 9 : x1 - 27, cy }, 6.5f, 6.5f), sc.brush(rt, b.on ? theme::kPanel : theme::kText));
        return;
    }
    std::wstring value;
    bool dim = false;
    if (b.key == "hex") {
        value = L"#" + wide(colourText(colourNow(s.settings.colour)));
    } else if (b.key == "savescheme") {
        value.clear();
    } else {
        value = wide(b.key.rfind("ai", 0) == 0 ? aiSettingValue(s, b.key, dim) : settingText(s.prefs, b.key));
    }
    const bool choice = b.key == "aiProvider" || (d != nullptr && d->kind == SettingDef::Kind::Choice);
    const bool editing = s.editPart == kSettingEdit && s.editKey == b.key;
    if (dim && !editing) {   // no value: what to do there
        drawValueBox(rt, sc, valueBox(b.r), L"", BoxLook::Text, hover);
        label(rt, sc, value, valueBox(b.r), theme::kDim, 0);
        return;
    }
    drawValueBox(rt, sc, valueBox(b.r), value, editing ? BoxLook::Editing : choice ? BoxLook::Choice : BoxLook::Text, hover);
}

void pickers(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const SettingsGeom& g) {
    const uint32_t c = colourNow(s.settings.colour);
    std::string name;
    for (const ColourDef& d : colourDefs())
        if (s.settings.colour == d.key) name = std::string(d.group) + ": " + d.label;
    drawText(rt, sc, wide(name), g.square.x0, g.page.y0 + 2, theme::kText, theme::kFont, g.square.w() - 70);
    rt.FillRoundedRectangle(roundF({ g.square.x1 - 60, g.page.y0, g.square.x1, g.page.y0 + 20 }, 4), sc.brush(rt, c));
    // The square: white to the hue from left to right, black over it from top to bottom.
    const auto gradient = [&](const Rc& r, bool down, const std::vector<D2D1_GRADIENT_STOP>& stops) {
        Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> col;
        Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> brush;
        if (FAILED(rt.CreateGradientStopCollection(stops.data(), static_cast<UINT32>(stops.size()), &col))) return;
        const D2D1_POINT_2F to = down ? D2D1::Point2F(r.x0, r.y1) : D2D1::Point2F(r.x1, r.y0);
        if (FAILED(rt.CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(r.x0, r.y0), to), col.Get(), &brush))) return;
        rt.FillRectangle(rectF(r), brush.Get());
    };
    gradient(g.square, false, { { 0, colorF(0xFFFFFFFFu) }, { 1, colorF(fromHsv({ s.settings.hue, 1, 1 })) } });
    gradient(g.square, true, { { 0, colorF(0x00000000u) }, { 1, colorF(0xFF000000u) } });
    std::vector<D2D1_GRADIENT_STOP> hues;
    for (int k = 0; k <= 6; ++k) hues.push_back({ static_cast<float>(k) / 6, colorF(fromHsv({ std::fmod(static_cast<float>(k) / 6, 1.0f), 1, 1 })) });
    gradient(g.hue, false, hues);
    const Hsv v = toHsv(c);
    const D2D1_ELLIPSE at = D2D1::Ellipse({ g.square.x0 + v.s * g.square.w(), g.square.y0 + (1 - v.v) * g.square.h() }, 6, 6);
    rt.DrawEllipse(at, sc.brush(rt, 0xFF000000u), 3);
    rt.DrawEllipse(at, sc.brush(rt, 0xFFFFFFFFu), 1.6f);
    const float hx = g.hue.x0 + s.settings.hue * g.hue.w();
    const D2D1_RECT_F mark = D2D1::RectF(hx - 3, g.hue.y0 - 2, hx + 3, g.hue.y1 + 2);
    rt.DrawRectangle(mark, sc.brush(rt, 0xFF000000u), 3);
    rt.DrawRectangle(mark, sc.brush(rt, 0xFFFFFFFFu), 1.6f);
    if (g.preview.h() > 40) preview(rt, sc, g.preview, colourNow);
}

void drawScheme(ID2D1RenderTarget& rt, StyleCache& sc, const Button& b, bool hover) {
    const auto colour = [&](const char* key) { return schemeColour(b.key, key); };
    preview(rt, sc, { b.r.x0, b.r.y0, b.r.x1, b.r.y1 - 24 }, colour);
    const Rc foot{ b.r.x0, b.r.y1 - 24, b.r.x1, b.r.y1 };
    rt.FillRectangle(rectF(foot), sc.brush(rt, colour("panel")));
    label(rt, sc, wide(b.label), foot, colour("text"), 0);
    rt.DrawRoundedRectangle(roundF(b.r, 3), sc.brush(rt, b.on ? theme::kAccent : hover ? theme::kDim : theme::kLine), b.on ? 3.0f : 1.0f);
}

}  // namespace

void drawDialogButton(ID2D1RenderTarget& rt, StyleCache& sc, const Button& b, bool hover) {
    const bool page = b.kind == "page";
    const double lift = hover && b.enabled ? 0.14 : page ? 0.0 : 0.07;
    rt.FillRoundedRectangle(roundF(b.r, 4), sc.brush(rt, b.on ? theme::mix(theme::kPanel, theme::kAccent, 0.25) : theme::mix(theme::kPanel, theme::kText, lift)));
    if (!page || b.on) rt.DrawRoundedRectangle(roundF(b.r, 4), sc.brush(rt, b.on || b.kind == "close" ? theme::kAccent : theme::kLine), 1.0f);
    label(rt, sc, wide(b.label), b.r, b.enabled ? theme::kText : theme::mix(theme::kPanel, theme::kDim, 0.6), page ? 0.06f : 0.5f);
}

void drawSettings(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s) {
    const SettingsGeom g = settingsGeom(s);
    dialogBox(rt, sc, s, g.box, 0x40000000u);
    drawText(rt, sc, L"Settings", g.box.x0 + 18, g.box.y0 + 15, theme::kText, 16, 200, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    rt.DrawLine({ g.page.x0 - 10, g.page.y0 }, { g.page.x0 - 10, g.page.y1 }, sc.brush(rt, theme::kLine), 1.0f);
    for (const auto& [r, t] : g.headings) drawText(rt, sc, wide(t), r.x0, r.y0 + 5, theme::kDim, theme::kFontSmall, r.w(), DWRITE_FONT_WEIGHT_SEMI_BOLD);
    std::wstring tip;
    for (const Button& b : g.buttons) {
        const bool hover = b.r.has(s.mouseX, s.mouseY);
        if (hover && !b.tip.empty()) tip = wide(b.tip);
        if (b.kind == "set") {
            drawSettingRow(rt, sc, s, b, hover);
        } else if (b.kind == "scheme") {
            drawScheme(rt, sc, b, hover);
        } else if (b.kind == "model") {
            if (b.on || hover) rt.FillRoundedRectangle(roundF(b.r, 3), sc.brush(rt, b.on ? theme::mix(theme::kPanel, theme::kAccent, 0.25) : theme::mix(theme::kPanel, theme::kText, 0.08)));
            label(rt, sc, wide(b.label), b.r, theme::kText, 0);
        } else if (b.kind == "colour") {
            if (b.on || hover)
                rt.FillRoundedRectangle(roundF(b.r, 3), sc.brush(rt, b.on ? theme::mix(theme::kPanel, theme::kAccent, 0.25) : theme::mix(theme::kPanel, theme::kText, 0.08)));
            const Rc sw{ b.r.x0 + 8, b.r.y0 + 4, b.r.x0 + 38, b.r.y1 - 4 };
            rt.FillRoundedRectangle(roundF(sw, 3), sc.brush(rt, colourNow(b.key)));
            rt.DrawRoundedRectangle(roundF(sw, 3), sc.brush(rt, theme::mix(theme::kLine, theme::kText, 0.3)), 1);
            Rc t = b.r;
            t.x0 += 42;
            label(rt, sc, wide(b.label) + (s.prefs.colours.count(b.key) != 0 ? L"  •" : L""), t, theme::kText, 0);
        } else {
            drawDialogButton(rt, sc, b, hover);
        }
    }
    if (g.list.w() > 0) {
        if (g.square.w() > 0) pickers(rt, sc, s, g);
        if (g.total > g.capacity) {
            const float y0 = g.list.y0, h = g.list.h(), a = y0 + h * static_cast<float>(g.top) / static_cast<float>(g.total);
            rt.FillRoundedRectangle(roundF({ g.list.x1 - 5, a, g.list.x1 - 1, a + h * static_cast<float>(g.capacity) / static_cast<float>(g.total) }, 2),
                                    sc.brush(rt, theme::mix(theme::kLine, theme::kText, 0.3)));
        }
    }
    if (g.text.w() > 0) {
        bool wrong = false;
        const bool ai = settingPages()[static_cast<size_t>(s.settings.page)] == "AI";
        const std::string text = ai ? aiSettingSays(s, wrong) : s.update.text;
        wrapped(rt, sc, text, g.text, wrong ? theme::kError : theme::kText, theme::kFont, static_cast<size_t>(std::max(1.0f, g.text.h() / (theme::kFont + 5))));
    }
    const bool bad = !s.message.empty() && s.messageIsError;
    drawText(rt, sc, bad ? wide(s.message) : tip, g.page.x0, g.box.y1 - 38, bad ? theme::kError : theme::kDim, theme::kFontSmall, g.page.w() - 110);
}

void drawAbout(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s) {
    const SettingsGeom g = aboutGeom(s);
    dialogBox(rt, sc, s, g.box, 0x80000000u);
    // The emblem: a resistor and what a scope makes of it.
    rt.FillRoundedRectangle(roundF(g.preview, 14), sc.brush(rt, theme::kCanvas));
    rt.DrawRoundedRectangle(roundF(g.preview, 14), sc.brush(rt, theme::kAccent), 2);
    SymbolSpec d;
    d.cx = (g.preview.x0 + g.preview.x1) / 2;
    d.cy = g.preview.y0 + 32;
    d.scale = 15;
    d.width = 3;
    d.ink = sc.brush(rt, theme::kPart);
    drawSymbol(rt, d);
    D2D1_POINT_2F last{};
    for (int k = 0; k <= 60; ++k) {
        const float q = static_cast<float>(k) / 60;
        const D2D1_POINT_2F at{ g.preview.x0 + 14 + q * (g.preview.w() - 28), g.preview.y0 + 68 - 13 * std::sin(q * 12.566f) };
        if (k > 0) rt.DrawLine(last, at, sc.brush(rt, theme::traceColor(0)), 3);
        last = at;
    }
    float y = g.text.y0;
    const auto line = [&](const std::wstring& t, uint32_t ink, float size, float step, DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_NORMAL) {
        drawText(rt, sc, t, g.text.x0, y, ink, size, g.text.w(), weight);
        y += step;
    };
    line(L"Melange", theme::kText, 26, 38, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    line(wide("Version " MELANGE_VERSION "   (64-bit, built " __DATE__ ")"), theme::kDim, theme::kFont, 32);
    line(L"A circuit simulator: draw it, watch it run, measure it.", theme::kText, theme::kFont, 28);
    line(L"SPICE device models, sparse matrices, live simulation, Direct2D.", theme::kDim, theme::kFontSmall, 18);
    line(programInstalled() ? L"The settings are in %LOCALAPPDATA%\\Melange\\Melange.ini." : L"The settings are in Melange.ini beside the program.", theme::kDim, theme::kFontSmall, 34);
    line(L"© 2026 Wimukthi Bandara", theme::kText, theme::kFont, 24);
    for (const Button& b : g.buttons) drawDialogButton(rt, sc, b, b.r.has(s.mouseX, s.mouseY));
}

}  // namespace ohm
