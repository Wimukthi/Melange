// src/app/code_editor.cpp - code_editor.h: opening the program editor on a part, checking and uploading its program,
// what it does by itself (tick), and where everything in its window is.
#include "app_internal.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace ohm {

namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

/// The part it is open on, on the sheet shown now; -1: another sheet is shown, or it is gone.
int partOf(const App& a) {
    const CodeEditor& e = a.ui.code;
    if (a.ed.path() != e.sheet) return -1;
    const std::vector<Part>& parts = a.ed.doc().parts;
    for (size_t k = 0; k < parts.size(); ++k)
        if (parts[k].type == Part::Type::Component && parts[k].comp.type == "X" && parts[k].comp.id == e.id) return static_cast<int>(k);
    return -1;
}

CodeButton button(const char* key, const char* label, const char* tip, bool on = false, bool enabled = true) { return { {}, key, label, tip, on, enabled }; }

}  // namespace

bool CodeDesk::open(App& a, int part) {
    const Part& q = a.ed.doc().parts[static_cast<size_t>(part)];
    const Subcircuit* def = q.type == Part::Type::Component ? microOf(a.ed.doc(), q.comp) : nullptr;
    if (def == nullptr) return false;
    CodeEditor& e = a.ui.code;
    ++e.opened;
    if (e.open && e.id == q.comp.id && e.sheet == a.ed.path()) return true;   // to the front as it is
    if (e.open) settle(a);
    std::shared_ptr<sim::CChip> chip;
    try {
        chip = std::make_shared<sim::CChip>(sim::readChip(microCode(*def)));
    } catch (const CircuitError& err) {
        a.note(LogEntry::Kind::Error, "Program", q.comp.subckt + ": " + err.what());
        return false;
    }
    const auto it = q.comp.params.find("clock"), given = def->params.find("clock");
    const double clock = it != q.comp.params.end() ? it->second : given != def->params.end() ? given->second : 0;
    if (clock > 0) chip->clock = clock;
    CodeEditor fresh;
    fresh.opened = e.opened;
    fresh.w = e.w, fresh.h = e.h, fresh.size = e.size, fresh.side = e.side, fresh.bottom = e.bottom;
    e = std::move(fresh);
    e.open = true;
    e.sheet = a.ed.path();
    e.id = q.comp.id;
    e.chipName = subcktTitle(*def);
    e.book = std::make_shared<CodeBook>(*chip);
    for (const CodeSample& s : codeSamples()) {
        const std::string text = fittedSample(s, *chip);
        if (text.empty() || sim::compileC(text, *chip).code == nullptr) continue;   // for another chip
        e.programs.push_back({ s.name, "", s.about + " A click puts it in place of your program; Undo brings yours back.", "take:" + s.name });
    }
    e.chip = std::move(chip);
    e.text.set(q.comp.expr);
    e.placed = e.text.text();
    check(a);
    return true;
}

void CodeDesk::say(CodeEditor& e, const std::string& text, bool wrong) {
    e.says = text, e.wrong = wrong, e.saidFor = 0, e.dirty = true;
}

void CodeDesk::check(App& a) {
    CodeEditor& e = a.ui.code;
    if (e.checked == e.text.revision() || e.chip == nullptr) return;
    e.checked = e.text.revision();
    const std::string text = e.text.text();
    e.problems.clear();
    e.ram = 0;
    if (text.find_first_not_of(" \n") != std::string::npos) {
        sim::CResult r = sim::compileC(text, *e.chip);
        e.problems = std::move(r.problems);
        if (r.code != nullptr) e.ram = static_cast<long>(r.code->data.size());
        std::stable_sort(e.problems.begin(), e.problems.end(), [](const sim::CProblem& x, const sim::CProblem& y) { return x.warning < y.warning; });
    }
    e.dirty = true;
}

/// The text into the drawing, whatever it is; the simulation follows.
static bool store(App& a) {
    CodeEditor& e = a.ui.code;
    if (a.ed.path() != e.sheet) FrameDesk::goTo(a, e.sheet);
    const int part = partOf(a);
    if (part < 0) return false;
    std::string error;
    if (!a.ed.setProgram(part, e.text.text(), error)) {
        CodeDesk::say(e, error, true);
        return false;
    }
    e.placed = e.text.text();
    FrameDesk::follow(a);
    return true;
}

