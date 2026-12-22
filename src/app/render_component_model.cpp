// src/app/render_component_model.cpp - draws the left side of the component editor: the datasheet's values with what the
// model does, the drawings to choose from, or the SPICE text.
#include "render_component.h"

#include "help_text.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace ohm {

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

void drawAsk(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const ComponentGeom& g) {
    const ComponentForm& f = s.component;
    static const char* kSteps[] = { "Which part is it?", "Paste the question into an AI chat, such as Claude, ChatGPT or Gemini, and attach the datasheet, best as a PDF.",
                                    "Copy the whole answer in the chat, come back and paste it. Melange fills in the form and measures the model." };
    for (size_t k = 0; k < g.steps.size() && k < 3; ++k) {
        drawText(rt, sc, std::wstring(1, static_cast<wchar_t>(L'a' + k)), g.steps[k].x0 - 22, g.steps[k].y0, theme::kAccent, theme::kFont, 18, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        wrapped(rt, sc, kSteps[k], g.steps[k], theme::kText, theme::kFont, 2);
    }
    const size_t most = static_cast<size_t>(std::max(1.0f, g.help.h() / (theme::kFont + 5)));
    if (!f.answered) {
        wrapped(rt, sc, "Melange sends nothing anywhere: only what you paste yourself goes to the chat. An AI can misread a datasheet, so guesses are marked and every value shows its page: check those that matter.",
                g.help, theme::kDim, theme::kFont, most);
        return;
    }
    const std::vector<std::string> bad = askProblems(f);
    if (bad.empty()) {
        const bool all = std::all_of(f.checks.begin(), f.checks.end(), [](const FormCheck& c) { return c.job.done(); });
        wrapped(rt, sc, (all ? "\xE2\x9C\x93  The answer is in the form. " : "Measuring the model\xE2\x80\xA6 ") + f.told, g.help, all ? theme::kAccent : theme::kDim, theme::kFont, most);
        return;
    }
    std::string text = "Not right yet: " + bad[0];
    for (size_t k = 1; k < bad.size(); ++k) text += (text.back() == '.' ? " Also: " : ". Also: ") + bad[k];
    wrapped(rt, sc, text, g.help, theme::kError, theme::kFont, most);
}

void drawDrawings(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const ComponentGeom& g) {
    float y = g.help.y0;
    if (s.component.sheets.empty()) drawText(rt, sc, L"There is no drawing yet.", g.help.x0, y, theme::kText, theme::kFont, g.help.w()), y += 26;
    const size_t wide1 = static_cast<size_t>(std::max(20.0f, (g.help.w() - 22) / (theme::kFont * 0.5f)));
    int n = 0;
    for (const char* step : { "Draw what is inside it: on a sheet of its own (right-click in the drawing, New sheet) or in the main drawing.",
                              "Put a port (key Z) on every wire that is to be a pin, named as in the datasheet. A ground pin gets a port too, not the ground symbol.",
                              "Come back here and choose that drawing.", "Or select parts in a drawing, right-click them and choose Make a component of these." }) {
        const std::vector<std::string> lines = wrapLines(step, wide1);
        if (y + 18 * static_cast<float>(lines.size()) > g.help.y1) break;
        drawText(rt, sc, n < 3 ? std::to_wstring(n + 1) : L"\x2022", g.help.x0, y, theme::kAccent, theme::kFont, 18, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        for (const std::string& l : lines) drawText(rt, sc, wide(l), g.help.x0 + 22, y, theme::kDim, theme::kFont, g.help.w() - 22), y += 18;
        y += 7;
        ++n;
    }
}

void drawValueText(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Button& b, const std::string& given, bool guess, bool editing) {
    if (editing) return;   // drawn last, over the rows below
    drawValueBox(rt, sc, b.r, L"", BoxLook::Text, b.r.has(s.mouseX, s.mouseY));
    std::string text = given;
    if (text.empty())
        for (const FormCheck& c : s.component.checks)
            if ("value:" + c.key == b.key && c.job.done() && c.job.ok()) text = c.job.result().detail;
    if (text.empty()) text = "Click to enter it, a row a line, such as 0 1 = 1";
    std::vector<std::string> lines;
    size_t longest = 1;
    std::istringstream in(text);
    for (std::string l; std::getline(in, l); lines.push_back(l)) longest = std::max(longest, l.size());
    const size_t rows = std::max<size_t>(1, static_cast<size_t>((b.r.h() - 6) / 16));
    const float cw = guess && given.empty() ? 7.0f * static_cast<float>(longest) + 22 : b.r.w();   // a table of its own in columns
    const uint32_t ink = guess ? theme::mix(theme::kPanel, theme::kDim, 0.75) : theme::kText;
    rt.PushAxisAlignedClip(D2D1::RectF(b.r.x0 + 6, b.r.y0 + 2, b.r.x1 - 4, b.r.y1 - 2), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    for (size_t k = 0; k < lines.size(); ++k) {
        const float x = b.r.x0 + 8 + cw * static_cast<float>(k / rows);
        if (cw >= b.r.w() && k >= rows) break;
        const bool more = cw >= b.r.w() && k + 1 == rows && lines.size() > rows;
        drawText(rt, sc, more ? L"\x2026 " + std::to_wstring(lines.size() - k) + L" more lines" : wide(lines[k]), x, b.r.y0 + 4 + 16 * static_cast<float>(k % rows), more ? theme::kDim : ink, theme::kFontSmall, 700, kFixedWidth);
    }
    rt.PopAxisAlignedClip();
}

/// The datasheet's values: what is asked, what was given, and what the model does.
void drawValues(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const ComponentGeom& g) {
    const ComponentForm& f = s.component;
    const ComponentKind* k = findKind(f.d.kind);
    if (k == nullptr) {
        drawText(rt, sc, L"What is it?", g.help.x0, g.buttons[2].r.y1 + 12, theme::kText, theme::kFont, g.help.w());
        std::string about = "Not in the list? Then draw its inside (A drawing), or take its maker's model (A SPICE model).";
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
    if (!f.told.empty()) help = f.told;
    const auto guesses = std::count_if(f.d.given.begin(), f.d.given.end(), [](const auto& v) { return v.second.page == "guess"; });
    size_t done = 0, good = 0;
    std::string bad;
    for (const FormCheck& c : f.checks) {
        if (!c.job.done()) continue;
        ++done;
        const KindValue& q = *k->value(c.key);
        if (c.job.ok() && c.job.result().ok) ++good;
        else if (bad.empty()) bad = q.ask + (c.job.ok() && !c.job.result().detail.empty() ? ": " + c.job.result().detail : c.job.ok() && c.job.result().error.empty() ? " is " + kindNumber(c.job.result().value) + " " + q.unit + " in the model" : ": " + (c.job.ok() ? c.job.result().error : c.job.error()));
    }
    for (const auto& [r, i] : g.values) {
        const KindValue& q = k->values[static_cast<size_t>(i)];
        const KindCheck* c = k->check(q.key);
        if (r.has(s.mouseX, s.mouseY)) {
            rt.FillRoundedRectangle(roundF({ r.x0 - 4, r.y0 - 1, r.x1 + 2, r.y1 }, 3), sc.brush(rt, theme::mix(theme::kPanel, theme::kText, 0.07)));
            if (s.mouseX >= g.modelX - 6) help = c == nullptr ? "It is a condition of the other values: nothing to measure." : "How it is measured on the model: " + c->how;
            else help = q.look;
        } else if (s.editPart == kSettingEdit && s.editKey == "comp:value:" + q.key) {
            help = q.look;
        }
        const bool typical = f.d.given.count(q.key) == 0;
        drawText(rt, sc, wide(q.ask), r.x0 + 2, r.y0 + 4, typical ? theme::mix(theme::kDim, theme::kText, 0.4) : theme::kText, theme::kFont, r.w() * 0.42f);
        if (q.choices.empty() && q.text.empty()) drawText(rt, sc, wide(q.unit), g.unitX, r.y0 + 4, theme::kDim, theme::kFont, g.pageX - g.unitX - 4);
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
        const std::string rows = measured && q.text == "table" ? kindNumber(v) + " of " + kindNumber(at->job.result().wanted) : "";
        drawText(rt, sc, !rows.empty() ? wide(rows) : measured ? wide(kindNumber(std::atof(three))) : L"no result", g.modelX + 18, r.y0 + 4, ok ? theme::kText : theme::kError, theme::kFont, r.x1 - g.modelX - 18);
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
    else if (good == done) drawText(rt, sc, L"✓  Measured on the model: all " + wide(all) + L" values come out as entered" + wide(guesses == 0 ? "" : guesses == 1 ? ". 1 is a guess: check it" : ". " + std::to_string(guesses) + " are guesses: check them"), g.status.x0, g.status.y0, theme::kAccent, theme::kFont, g.status.w());
    else drawText(rt, sc, L"✗  " + wide(std::to_string(good) + " of " + all + " values fit. " + (f.answered ? "An AI chat, above, can correct it. " : "") + bad), g.status.x0, g.status.y0, theme::kError, theme::kFont, g.status.w());
}

}  // namespace ohm
