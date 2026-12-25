// src/app/edit_card.cpp - the card beside the text box being typed into: where it is, and what it says (what to type,
// examples to click).  help_text.cpp has the sentences.
#include "formula.h"
#include "help_text.h"
#include "ui.h"
#include "../core/sch_analysis.h"

#include <algorithm>

namespace ohm {

std::vector<std::string> wrapLines(const std::string& text, size_t width) {
    std::vector<std::string> out;
    std::string line;
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find(' ', at), text.size());
        const std::string word = text.substr(at, end - at);
        if (!line.empty() && line.size() + 1 + word.size() > width) {
            out.push_back(line);
            line.clear();
        }
        if (!line.empty()) line += ' ';
        line += word;
        at = end + 1;
    }
    if (!line.empty()) out.push_back(line);
    return out;
}

Rc valueBox(const Rc& row) { return { row.x0 + row.w() * 0.46f, row.y0 + 2, row.x1 - 2, row.y1 - 2 }; }

EditCardGeom editCardGeom(const UiState& s) {
    EditCardGeom g;
    const EditHelp& h = s.edit;
    const Rc area = surfaceRect(s, surfaceAt(s, h.anchor.x0, h.anchor.y0));
    const float w = std::min(h.own ? 480.0f : 300.0f, area.w() - 12);
    const size_t chars = static_cast<size_t>(std::max(20.0f, (w - 24) / 6.0f));
    g.hint = wrapLines(h.hint, chars);
    g.error = wrapLines(h.error, chars);
    g.live = wrapLines(h.live, chars - 3);
    // Heights first, from the top of the card.
    float y = 32;
    const float inputY = y;
    if (h.own) y += 42;
    const float liveY = y;
    y += 16 * static_cast<float>(g.live.size()) + (g.live.empty() ? 0 : 12);
    const float errorY = y;
    y += 16 * static_cast<float>(g.error.size()) + (g.error.empty() ? 0 : 6);
    const float hintY = y;
    y += 16 * static_cast<float>(g.hint.size()) + 6;
    const float exampleY = y;
    if (!h.examples.empty()) y += 18 + 24 * static_cast<float>(h.examples.size()) + 4;
    const float chipY = y;
    std::vector<Rc> chips;
    if (!h.names.empty()) {
        float cx = 12, cy = y + 18;
        for (const std::string& n : h.names) {
            const float cw = 16 + 6.8f * static_cast<float>(n.size());
            if (cx > 12 && cx + cw > w - 12) {
                cx = 12;
                cy += 26;
            }
            chips.push_back({ cx, cy, cx + cw, cy + 22 });
            cx += cw + 6;
        }
        y = cy + 30;
    }
    const float buttonY = y;
    if (h.own) y += 36;
    const float height = y + 6;

    // Where: a box of its own opens above what was clicked when that leaves room, the rest to the left of the row.
    float x0 = h.anchor.x0, y0 = h.anchor.y0 - height - 6;
    if (!h.above || y0 < area.y0 + 4) {
        x0 = h.anchor.x0 - w - 10;
        y0 = h.anchor.y0 - 4;
        if (h.above || x0 < area.x0 + 4) {
            x0 = h.anchor.x0;
            y0 = h.anchor.y1 + 6;
            if (y0 + height > area.y1 - 4) y0 = h.anchor.y0 - height - 6;
        }
    }
    x0 = std::clamp(x0, area.x0 + 4, std::max(area.x0 + 4, area.x1 - w - 4));
    y0 = std::clamp(y0, area.y0 + 4, std::max(area.y0 + 4, area.y1 - height - 4));
    g.card = { x0, y0, x0 + w, y0 + height };
    g.input = h.own ? Rc{ x0 + 12, y0 + inputY, x0 + w - 12, y0 + inputY + 32 } : valueBox(h.anchor);
    g.liveY = y0 + liveY;
    g.errorY = y0 + errorY;
    g.hintY = y0 + hintY;
    g.exampleY = y0 + exampleY;
    g.chipY = y0 + chipY;
    for (size_t k = 0; k < h.examples.size(); ++k) {
        const float ry = y0 + exampleY + 18 + 24 * static_cast<float>(k);
        g.rows.push_back({ x0 + 8, ry, x0 + w - 8, ry + 23 });
    }
    for (const Rc& c : chips) g.chips.push_back({ x0 + c.x0, y0 + c.y0, x0 + c.x1, y0 + c.y1 });
    if (h.own) {
        g.cancel = { x0 + w - 96, y0 + buttonY, x0 + w - 12, y0 + buttonY + 28 };
        g.ok = { x0 + w - 188, y0 + buttonY, x0 + w - 104, y0 + buttonY + 28 };
    }
    return g;
}