bool CodeDesk::upload(App& a) {
    CodeEditor& e = a.ui.code;
    check(a);
    if (!e.problems.empty() && !e.problems[0].warning) {   // as with a real chip: what does not compile is not uploaded
        const sim::CProblem& p = e.problems[0];
        e.bottom = 0;
        e.text.go({ p.line - 1, p.column - 1 }, false);
        show(e);
        say(e, "Not uploaded: line " + std::to_string(p.line) + ", " + p.text, true);
        return false;
    }
    if (!store(a)) return false;
    a.command(Act::Restart);
    if (!a.eng.running()) a.command(Act::Run);
    say(e, "Uploaded: the " + e.chipName + " runs it from its start");
    return true;
}

void CodeDesk::settle(App& a) {
    CodeEditor& e = a.ui.code;
    if (e.open && e.changed()) store(a);
}

void CodeDesk::close(App& a) {
    CodeEditor& e = a.ui.code;
    if (!e.open) return;
    check(a);
    settle(a);
    if (!e.problems.empty() && !e.problems[0].warning)
        a.note(LogEntry::Kind::Error, "Program", e.id + ", line " + std::to_string(e.problems[0].line) + " of its program: " + e.problems[0].text);
    e.open = e.list = false;
    a.redraw();
}

bool CodeDesk::tick(App& a, double wall) {
    CodeEditor& e = a.ui.code;
    if (!e.open) return false;
    const int part = partOf(a);
    if (part >= 0) {
        const std::string& now = a.ed.doc().parts[static_cast<size_t>(part)].comp.expr;
        CodeText same;
        if (now != e.placed && (same.set(now), same.text() != e.placed)) {   // undone, or another circuit with such a part
            const bool own = e.changed();
            e.placed = same.text();
            if (!own) e.text.set(now), e.checked = -1;
        }
    } else if (a.ed.path() == e.sheet) {   // the part is gone
        e.open = false;
        return true;
    }
    e.quiet += wall, e.still += wall, e.seen += wall, e.saidFor += wall;
    const double was = e.blink;
    e.blink = std::fmod(e.blink + wall, 1.06);
    if ((was < 0.53) != (e.blink < 0.53)) e.dirty = true;
    if (e.still >= 0.45 && e.still - wall < 0.45) e.dirty = true;   // the tip beside the mouse
    if (e.saidFor > 6 && !e.says.empty()) e.says.clear(), e.dirty = true;
    if (e.quiet > 0.25) check(a);
    if (e.seen >= 0.15 && part >= 0) {
        e.seen = 0;
        const size_t length = e.status.log.size();
        const std::string error = e.status.error;
        const bool held = e.status.held;
        if (const std::string why = a.eng.error(); why != e.circuit) e.circuit = why, e.dirty = true;
        e.status = {};
        for (MicroStatus& m : a.eng.micros())
            if (m.id == e.id) e.status = std::move(m);
        const std::vector<std::string>& nodes = a.ed.doc().parts[static_cast<size_t>(part)].comp.nodes;
        std::vector<double> volts;
        for (const sim::CChip::Pin& p : e.chip->pins) {
            const auto it = std::find(nodes.begin(), nodes.end(), lower(p.name));
            volts.push_back(it == nodes.end() ? NAN : a.eng.pinVoltage(e.id, static_cast<int>(it - nodes.begin())));
        }
        if (e.status.log.size() != length || e.status.error != error || e.status.held != held || (e.side == 0 && volts != e.volts)) e.dirty = true;
        e.volts = std::move(volts);
    }
    return e.dirty;
}

void CodeDesk::resize(App& a, float w, float h) {
    CodeEditor& e = a.ui.code;
    e.w = w, e.h = h, e.dirty = true;
}

void CodeDesk::show(CodeEditor& e) {
    const CodeGeom g = codeGeom(e);
    const float line = static_cast<float>(e.text.caret.line), rows = static_cast<float>(g.rows);
    if (line < e.top) e.top = line;
    if (line > e.top + rows - 1) e.top = line - rows + 1;
    const float x = static_cast<float>(codeColumns(e.text.line(e.text.caret.line), e.text.caret.col)) * e.wide(), room = g.text.w() - 3 * e.wide();
    if (x < e.left) e.left = std::max(x - 4 * e.wide(), 0.0f);
    if (x > e.left + room) e.left = x - room;
    e.blink = 0;
    e.dirty = true;
}

