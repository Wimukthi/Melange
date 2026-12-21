// src/app/app_menu.cpp - context menus: a right click (released where it was pressed) on the sheet in Select mode, on
// a pane of the waveform viewer or on a signal row, or the menu key, opens the menu of what is there.  The menu is
// part of the picture (UiState::menu), so it looks like the rest of the window and the tests use it like a person.
#include "app_internal.h"
#include "render_internal.h"
#include "viewer.h"
#include "../core/sch_analysis.h"

#include <algorithm>

namespace ohm {

namespace {

MenuItem item(const std::string& label, const std::string& cmd, const std::string& shortcut = "", bool enabled = true,
              bool checked = false) {
    MenuItem it;
    it.label = label;
    it.cmd = cmd;
    it.shortcut = shortcut;
    it.enabled = enabled;
    it.checked = checked;
    return it;
}

MenuItem separator() { return MenuItem{}; }

/// The first value a person types for a part: the first field after its name that is not a choice.
std::string mainField(const Editor& ed, int part) {
    const std::vector<Field> fs = ed.fields(part);
    for (const Field& f : fs)
        if (f.key != "id" && !f.choice) return f.key;
    return fs.empty() ? std::string() : fs.front().key;
}

}  // namespace

void App::openMenu(float x, float y) {
    ui.menu = ContextMenu{};
    ui.menu.x = x;
    ui.menu.y = y;
    const UiLayout l = layoutUi(ui, ed, eng);
    for (const Button& b : l.buttons) {
        if (!b.r.has(x, y)) continue;
        if (b.act == Act::Channel || b.act == Act::ChannelShow) {
            channelMenu(b.key, x, y);
            return;
        }
        if (b.act == Act::TabResults || b.act == Act::TabMessages)
            return tabMenu(b.act == Act::TabResults ? Tab::Results : Tab::Messages, x, y);
        if (b.act != Act::ToggleTrace) return;   // other buttons have no menu
        syncView();
        Viewer& v = ui.view;
        if (!viewerShown(v)) return;
        const int act = std::clamp(v.active, 0, static_cast<int>(v.panes.size()) - 1);
        const std::vector<std::string>& sigs = v.panes[static_cast<size_t>(act)].signals;
        const bool shown = std::find(sigs.begin(), sigs.end(), b.key) != sigs.end();
        const std::string where = v.panes.size() > 1 ? " pane " + std::to_string(act + 1) : " plot";
        ui.menu.items = { item(shown ? "Remove from the" + where : "Show in the" + where, "trace:" + b.key),
                          item("Show in a new pane", "newpane:" + b.key, "", v.panes.size() < 6) };
        ui.menu.open = true;
        break;
    }
    if (!ui.menu.open && ui.tab == Tab::Results && l.plot.has(x, y)) {
        syncView();
        if (viewerShown(ui.view)) {
            const int pane = paneAt(viewerGeom(ui.view, l.plot), x, y);
            if (pane >= 0) plotMenu(x, y, pane);
        }
    }
    if (!ui.menu.open && l.canvas.has(x, y) && ui.mode == Mode::Select) sheetMenu(x, y);
    ui.menu.hot = -1;
    dirtyPicture_ = true;
}

std::vector<MenuItem> sheetMenuItems(const Editor& ed, Vec at, bool canPlot) {
    std::vector<MenuItem> m;
    const Hit h = ed.hit(at);
    const std::vector<int>& parts = ed.selectedParts();
    const std::vector<int>& wires = ed.selectedWires();
    const bool onPart = h.type == Hit::Type::Part || h.type == Hit::Type::Pin;
    const bool onSel = (onPart && std::find(parts.begin(), parts.end(), h.index) != parts.end()) ||
                       (h.type == Hit::Type::Wire && std::find(wires.begin(), wires.end(), h.index) != wires.end());
    if (onSel) {
        if (parts.size() == 1 && wires.empty()) {
            const Part& p = ed.doc().parts[static_cast<size_t>(parts[0])];
            if (p.type == Part::Type::Component && p.comp.type == "Switch") m.push_back(item("Toggle switch", "toggle"));
            const std::string main = mainField(ed, parts[0]);
            if (p.type == Part::Type::Component && (p.comp.type == "V" || p.comp.type == "I")) m.push_back(item("Edit waveform\xE2\x80\xA6", "source"));
            if (isBlock(p)) m.push_back(item("Open the sheet", "opensheet", "Enter"));
            if (main == "sheet") m.push_back(item("Rename the sheet", "edit"));
            else if (main == "model") m.push_back(item("Choose a model\xE2\x80\xA6", "model"));
            else if (!main.empty() && p.type != Part::Type::Ground)
                m.push_back(item(p.type == Part::Type::Note ? "Edit text" : p.type == Part::Type::Label ? "Rename net" : "Edit value", "edit"));
        }
        bool turns = !wires.empty();
        for (const int i : parts) turns = turns || ed.doc().parts[static_cast<size_t>(i)].type != Part::Type::Note;
        m.push_back(item("Rotate", "rotate", "Ctrl+R", turns));
        m.push_back(item("Mirror", "mirror", "Ctrl+M", turns));
        if (parts.size() > 1) m.push_back(item("Make a sheet of these", "makesheet"));
        m.push_back(separator());
        m.push_back(item("Copy", "copy", "Ctrl+C"));
        m.push_back(item("Duplicate", "duplicate", "Ctrl+D"));
        m.push_back(item("Delete", "delete", "Del"));
        m.push_back(separator());
        if (h.type == Hit::Type::Wire || h.type == Hit::Type::Pin) m.push_back(item("Net label here", "label"));
        if (parts.size() == 1 && wires.empty()) {
            const Part& p = ed.doc().parts[static_cast<size_t>(parts[0])];
            if (p.type == Part::Type::Component && !isBlock(p) && p.comp.type != "X") m.push_back(item("Probe its current on the scope", "probecurrent"));
        }
        if (parts.size() == 1 && wires.empty()) {
            const Part& p = ed.doc().parts[static_cast<size_t>(parts[0])];
            if (p.type == Part::Type::Component && !isBlock(p) && !stepParams(p.comp).empty()) m.push_back(item("Step its value in an analysis", "steppart"));
        }
        if (canPlot) m.push_back(item(h.type == Hit::Type::Part ? "Plot its current" : "Plot this voltage", "plot"));
        if (m.back().label.empty()) m.pop_back();
    } else {
        m = { item("Paste", "paste", "Ctrl+V", ed.canPaste()), item("Select all", "selectall", "Ctrl+A", !ed.doc().parts.empty() || !ed.doc().wires.empty()),
              separator(), item("Undo", "undo", "Ctrl+Z", ed.canUndo()), item("Redo", "redo", "Ctrl+Y", ed.canRedo()), separator(),
              item("Find a part\xE2\x80\xA6", "find", "Ctrl+F"), item("Draw wire", "wire", "W"), item("Ground", "ground", "G"), item("Net label", "netlabel", "A"), item("Text note", "note", "Q"),
              separator(), item("New sheet", "newsheet"), item("Port", "port", "Z"), item("Bus", "bus", "Y"), item("Leave the sheet", "leave", "Backspace", !ed.prefix().empty()),
              separator(), item("Fit to window", "fit", "F"), item("Renumber parts", "renumber") };
    }
    return m;
}

void App::sheetMenu(float x, float y) {
    ui.menu.at = ui.toGrid(x, y);
    syncView();
    const bool canPlot = ui.tab == Tab::Results && viewerShown(ui.view) && shownRun(ui, runs) != nullptr;
    ui.menu.items = sheetMenuItems(ed, ui.menu.at, canPlot);
    if (ed.selectedParts().size() == 1) {   // a burnt part: Replace first
        const Engine::Hold hold(eng);
        const PartStress* st = eng.stressOf(ed.doc().parts[static_cast<size_t>(ed.selectedParts()[0])].comp.id);
        if (st != nullptr && st->burnt && !ui.menu.items.empty()) ui.menu.items.insert(ui.menu.items.begin(), item("Replace the burnt part", "replace"));
    }
    ui.menu.open = !ui.menu.items.empty();
}

void App::plotMenu(float x, float, int pane) {
    ContextMenu& m = ui.menu;
    Viewer& v = ui.view;
    const SimRun* run = shownRun(ui, runs);
    if (run == nullptr) return;
    v.active = pane;
    m.pane = pane;
    const ViewerGeom g = viewerGeom(v, layoutUi(ui, ed, eng).plot);
    const Rc& r = g.panes[static_cast<size_t>(pane)];
    m.atX = xAxis(v, run->data, r).value(std::clamp(x, r.x0, r.x1));
    const Pane& p = v.panes[static_cast<size_t>(pane)];
    m.items = { item("Fit", "fit", "Double-click"), separator(), item("Cursors", "cursors", "", true, v.cursors) };
    if (v.cursors) {
        m.items.push_back(item("Cursor A here", "cursorA"));
        m.items.push_back(item("Cursor B here", "cursorB"));
    }
    m.items.push_back(separator());
    m.items.push_back(item("Logarithmic x", "logx", "", true, v.logX));
    m.items.push_back(item("Logarithmic y", "logy", "", p.part != YPart::Phase, p.logY));
    if (v.complex) m.items.push_back(item(std::string("Show the next part (now ") + partName(p.part) + ")", "part"));
    m.items.push_back(separator());
    m.items.push_back(item("Add pane", "addpane", "", v.panes.size() < 6));
    m.items.push_back(item("Remove this pane", "removepane", "", v.panes.size() > 1));
    if (!p.signals.empty()) m.items.push_back(separator());
    for (const std::string& s : p.signals) m.items.push_back(item("Remove " + s, "trace:" + s));
    m.items.push_back(separator());
    m.items.push_back(item("Probe the schematic", "probe", "", true, v.probing));
    m.items.push_back(item("Add a math trace\xE2\x80\xA6", "math"));
    m.items.push_back(item("Export CSV\xE2\x80\xA6", "csv"));
    m.items.push_back(item("Export as a picture\xE2\x80\xA6", "picture"));
    m.items.push_back(item("Print\xE2\x80\xA6", "print"));
    m.open = true;
}

bool App::menuDown(MouseButton b, float x, float y) {
    const MenuGeom g = menuGeom(ui);
    dirtyPicture_ = true;
    if (g.box.has(x, y)) {
        menuPress_ = true;
        return true;
    }
    ui.menu.open = false;   // a press anywhere else closes it; a left press does nothing more, a right one opens another
    return b == MouseButton::Left;
}

void App::runMenu(int index) {
    if (index < 0 || index >= static_cast<int>(ui.menu.items.size())) return;
    const ContextMenu m = ui.menu;
    ui.menu.open = false;
    dirtyPicture_ = true;
    const MenuItem& it = m.items[static_cast<size_t>(index)];
    if (!it.enabled || it.label.empty()) return;
    const std::string& c = it.cmd;
    const Mods ctrl{true, false, false};
    if (m.pane >= 0 && m.pane < static_cast<int>(ui.view.panes.size())) ui.view.active = m.pane;
    // The sheet.
    if (c == "edit" || c == "toggle") {
        if (ed.selectedParts().size() != 1) return;
        const int part = ed.selectedParts()[0];
        if (c == "toggle") {
            ed.toggleSwitch(part);
            sync();
        } else {
            startEdit(part, mainField(ed, part));
        }
    } else if (c == "model") {
        if (ed.selectedParts().size() == 1) openFinder(ed.selectedParts()[0]);
    } else if (c == "source") {
        openSource();
    } else if (c == "opensheet") {
        key(kEnter, {}, false);
    } else if (c == "leave") {
        key(kBackspace, {}, false);
    } else if (c == "makesheet" || c == "newsheet" || c == "port" || c == "bus") {
        command(c == "makesheet" ? Act::MakeSheet : c == "newsheet" ? Act::PlaceSheet : c == "port" ? Act::PlacePort : Act::WireBus);
    } else if (c == "find") {
        openFinder(-1);
    } else if (c == "probecurrent" && ed.selectedParts().size() == 1) {   // a probe beside the part, measuring its current
        const Part& q = ed.doc().parts[static_cast<size_t>(ed.selectedParts()[0])];
        const std::string of = q.comp.id;
        ed.place(Part::Type::Probe, "", {q.pos.x + 2, q.pos.y - 3}, 0, of);
        sync();
        ui.message = "The new probe shows the current of " + of + " on the scope";
        ui.messageIsError = false;
    } else if (c.rfind("do:", 0) == 0) {
        infoPress(c);
    } else if (c == "steppart" && ed.selectedParts().size() == 1) {
        stepPart(ed.prefix() + ed.doc().parts[static_cast<size_t>(ed.selectedParts()[0])].comp.id);
    } else if (c == "replace" && ed.selectedParts().size() == 1) {
        replaceBurnt(*this, ed.doc().parts[static_cast<size_t>(ed.selectedParts()[0])].comp.id);
    } else if (c == "rotate") {
        key('R', ctrl, false);
    } else if (c == "mirror") {
        key('M', ctrl, false);
    } else if (c == "copy") {
        key('C', ctrl, false);
    } else if (c == "duplicate") {
        key('D', ctrl, false);
    } else if (c == "delete") {
        key(kDelete, {}, false);
    } else if (c == "label") {
        ed.clearSelection();
        ed.place(Part::Type::Label, "", snapPt(m.at), 0);
        sync();
    } else if (c == "plot") {
        plotAt(m.at);
    } else if (c == "paste") {
        // At the place clicked, as Ctrl+V does at the mouse.
        const float mx = ui.mouseX, my = ui.mouseY;
        ui.mouseX = ui.sx(m.at.x);
        ui.mouseY = ui.sy(m.at.y);
        key('V', ctrl, false);
        ui.mouseX = mx;
        ui.mouseY = my;
    } else if (c == "selectall") {
        key('A', ctrl, false);
    } else if (c == "undo" || c == "redo") {
        key(c == "undo" ? 'Z' : 'Y', ctrl, false);
    } else if (c == "wire") {
        command(Act::Wire);
    } else if (c == "ground" || c == "netlabel" || c == "note") {
        command(c == "ground" ? Act::PlaceGround : c == "netlabel" ? Act::PlaceLabel : Act::PlaceNote);
    } else if (c == "renumber") {
        command(Act::Renumber);
    } else if (c == "fit" && m.pane < 0) {
        command(Act::Fit);
    } else if (c == "picture") {
        exportPicture(true);
    } else if (c == "print") {
        printPicture(true);
    // The viewer.
    } else if (c.rfind("meas:", 0) == 0) {
        measureCommand(*this, c);
    } else if (c.rfind("an:", 0) == 0) {   // the Analyze menu
        const std::string w = c.substr(3);
        if (w == "step") {
            stepPart("");
        } else if (w == "spectrum") {
            runSpectrum();
        } else if (w == "fft") {
            Button b;
            b.act = Act::Math;
            b.key = "fft";
            press(b, m.x, m.y);
        } else if (w == "again") {
            analysisCommand(Act::RunAnalysis);
        } else {
            simulate(static_cast<Analysis::Type>(std::atoi(w.c_str())));
        }
    } else if (c.rfind("tool:", 0) == 0 || c.rfind("vtool:", 0) == 0) {   // a tool from a More menu: as its button
        const bool viewer = c[0] == 'v';
        const std::vector<Button> tools = viewer ? viewerTools(ui) : scopeTools(ui, ed);
        const size_t k = static_cast<size_t>(std::atoi(c.c_str() + (viewer ? 6 : 5)));
        if (k < tools.size()) {
            Button b = tools[k];
            b.r = {m.x, m.y - 20, m.x + 60, m.y - 2};
            press(b, m.x, m.y);
        }
    } else if (c.rfind("tab:", 0) == 0 && c.size() > 4) {   // "tab:out|2", "tab:back|2"
        moveTab(static_cast<Tab>(c.back() - '0'), c.rfind("tab:out", 0) == 0);
    } else if (c.rfind("ref:", 0) == 0) {
        refCommand(c);
    } else if (c.rfind("glow:", 0) == 0) {
        glowCommand(c);
    } else if (c.rfind("xy:", 0) == 0) {
        xyCommand(c);
    } else if (c.rfind("math:", 0) == 0) {
        mathCommand(c);
    } else if (c.rfind("cur:", 0) == 0) {
        cursorCommand(c);
    } else if (c.rfind("trig:", 0) == 0) {
        triggerCommand(c);
    } else if (c.rfind("ch:", 0) == 0) {
        channelCommand(c);
    } else if (c.rfind("trace:", 0) == 0) {
        viewCommand(Act::ToggleTrace, c.substr(6));
    } else if (c.rfind("newpane:", 0) == 0) {
        viewCommand(Act::AddPane, "");
        viewCommand(Act::ToggleTrace, c.substr(8));
    } else {
        if (c == "cursorA" || c == "cursorB") {
            (c == "cursorA" ? ui.view.cursorA : ui.view.cursorB) = m.atX;
        } else {
            static const std::pair<const char*, Act> acts[] = { { "fit", Act::ViewFit }, { "cursors", Act::ViewCursors }, { "logx", Act::ViewLogX },
                                                               { "logy", Act::ViewLogY }, { "part", Act::ViewPart }, { "addpane", Act::AddPane },
                                                               { "removepane", Act::RemovePane }, { "probe", Act::ViewProbe }, { "math", Act::AddMath },
                                                               { "csv", Act::ExportCsv } };
            for (const auto& [name, act] : acts)
                if (c == name) viewCommand(act, "");
        }
    }
}

Cursor App::cursor() const {
    switch (drag_) {
        case DragKind::Pan: return Cursor::Hand;
        case DragKind::Move: return Cursor::Move;
        case DragKind::Box: return Cursor::Cross;
        case DragKind::Splitter: return ui.splitDrag == Dock::Left || ui.splitDrag == Dock::Right || ui.splitDrag == Dock::Beside ? Cursor::SizeWE : Cursor::SizeNS;
        case DragKind::Grip: return Cursor::Move;
        case DragKind::Maybe:
        case DragKind::ViewMaybe: return Cursor::Arrow;
        case DragKind::ViewPan: return Cursor::Hand;
        case DragKind::Probe: return Cursor::Cross;
        case DragKind::ViewBox: return Cursor::Cross;
        case DragKind::ViewCursor: return Cursor::SizeWE;
        case DragKind::ScopeCursor: return ui.cursors.drag <= 2 ? Cursor::SizeWE : Cursor::SizeNS;
        case DragKind::None: break;
    }
    if (ui.mouseX < 0 || ui.mouseY < 0) return Cursor::Arrow;
    if (dialogOpen() || (ui.menu.open && menuGeom(ui).box.has(ui.mouseX, ui.mouseY))) return Cursor::Arrow;
    const UiLayout l = layoutUi(ui, ed, eng);
    for (const Button& b : l.buttons) {   // the first button under the mouse: a splitter, a panel's header to drag, or another
        if (!b.r.has(ui.mouseX, ui.mouseY)) continue;
        if (b.act == Act::Splitter) return b.r.w() > b.r.h() ? Cursor::SizeNS : Cursor::SizeWE;
        if (b.act == Act::PanelGrip) return Cursor::Move;
        break;
    }
    if (const int k = cursorAt(ui.mouseX, ui.mouseY)) return k <= 2 ? Cursor::SizeWE : Cursor::SizeNS;
    if (l.toolbar.has(ui.mouseX, ui.mouseY) || l.palette.has(ui.mouseX, ui.mouseY) ||
        l.props.has(ui.mouseX, ui.mouseY) || l.scope.has(ui.mouseX, ui.mouseY) ||
        l.status.has(ui.mouseX, ui.mouseY))
        return Cursor::Arrow;
    return ui.mode == Mode::Select && !(ui.view.probing && tabShown(ui, Tab::Results)) ? Cursor::Arrow : Cursor::Cross;
}

}  // namespace ohm