bool onEditCard(const UiState& s, float x, float y) { return s.editPart >= 0 && !s.edit.title.empty() && editCardGeom(s).card.has(x, y); }

EditHelp fieldHelp(const Field& f, const std::string& type, const Schematic& doc, const Analysis* a) {
    EditHelp h;
    h.title = f.label;
    h.hint = fieldHint(f.key, f.unit, type);
    h.examples = fieldExamples(f.key, f.unit, type);
    h.own = f.key == "expr" || (f.key == "text" && type.empty());
    // A name of something: what the circuit has to offer.
    const bool ref = f.key.rfind("ref", 0) == 0, source = f.key == "source", output = f.key == "output" || f.key == "outputRef";
    if (f.key == "stepParam" && a != nullptr) {   // the values that part has
        h.examples.clear();
        for (const Part& p : doc.parts)
            if (p.comp.id == a->step.part && p.type == Part::Type::Component)
                for (const ParamDef* d : stepParams(p.comp))
                    if (h.examples.size() < 7) h.examples.push_back({ d->label, "Now " + formatValue(p.comp.get(d->name) * d->display, d->unit) });
        return h;
    }
    const bool step = f.key == "step";
    if (!ref && !source && !output && !step && f.key != "part") return h;
    h.examples.clear();
    if (step) h.examples.push_back({ "temp", "The temperature of the whole circuit" });
    for (const Part& p : doc.parts) {
        if (h.examples.size() >= 7) break;
        const std::string& t = p.comp.type;
        const bool component = p.type == Part::Type::Component;
        if (component && ((source && (t == "V" || t == "I")) || (ref && t == (type == "K" ? "L" : "V")) || (output && type == "dc" && t == "V")))
            h.examples.push_back({ p.comp.id, findType(t)->title });
        else if (component && step && (t == "R" || t == "C" || t == "L" || t == "V"))
            h.examples.push_back({ p.comp.id, findType(t)->title + (t == "V" ? std::string() : ", " + formatValue(p.comp.get("value"), "")) });
        else if (component && f.key == "part" && (t == "R" || t == "V" || t == "I" || t == "C"))
            h.examples.push_back({ p.comp.id, findType(t)->title });
        else if (output && p.type == Part::Type::Probe)
            h.examples.push_back({ p.comp.id, "The voltage at this probe" });
        else if (output && p.type == Part::Type::Label && std::none_of(h.examples.begin(), h.examples.end(), [&](const auto& e) { return e.text == p.comp.expr; }))
            h.examples.push_back({ p.comp.expr, "The net of this name" });
    }
    return h;
}

EditHelp settingHelp(const std::string& key) {
    EditHelp h;
    const SettingDef* d = settingDef(key);
    if (key == "hex") {
        h.title = "Colour";
        h.hint = "Six digits 0 to 9 and A to F: two for red, two for green, two for blue.";
        h.examples = { { "FFFFFF", "White" }, { "000000", "Black" }, { "FF6B6B", "Soft red" }, { "4CB4FF", "Sky blue" } };
    } else if (key == "savescheme") {
        h.title = "Save as a scheme";
        h.hint = "A name for these colours. The scheme then appears on the Schemes page.";
        h.examples = { { "My colours", "" } };
    } else if (d != nullptr) {
        h.title = d->label;
        h.hint = std::string(d->help) + ".";
        if (d->kind == SettingDef::Kind::Number) {
            const auto shown = [&](double v) { return *d->unit != 0 ? formatValue(v, d->unit) : formatValue(v); };
            h.hint += " From " + shown(d->lo) + " to " + shown(d->hi) + ".";
        } else if (key == "libraries") {
            h.own = true;
            h.examples = { { "C:\\SPICE\\Models", "One folder" }, { "C:\\SPICE;D:\\Parts", "Two folders" } };
        }
    }
    return h;
}

