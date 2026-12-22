// src/app/component_form.cpp - where everything of the component editor is: the model's text on the left; name, symbol
// and pins on the right.
#include "component_geom.h"

#include <algorithm>
#include <cmath>

namespace ohm {

namespace {

Button made(const Rc& r, const char* kind, const std::string& key, const std::string& label, const std::string& tip = "", bool on = false, bool enabled = true) {
    Button b;
    b.act = Act::Dialog;
    b.r = r;
    b.kind = kind;
    b.key = key;
    b.label = label;
    b.tip = tip;
    b.on = on;
    b.enabled = enabled;
    return b;
}

constexpr float kPinRow = 28;

/// The left side for a SPICE text: where it comes from, the text, which part of it.
void modelGeom(const UiState& s, ComponentGeom& g, float lx0, float lx1, float by, float bottom) {
    const ComponentDraft& d = s.component.d;
    const float bw = (lx1 - lx0 - 16) / 3;
    g.buttons.push_back(made({ lx0, by, lx0 + bw, by + 30 }, "comp", "paste", "Paste it", "Takes the SPICE text you copied, from a web page or a file (Ctrl+V)", d.text.empty()));
    g.buttons.push_back(made({ lx0 + bw + 8, by, lx0 + 2 * bw + 8, by + 30 }, "comp", "file", "Open a file\xE2\x80\xA6", "Reads a .lib, .mod, .sub, .cir or .txt file"));
    g.buttons.push_back(made({ lx0 + 2 * bw + 16, by, lx1, by + 30 }, "comp", "example", "Show an example", "A small model to change into your own", false, true));
    g.status = { lx0, bottom - 54, lx1, bottom };
    g.text = { lx0, by + 40, lx1, g.status.y0 - 8 };
    if (d.choices.size() > 1) {   // a file of several parts: which one
        g.text.y1 -= 36;
        g.buttons.push_back(made({ lx0, g.text.y1 + 6, lx0 + 32, g.text.y1 + 34 }, "comp", "before", "\xE2\x97\x80", "The one before", false, d.chosen > 0));
        g.buttons.push_back(made({ lx0 + 38, g.text.y1 + 6, lx1 - 38, g.text.y1 + 34 }, "comp", "which", d.choices[static_cast<size_t>(d.chosen)] + "   (" + std::to_string(d.chosen + 1) + " of " +
                                      std::to_string(d.choices.size()) + " in this text)", "The text holds several parts: a component is one of them. Click for the list", true));
        g.buttons.push_back(made({ lx1 - 32, g.text.y1 + 6, lx1, g.text.y1 + 34 }, "comp", "after", "\xE2\x96\xB6", "The next one", false, d.chosen + 1 < static_cast<int>(d.choices.size())));
    }
}

/// The left side for a drawing: which one.
void drawingGeom(const UiState& s, ComponentGeom& g, float x0, float x1, float y, float bottom) {
    const ComponentForm& f = s.component;
    g.status = { x0, bottom - 54, x1, bottom };
    const int n = static_cast<int>(f.sheets.size()), fit = std::max(2, static_cast<int>((g.status.y0 - 150 - y) / 34));
    const int from = std::clamp(f.textTop, 0, std::max(0, n - fit));
    float by = y;
    for (int i = from; i < std::min(n, from + fit); ++i, by += 34) {
        const FormSheet& q = f.sheets[static_cast<size_t>(i)];
        const bool ok = !q.text.empty();
        g.buttons.push_back(made({ x0, by, x1, by + 30 }, "comp", "sheet:" + std::to_string(i), q.label + "   " + (q.pins == 0 ? "no ports yet" : std::to_string(q.pins) + (q.pins == 1 ? " pin" : " pins") + (ok ? "" : ", but it cannot be used yet")),
                                 ok ? "Makes the component from this drawing; the drawing stays as it is" : q.error, i == f.picked, ok));
    }
    g.help = { x0, by + 10, x1, g.status.y0 - 4 };
}

/// The left side for an AI chat: three steps, then what came of it.
void askGeom(const UiState& s, ComponentGeom& g, float x0, float x1, float y, float bottom) {
    const ComponentForm& f = s.component;
    const bool low = bottom - y < 330;   // a small window: the words get less room
    const float gap = low ? 6.0f : 16.0f, bx = x0 + 22, bw = std::min(210.0f, (x1 - bx) * 0.5f);
    const auto words = [&](float top, float h) { g.steps.push_back({ bx, top, x1, top + h }); };
    words(y, 18);
    g.buttons.push_back(made({ bx, y + 20, x1, y + 48 }, "box", "part", ""));
    y += 48 + gap;
    words(y, 36);
    g.buttons.push_back(made({ bx, y + 42, bx + bw, y + 72 }, "comp", "question", "Copy the question", "Puts it on the clipboard. It asks for the figures Melange needs, in a form Melange can read", !f.asked && !f.answered));
    y += 72 + gap;
    words(y, 36);
    g.buttons.push_back(made({ bx, y + 42, bx + bw, y + 72 }, "comp", "answer", "Paste the answer", "Reads the answer you copied from the chat (Ctrl+V)", f.asked));
    y += 72 + gap;
    g.status = { x0, bottom - 18, x1, bottom };
    g.help = { x0, y, x1, bottom - 36 };
    if (f.answered && !askProblems(f).empty()) {
        g.help.y1 = bottom - 54;
        g.buttons.push_back(made({ bx, bottom - 50, bx + bw, bottom - 20 }, "comp", "correct", "Copy a correction", "Asks the same chat to put these things right; then paste its new answer", !f.asked));
    }
}

}  // namespace

std::string pinPlaceName(const ChipDrawing& d, const PinSpot& p) {
    if (d.shape == ChipDrawing::Shape::Amp) return p.side == 'L' ? (p.slot == 0 ? "in -" : "in +") : p.side == 'R' ? "out" : p.side == 'T' ? "V+" : "V-";
    return p.side == 'L' ? "Left" : p.side == 'R' ? "Right" : p.side == 'T' ? "Top" : "Bottom";
}

ComponentGeom componentGeom(const UiState& s) {
    ComponentGeom g;
    const ComponentForm& f = s.component;
    const ComponentDraft& d = f.d;
    const float w = std::min(f.values || f.ask ? 1080.0f : 980.0f, s.w - 24), h = std::min(700.0f, s.h - 24), x = (s.w - w) / 2, y = (s.h - h) / 2;
    g.box = { x, y, x + w, y + h };
    const float lx0 = x + 18, lx1 = x + w * (f.values || f.ask ? 0.57f : 0.50f), rx0 = lx1 + 22, rx1 = x + w - 18, bottom = y + h - 58;
    // The model: from values or from a text.
    const float by = y + 74, quarter = (lx1 - lx0 - 24) / 4;
    g.headings.push_back({ { lx0, y + 50, lx1, y + 68 }, "1   What it does: take it from" });
    g.buttons.push_back(made({ lx0, by, lx0 + quarter, by + 30 }, "comp", "values", "Its datasheet", d.kind.empty() || f.values ? "Enter the figures of the datasheet; Melange writes the model" :
                             "Makes the model from the values again; what was changed in the text goes", f.values && !f.ask));
    g.buttons.push_back(made({ lx0 + quarter + 8, by, lx0 + 2 * quarter + 8, by + 30 }, "comp", "ask", "An AI chat", "Any AI chat reads the datasheet for you; Melange writes the question and checks the answer", f.ask));
    g.buttons.push_back(made({ lx0 + 2 * quarter + 16, by, lx0 + 3 * quarter + 16, by + 30 }, "comp", "drawing", "A drawing", "Draw what is inside it as a circuit; its ports become the pins", !f.values && f.drawing && !f.ask));
    g.buttons.push_back(made({ lx0 + 3 * quarter + 24, by, lx1, by + 30 }, "comp", "spice", "A SPICE model", "Paste or open the maker's model, or see and change the text of this one", !f.values && !f.drawing && !f.ask));
    if (f.ask) askGeom(s, g, lx0, lx1, by + 44, bottom);
    else if (f.values) valuesGeom(s, g, lx0, lx1, by + 40, bottom);
    else if (f.drawing) drawingGeom(s, g, lx0, lx1, by + 40, bottom);
    else modelGeom(s, g, lx0, lx1, by + 40, bottom);
    // The name.
    g.headings.push_back({ { rx0, y + 50, rx1, y + 68 }, "2   What it is called" });
    g.buttons.push_back(made({ rx0, by, rx1, by + 30 }, "box", "name", "Name"));
    g.buttons.push_back(made({ rx0, by + 34, rx1, by + 64 }, "box", "note", "What it is"));
    // The symbol and its pins.
    const float sy = by + 94;
    g.headings.push_back({ { rx0, sy, rx1, sy + 18 }, "3   Its symbol" });
    const bool chip = d.type == "X";
    float py = sy + 24;
    if (chip) {
        const bool amp = d.drawing.shape == ChipDrawing::Shape::Amp;
        const bool can = d.pins.size() == 3 || d.pins.size() == 5;
        const float cw = (rx1 - rx0 - 16) / 3;
        g.buttons.push_back(made({ rx0, py, rx0 + cw, py + 28 }, "comp", "box", "A box", "A box with the pins' names in it", !amp));
        g.buttons.push_back(made({ rx0 + cw + 8, py, rx0 + 2 * cw + 8, py + 28 }, "comp", "amp", "Op-amp", can ? "A triangle with + and -" : "Only for 3 pins (two inputs, output) or 5 (and two supplies)", amp, can));
        g.buttons.push_back(made({ rx0 + 2 * cw + 16, py, rx1, py + 28 }, "comp", "arrange", "Arrange by name", "Puts the pins where their names say: supplies on top, ground below, outputs on the right"));
        py += 36;
    }
    const float left = bottom - py;
    const float ph = chip ? std::clamp(left - 24 - kPinRow * static_cast<float>(d.pins.size()), std::min(150.0f, left * 0.5f), std::max(150.0f, left * 0.62f)) : std::min(left, 200.0f);
    g.preview = { rx0, py, rx1, py + ph };
    if (chip) {
        const ChipSize z = chipSize(d.drawing);
        g.scale = std::min({ 24.0, static_cast<double>(g.preview.w() - 20) / (2.0 * (z.w + 2)), static_cast<double>(g.preview.h() - 12) / (2.0 * (z.h + 1.6)) });
        g.cx = (g.preview.x0 + g.preview.x1) / 2;
        g.cy = (g.preview.y0 + g.preview.y1) / 2;
        if (f.drag >= 0) g.scale = f.scale, g.cx = f.cx, g.cy = f.cy;
        const float ly = g.preview.y1 + 22;
        g.capacity = std::max(1, static_cast<int>((bottom - ly) / kPinRow));
        const int n = static_cast<int>(d.pins.size());
        g.top = std::clamp(f.top, 0, std::max(0, n - g.capacity));
        for (int k = g.top; k < std::min(n, g.top + g.capacity); ++k) {
            const float ry = ly + kPinRow * static_cast<float>(k - g.top), rw = rx1 - rx0 - 10;
            const std::string i = std::to_string(k);
            g.rows.push_back({ { rx0, ry, rx1 - 10, ry + kPinRow - 2 }, k });
            g.buttons.push_back(made({ rx0 + rw * 0.25f, ry, rx0 + rw * 0.58f, ry + kPinRow - 3 }, "box", "label:" + i, ""));
            g.buttons.push_back(made({ rx0 + rw * 0.60f, ry, rx0 + rw * 0.76f, ry + kPinRow - 3 }, "box", "number:" + i, ""));
            g.buttons.push_back(made({ rx0 + rw * 0.78f, ry, rx0 + rw, ry + kPinRow - 3 }, "comp", "side:" + i, pinPlaceName(d.drawing, d.drawing.pins[static_cast<size_t>(k)]),
                                     "Where the pin is; click for the next side, or drag the pin in the picture"));
        }
    }
    // Below.
    g.foot = { lx0, y + h - 44, rx1 - 340, y + h - 14 };
    g.buttons.push_back(made({ rx1 - 330, y + h - 46, rx1 - 250, y + h - 14 }, "comp", "clear", "Clear", "Empties the form", false, !d.text.empty() || !d.kind.empty()));
    g.buttons.push_back(made({ rx1 - 242, y + h - 46, rx1 - 162, y + h - 14 }, "comp", "close", "Close", "Closes the window; what you have so far stays for the next time"));
    g.buttons.push_back(made({ rx1 - 154, y + h - 46, rx1, y + h - 14 }, "comp", "save", f.part.empty() ? "Save and place it" : "Save and use it",
                             "Saves it as a file in Documents\\Melange\\Libraries", d.ready() && !d.name.empty(), d.ready() && !d.name.empty()));
    return g;
}

int componentPinAt(const UiState& s, const ComponentGeom& g, float x, float y) {
    if (s.component.d.type != "X" || !g.preview.has(x, y)) return -1;
    const ChipDrawing& d = s.component.d.drawing;
    int best = -1;
    double near = 0.9 * g.scale + 4;
    for (size_t k = 0; k < d.pins.size(); ++k) {
        const Pt p = chipPin(d, d.pins[k]);
        const double r = std::hypot(g.cx + p.x * g.scale - x, g.cy + p.y * g.scale - y);
        if (r < near) near = r, best = static_cast<int>(k);
    }
    return best;
}

std::pair<char, int> componentPlaceAt(const UiState& s, float x, float y) {
    const ComponentForm& f = s.component;
    const ChipSize z = chipSize(f.d.drawing);
    const double gx = (x - f.cx) / f.scale, gy = (y - f.cy) / f.scale;
    const std::pair<char, double> out[] = { { 'L', -gx - z.w }, { 'R', gx - z.w }, { 'T', -gy - z.h }, { 'B', gy - z.h } };
    const auto it = std::max_element(std::begin(out), std::end(out), [](const auto& a, const auto& b) { return a.second < b.second; });
    if (f.d.drawing.shape == ChipDrawing::Shape::Amp) return { it->first, it->first == 'L' && gy > 0 ? 1 : 0 };
    const bool level = it->first == 'L' || it->first == 'R';
    const int places = std::max(level ? z.rows : z.cols, 1);
    return { it->first, std::max(0, static_cast<int>(std::lround(((level ? gy : gx) + places - 1) / 2))) };
}

}  // namespace ohm