// ---------------------------------------------------------------------------------------------- where everything is

CodeGeom codeGeom(const CodeEditor& e) {
    CodeGeom g;
    const float bar = 42, status = 26, tabs = 28, side = e.w > 700 ? 292.0f : 0.0f, below = std::clamp(e.h * 0.24f, 90.0f, 220.0f);
    g.bar = { 0, 0, e.w, bar };
    g.status = { 0, e.h - status, e.w, e.h };
    g.side = { e.w - side, bar, e.w, e.h - status };
    g.bottom = { 0, e.h - status - below, e.w - side, e.h - status };
    g.bottomList = { g.bottom.x0 + 8, g.bottom.y0 + tabs + 4, g.bottom.x1 - 8, g.bottom.y1 - 4 };
    const float digits = static_cast<float>(std::max<size_t>(std::to_string(e.text.count()).size(), 2));
    const float find = e.find != 0 ? 40.0f : 0.0f;
    if (e.find != 0) g.find = { 0, bar, e.w - side, bar + find };
    g.gutter = { 0, bar + find, 26 + digits * e.wide(), g.bottom.y0 };
    g.scroll = { e.w - side - 12, bar + find, e.w - side, g.bottom.y0 };
    g.text = { g.gutter.x1 + 6, bar + find + 4, g.scroll.x0, g.bottom.y0 };
    g.rows = std::max(1, static_cast<int>((g.text.h() - 2) / e.high()));
    const float about = side > 0 ? 104.0f : 0.0f;
    g.sideAbout = { g.side.x0, g.side.y1 - about, g.side.x1, g.side.y1 };
    g.sideList = { g.side.x0 + 6, g.side.y0 + tabs + 6, g.side.x1 - 6, g.sideAbout.y0 - 4 };
    g.sideRows = std::max(1, static_cast<int>(g.sideList.h() / 24));
    g.bottomRows = std::max(1, static_cast<int>(g.bottomList.h() / 19));

    const auto place = [&](CodeButton b, float& x, float y, float w, float h) {
        b.r = { x, y, x + w, y + h };
        x += w + 4;
        g.buttons.push_back(std::move(b));
    };
    float x = 8;
    place(button("upload", "Upload", "Puts the program into the chip, which starts it from the beginning (Ctrl+U or F5)", e.changed()), x, 7, 84, 28);
    x += 8;
    place(button("open", "Open\xE2\x80\xA6", "A sketch from a file, with the other tabs of its folder (Ctrl+O). Or drop an .ino file on this window"), x, 7, 58, 28);
    place(button("saveas", "Save\xE2\x80\xA6", "The program as a sketch of its own (Ctrl+Shift+S), for the Arduino IDE or another circuit"), x, 7, 58, 28);
    x += 8;
    place(button("undo", "Undo", "Takes the last change of the text back (Ctrl+Z)", false, e.text.canUndo()), x, 7, 56, 28);
    place(button("redo", "Redo", "Does it again (Ctrl+Y)", false, e.text.canRedo()), x, 7, 56, 28);
    x += 8;
    place(button("find", "Find", "Finds a text, and replaces it when you like (Ctrl+F, Ctrl+H)", e.find != 0), x, 7, 56, 28);
    place(button("comment", "// Comment", "Turns the selected lines into comments, or back: the chip skips them (Ctrl+/)"), x, 7, 92, 28);
    x += 8;
    place(button("smaller", "A-", "Smaller letters (Ctrl+wheel)", false, e.size > 9), x, 7, 34, 28);
    place(button("larger", "A+", "Larger letters (Ctrl+wheel)", false, e.size < 32), x, 7, 34, 28);
    if (side > 0) {
        const char* const names[] = { "Pins", "Functions", "Programs" };
        const char* const tips[] = { "The chip's pins: what each can do, how a program names it, and its voltage now", "What the program can call: a click puts it at the caret",
                                     "Programs to begin with, made to fit this chip" };
        float at = g.side.x0;
        for (int k = 0; k < 3; ++k) {
            CodeButton b = button(k == 0 ? "side0" : k == 1 ? "side1" : "side2", names[k], tips[k], e.side == k);
            b.r = { at, g.side.y0, at + side / 3, g.side.y0 + tabs };
            at += side / 3;
            g.buttons.push_back(std::move(b));
        }
    }
    long errors = 0;
    for (const sim::CProblem& p : e.problems) errors += !p.warning;
    float at = 0;
    CodeButton b = button("bottom0", "", "What is wrong in the program: a click goes there (F8 goes to the next)", e.bottom == 0);
    b.label = errors > 0 ? std::to_string(errors) + (errors == 1 ? " error" : " errors") : !e.problems.empty() ? std::to_string(e.problems.size()) + (e.problems.size() == 1 ? " hint" : " hints") : "No problems";
    place(b, at, g.bottom.y0, 110, tabs);
    at -= 4;
    place(button("bottom1", "Serial", "What the program sends with Serial.print() and printf()", e.bottom == 1), at, g.bottom.y0, 90, tabs);
    if (e.bottom == 1 && !e.status.log.empty()) {
        float right = g.bottom.x1 - 66;
        place(button("copylog", "Copy", "Copies all that was sent"), right, g.bottom.y0 + 3, 58, tabs - 6);
    }
    if (e.find != 0) {
        const float y = g.find.y0 + 6, w = std::clamp((g.find.w() - 330) / 2, 60.0f, 260.0f);
        float fx = 8;
        place(button("what", e.what.c_str(), "The text to find; Enter goes to the next, Shift+Enter to the one before", e.find == 1), fx, y, w, 28);
        place(button("prev", "Previous", "The one before (Shift+F3)", false, !e.what.empty()), fx, y, 68, 28);
        place(button("next", "Next", "The next one (F3)", false, !e.what.empty()), fx, y, 48, 28);
        place(button("with", e.with.c_str(), "What to put in its place; Enter replaces the one that is selected", e.find == 2), fx, y, w, 28);
        place(button("replace", "Replace", "Replaces this one and goes to the next", false, !e.what.empty()), fx, y, 62, 28);
        place(button("all", "All", "Replaces every one in the program", false, !e.what.empty()), fx, y, 34, 28);
        place(button("nofind", "x", "Closes this row (Esc)"), fx, y, 26, 28);
    }
    if (e.list && !e.found.empty()) {
        float cx = 0, cy = 0;
        CodePos start;
        (void)e.text.wordAt(e.text.caret, &start);
        codeXY(e, g, start, cx, cy);
        g.listRows = std::min<int>(static_cast<int>(e.found.size()), 9);
        const float h = static_cast<float>(g.listRows) * 22 + 34, w = std::min(430.0f, e.w - 16);
        const bool under = cy + e.high() + h < e.h - status;
        const float lx = std::clamp(cx - 24, 4.0f, std::max(4.0f, e.w - w - 4)), ly = under ? cy + e.high() + 2 : cy - h - 2;
        g.list = { lx, ly, lx + w, ly + h };
    }
    return g;
}