EditHelp scopeMathHelp(const std::vector<std::string>& traces) {
    EditHelp h;
    h.title = "A formula of the traces";
    h.hint = "Click a trace below to put it into the box. Use + - * / ( ) and functions such as abs, sqrt, min, max, log10; time is the seconds from the left of the screen.";
    h.own = h.above = true;
    const auto add = [&](const std::string& text, const char* meaning) { h.examples.push_back({ text, meaning }); };
    const std::string a = traces.empty() ? "P1" : traces[0], b = traces.size() > 1 ? traces[1] : "";
    if (!b.empty()) {
        add(a + " - " + b, "The voltage between two points");
        add(a + " * " + b, "Power, when one is a voltage and the other a current");
        add("(" + a + " + " + b + ") / 2", "The middle of the two");
    }
    add(a + " * 10", "Ten times as large");
    add("abs(" + a + ")", "Without its sign");
    if (b.empty()) add(a + " ^ 2 / 8", "The power in 8 ohms at this voltage");
    h.names = traces;
    return h;
}

EditHelp mathHelp(const Viewer& v, const std::vector<ScopeMath>& live) {
    EditHelp h;
    h.title = "Add a math trace";
    h.hint = "Type a formula of the signals below: click one to put it into the box. Use + - * / ( ) and functions such as abs, sqrt, log10, min, max.";
    h.own = h.above = true;
    std::vector<std::string> volts, amps;
    for (const std::string& n : v.names) {
        if (n.rfind("V(", 0) == 0) volts.push_back(n);
        else if (n.rfind("I(", 0) == 0) amps.push_back(n);
    }
    // The probes' voltages first, they were put there to be looked at.
    std::stable_partition(volts.begin(), volts.end(), [](const std::string& n) { return n.rfind("V(P", 0) == 0; });
    const auto add = [&](const std::string& text, const char* meaning) { h.examples.push_back({ text, meaning }); };
    const bool db = v.complex && (v.panes.empty() || v.panes[static_cast<size_t>(std::clamp(v.active, 0, static_cast<int>(v.panes.size()) - 1))].part == YPart::Db);
    std::vector<std::string> probes;   // what the live scope works out, when this run has its traces: the same formula
    for (const std::string& n : plainNames(volts))
        if (n[0] == 'P') probes.push_back(n);
    for (const ScopeMath& m : live) {
        const std::string text = m.op == ScopeMath::Op::FFT ? std::string() : mathText(m, probes);
        if (h.examples.size() < 3 && !text.empty() && formulaFits(text, v.names)) h.examples.push_back({ text, "The same as " + m.name + " on the live scope" });
    }
    if (volts.size() > 1) add(volts[0] + " - " + volts[1], db ? "The gain between two points, in dB" : "The voltage between two points");
    if (!volts.empty() && !amps.empty() && !v.complex) add(volts[0] + " * " + amps[0], "Power: a voltage times a current");
    if (!volts.empty()) {
        if (db) add(volts[0] + " + 3", "The same, 3 dB higher");
        else add(volts[0] + " * 10", "Ten times as large");
        if (!db) add("abs(" + volts[0] + ")", "Without its sign");
    }
    if (volts.size() > 1 && !db) add(volts[0] + " / " + volts[1], "One divided by the other: the gain");
    if (volts.empty() && !amps.empty()) add(amps[0] + " * 1000", "A current in milliamperes");
    for (const auto* list : { &volts, &amps })
        for (size_t k = 0; k < list->size() && k < 12; ++k) h.names.push_back((*list)[k]);
    return h;
}

}  // namespace ohm