void codeXY(const CodeEditor& e, const CodeGeom& g, CodePos p, float& x, float& y) {
    x = g.text.x0 - e.left + static_cast<float>(codeColumns(e.text.line(p.line), p.col)) * e.wide();
    y = g.text.y0 + (static_cast<float>(p.line) - e.top) * e.high();
}

CodePos codeAt(const CodeEditor& e, const CodeGeom& g, float x, float y) {
    CodePos p;
    p.line = std::clamp(static_cast<int>(std::floor((y - g.text.y0) / e.high() + e.top)), 0, e.text.count() - 1);
    p.col = codeByte(e.text.line(p.line), std::max(0, static_cast<int>(std::lround((x - g.text.x0 + e.left) / e.wide()))));
    return p;
}

std::vector<std::string> codeSerialLines(const CodeEditor& e) {
    std::vector<std::string> out(1);
    for (const char c : e.status.log) {
        if (c == '\n') out.emplace_back();
        else if (static_cast<unsigned char>(c) >= ' ') out.back() += c;
        else if (c == '\t') out.back() += "  ";
        if (out.back().size() >= 400) out.emplace_back();
    }
    if (out.back().empty()) out.pop_back();
    if (!e.status.error.empty()) out.push_back("The program stopped: " + e.status.error);
    return out;
}

}  // namespace ohm
