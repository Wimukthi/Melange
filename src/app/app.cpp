// src/app/app.cpp - the controller's core: construction, sync, tick, commands, buttons, files.
#include "app_internal.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <sstream>
#include <utility>

namespace ohm {

double messageAge = 0;

namespace {

/// The engine's error in the status bar, in red; gone when the circuit no longer has one.
/// Returns true when the message changed.
bool reportEngineError(App& a) {
    if (!a.eng.error().empty() && !a.ed.doc().parts.empty()) {  // an empty sheet is not an error
        if (a.ui.message != a.eng.error() || !a.ui.messageIsError) {
            a.ui.message = a.eng.error();
            a.ui.messageIsError = true;
            messageAge = 0;
            return true;
        }
        return false;
    }
    if (a.ui.messageIsError) {
        a.ui.message.clear();
        a.ui.messageIsError = false;
        return true;
    }
    return false;
}

/// The name to suggest for a save dialog.
std::string suggestName(const std::string& name) {
    if (name.empty()) return "circuit.ohm";
    if (name.size() > 4 && name.compare(name.size() - 4, 4, ".ohm") == 0) return name;
    return name + ".ohm";
}

/// True when the two components agree in everything the simulation uses (not the id, not the nodes).
bool sameComponent(const Component& a, const Component& b) {
    return a.type == b.type && a.params == b.params && a.refs == b.refs && a.expr == b.expr;
}

/// Read a whole file in binary.  False when it cannot be opened or read.
bool readFile(const std::string& path, std::string& out) {
    std::ifstream in(fromUtf8(path), std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    if (in.bad()) return false;
    out = ss.str();
    return true;
}

/// Write the document with the chosen time base: a temporary file beside the target, the stream
/// checked, then a rename over the target.  The temporary file goes away when the save failed.
/// True when it worked; the error message is set otherwise.
bool writeCircuit(App& a, const std::string& target) {
    namespace fs = std::filesystem;
    Schematic s = a.ed.doc();
    s.secondsPerDiv = a.eng.secondsPerDiv();  // the document keeps the chosen time base
    const std::string text = saveSchematic(s);
    const std::string tmpPath = target + ".tmp";
    const fs::path tmp = fromUtf8(tmpPath);
    bool ok = false;
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (out) {
            out.write(text.data(), static_cast<std::streamsize>(text.size()));
            out.close();
            ok = out.good();
        }
    }
    if (ok) {
        std::error_code ec;
        fs::rename(tmp, fromUtf8(target), ec);
        ok = !ec;
    }
    if (!ok) {
        std::error_code ec;
        fs::remove(tmp, ec);
        a.ui.message = "Cannot save " + target;
        a.ui.messageIsError = true;
        messageAge = 0;
        return false;
    }
    a.ed.markSaved();
    return true;
}

}  // namespace

double stepTimeBase(double v, int steps) {
    // The 1-2-5 ladder from 100 ns to 1 s per division; a value off the ladder snaps to its
    // nearest step first.
    static const double kLadder[] = {1e-7, 2e-7, 5e-7, 1e-6, 2e-6, 5e-6, 1e-5, 2e-5, 5e-5, 1e-4,
                                     2e-4, 5e-4, 1e-3, 2e-3, 5e-3, 1e-2, 2e-2, 5e-2, 1e-1, 2e-1,
                                     5e-1, 1e0};
    constexpr int kN = static_cast<int>(sizeof(kLadder) / sizeof(kLadder[0]));
    int idx = 0;
    if (v > 0) {
        double best = 1e300;
        for (int i = 0; i < kN; ++i) {
            const double d = std::abs(std::log(v / kLadder[static_cast<size_t>(i)]));
            if (d < best) {
                best = d;
                idx = i;
            }
        }
    }
    return kLadder[static_cast<size_t>(std::clamp(idx + steps, 0, kN - 1))];
}

std::string baseNameOf(const std::string& path) {
    const std::u8string name = fromUtf8(path).filename().u8string();
    return std::string(name.begin(), name.end());
}

App::App(Host& host) : host_(host) {
    for (const Example& e : examples())
        if (e.key == "ce-amp") {
            setDocument(e.schematic, "", e.name);
            return;
        }
    setDocument(Schematic{}, "", "");
}

void App::resize(float w, float h) {
    if (!(w > 0) || !(h > 0)) return;  // a minimised window keeps its last size
    const Rc oldCanvas = sized_ ? layoutUi(ui, ed, eng).canvas : Rc{};
    ui.w = w;
    ui.h = h;
    if (!sized_) {
        sized_ = true;
        fitView(ui, ed, eng);
    } else {
        // The middle of the canvas keeps the grid point it had.
        const Rc c = layoutUi(ui, ed, eng).canvas;
        const Vec mid{(static_cast<double>(oldCanvas.x0 + oldCanvas.x1) / 2 - ui.originX) / ui.zoom,
                      (static_cast<double>(oldCanvas.y0 + oldCanvas.y1) / 2 - ui.originY) / ui.zoom};
        ui.originX = static_cast<float>(static_cast<double>(c.x0 + c.x1) / 2 - mid.x * ui.zoom);
        ui.originY = static_cast<float>(static_cast<double>(c.y0 + c.y1) / 2 - mid.y * ui.zoom);
    }
    dirtyPicture_ = true;
}

/// From t = 0, with the chosen time base, running unless the user stopped it.
void App::restartEngine() {
    const double spd = eng.secondsPerDiv();
    eng.restart(ed.doc());
    eng.setSecondsPerDiv(spd);
    eng.setRunning(wantRun_);
}

void App::sync() {
    const int sr = ed.structureRevision();
    const int vr = ed.valueRevision();
    if (sr != seenStructure_ || (!eng.error().empty() && vr != seenValue_)) {
        // A new structure, or a circuit that had an error: restart and run; the time base stays.
        seenStructure_ = sr;
        seenValue_ = vr;
        restartEngine();
    } else if (vr != seenValue_) {
        // Only values changed: update() the components that differ from the last known ones; the time carries on.
        seenValue_ = vr;
        for (const Part& part : ed.doc().parts) {
            if (part.type != Part::Type::Component) continue;
            const auto it = known_.find(part.comp.id);
            if (it == known_.end() || !sameComponent(part.comp, it->second)) eng.update(part.comp);
        }
    }
    known_.clear();
    for (const Part& part : ed.doc().parts)
        if (part.type == Part::Type::Component) known_[part.comp.id] = part.comp;
    if (reportEngineError(*this)) dirtyPicture_ = true;
    if (ui.tab == Tab::Bode) startBode();
    dirtyPicture_ = true;
}

void App::startBode() {
    bode.computing = true;
    Host* host = &host_;
    bodeJob_.start(jobs_, [doc = ed.doc()](const RunControl& rc) { return computeBode(doc, rc); }, [host] { host->wake(); });
}

bool App::takeJobs() {
    const auto j = bodeJob_.take();
    if (!j || j->cancelled()) return false;   // only the newest job is in the slot; a cancelled one was replaced
    if (j->ok()) {
        bode = std::move(j->result());
    } else {
        bode = {};
        bode.error = j->error();
    }
    return true;
}

void App::waitForJobs() {
    bodeJob_.wait();
    for (const RunJob& r : runJobs_) r.job.wait();
    if (takeJobs() | takeRuns()) dirtyPicture_ = true;
    syncView();
}

bool App::tick(double wall) {
    wall = std::clamp(wall, 0.0, 0.1);
    if (takeJobs() | takeRuns()) dirtyPicture_ = true;
    syncView();
    bool redraw = dirtyPicture_;
    dirtyPicture_ = false;
    if (wall > 0) {
        eng.advance(wall);
        if (eng.running() && eng.error().empty()) {
            ui.animation += wall;
            redraw = true;
        }
        // An error that appeared during the run shows in the status bar at once.
        if (!eng.error().empty() && !ed.doc().parts.empty() && (ui.message != eng.error() || !ui.messageIsError)) {
            ui.message = eng.error();
            ui.messageIsError = true;
            messageAge = 0;
            redraw = true;
        }
    }
    // A message disappears after four seconds, an error about something the user typed or opened after eight;
    // an error of the circuit stays until it is solved.
    if (!ui.message.empty() && (!ui.messageIsError || ui.message != eng.error())) {
        messageAge += wall;
        if (messageAge >= (ui.messageIsError ? 8.0 : 4.0)) {
            ui.message.clear();
            ui.messageIsError = false;
            redraw = true;
        }
    }
    return redraw;
}

void App::say(const std::string& text, bool error) {
    ui.message = text;
    ui.messageIsError = error;
    messageAge = 0;
    dirtyPicture_ = true;
}

bool App::askFirst() {
    if (!ed.dirty()) return true;
    const Host::Answer answer = host_.askUnsaved(name_.empty() ? "Untitled" : name_);
    if (answer == Host::Answer::Save) return save();
    return answer == Host::Answer::Discard;
}

void App::setDocument(Schematic s, const std::string& path, const std::string& name) {
    ed.load(std::move(s));
    path_ = path;
    name_ = name;
    seenStructure_ = -1;
    seenValue_ = -1;  // the next sync() restarts the engine
    drag_ = DragKind::None;
    wantRun_ = true;
    ui.scopePaused = false;
    ui.frozen.clear();
    ui.boxing = false;
    ui.mode = Mode::Select;
    ui.wireStarted = false;
    ui.wireHorizontalFirst = true;
    if (ui.editPart >= 0) {
        ui.editPart = -1;
        ui.editKey.clear();
        host_.hideEdit();
    }
    ui.message.clear();
    ui.messageIsError = false;
    messageAge = 0;
    cancelAnalyses();   // the runs belong to the old document
    runs.clear();
    runJobs_.clear();
    ui.analysesRunning = false;
    ui.analysis = ed.doc().analyses.empty() ? -1 : 0;
    syncView();
    fitView(ui, ed, eng);  // every new document, also an example, fits the view
    sync();
    // A new document brings its own time base; the old engine's must not survive into it.
    eng.setSecondsPerDiv(ed.doc().secondsPerDiv);
    dirtyPicture_ = true;
}

void App::newFile() {
    if (!askFirst()) return;
    setDocument(Schematic{}, "", "");
}

void App::openFile() {
    if (!askFirst()) return;
    const std::string path = host_.askOpen();
    if (!path.empty()) load(path);
}

void App::openExample(const std::string& key) {
    for (const Example& e : examples())
        if (e.key == key) {
            if (!askFirst()) return;
            setDocument(e.schematic, "", e.name);
            return;
        }
    say("There is no example named " + key, true);
}

bool App::load(const std::string& path) {
    std::string text;
    if (!readFile(path, text)) {
        say("Cannot read " + path, true);
        return false;
    }
    Schematic s;
    try {
        s = loadSchematic(text);
    } catch (const CircuitError& e) {
        say(e.what(), true);
        return false;
    }
    setDocument(s, path, baseNameOf(path));
    return true;
}

bool App::save() {
    std::string target = path_;
    if (target.empty()) {
        target = host_.askSaveAs(suggestName(name_));
        if (target.empty()) return false;  // cancelled
    }
    const std::string oldPath = path_;
    const std::string oldName = name_;
    path_ = target;
    name_ = baseNameOf(target);
    if (!writeCircuit(*this, target)) {
        path_ = oldPath;
        name_ = oldName;
        dirtyPicture_ = true;
        return false;
    }
    dirtyPicture_ = true;
    return true;
}

bool App::saveAs() {
    const std::string target = host_.askSaveAs(suggestName(name_));
    if (target.empty()) return false;
    const std::string oldPath = path_;
    const std::string oldName = name_;
    path_ = target;
    name_ = baseNameOf(target);
    if (!save()) {  // save() writes to path_ and keeps it; on failure both are restored
        path_ = oldPath;
        name_ = oldName;
        return false;
    }
    return true;
}

bool App::mayClose() { return askFirst(); }

std::string App::title() const {
    std::string t;
    if (ed.dirty()) t += "\xE2\x97\x8F ";  // an open circle: the document changed
    t += name_.empty() ? "Untitled" : name_;
    return t + " - Melange";
}

void App::press(const Button& b, float, float) {
    switch (b.act) {
        case Act::Field:
            pressField(b.key);
            break;
        case Act::PickAnalysis:
            ui.analysis = std::atoi(b.key.c_str());
            ed.clearSelection();   // the properties show the analysis
            syncView();
            dirtyPicture_ = true;
            break;
        case Act::ToggleTrace:
            viewCommand(b.act, b.key);
            break;
        case Act::PlaceKind:
            enterPlace(*this, Part::Type::Component, b.kind);
            dirtyPicture_ = true;
            break;
        case Act::PlaceGround:
            enterPlace(*this, Part::Type::Ground, b.kind);
            dirtyPicture_ = true;
            break;
        case Act::PlaceProbe:
            enterPlace(*this, Part::Type::Probe, b.kind);
            dirtyPicture_ = true;
            break;
        case Act::PlaceLabel:
        case Act::PlaceNote:
            command(b.act);
            break;
        case Act::Splitter:
            break;  // the drag does the work
        default:
            command(b.act);
            break;
    }
}

void App::command(Act a) {
    switch (a) {
        case Act::Run:
            wantRun_ = !eng.running();
            if (wantRun_ && !eng.error().empty()) restartEngine();
            eng.setRunning(wantRun_);
            dirtyPicture_ = true;
            break;
        case Act::Restart:
            wantRun_ = true;
            restartEngine();
            seenStructure_ = ed.structureRevision();
            seenValue_ = ed.valueRevision();
            sync();
            break;
        case Act::New:
            newFile();
            break;
        case Act::Open:
            openFile();
            break;
        case Act::Save:
            save();
            break;
        case Act::Undo:
            if (ed.canUndo()) {
                ed.undo();
                sync();
            }
            break;
        case Act::Redo:
            if (ed.canRedo()) {
                ed.redo();
                sync();
            }
            break;
        case Act::Fit:
            fitView(ui, ed, eng);
            dirtyPicture_ = true;
            break;
        case Act::Select:
            ui.mode = Mode::Select;
            ui.wireStarted = false;
            ui.boxing = false;
            dirtyPicture_ = true;
            break;
        case Act::Wire:
            ui.mode = Mode::Wire;
            ui.wireStarted = false;
            ui.boxing = false;
            dirtyPicture_ = true;
            break;
        case Act::PlaceKind:
            enterPlace(*this, Part::Type::Component, ui.placeKind);
            dirtyPicture_ = true;
            break;
        case Act::PlaceGround:
            enterPlace(*this, Part::Type::Ground, ui.placeKind);
            dirtyPicture_ = true;
            break;
        case Act::PlaceProbe:
            enterPlace(*this, Part::Type::Probe, ui.placeKind);
            dirtyPicture_ = true;
            break;
        case Act::PlaceLabel:
        case Act::PlaceNote:
            enterPlace(*this, a == Act::PlaceLabel ? Part::Type::Label : Part::Type::Note, ui.placeKind);
            dirtyPicture_ = true;
            break;
        case Act::Renumber: {
            const int n = ed.renumber();
            sync();
            say(n == 0 ? std::string("Every part is numbered in order already") : "Renumbered " + std::to_string(n) + (n == 1 ? " part" : " parts"), false);
            break;
        }
        case Act::Slower:
        case Act::Faster:
            eng.setSecondsPerDiv(stepTimeBase(eng.secondsPerDiv(), a == Act::Slower ? 1 : -1));
            dirtyPicture_ = true;
            break;
        case Act::Pause:
            togglePause(*this);
            dirtyPicture_ = true;
            break;
        case Act::TabScope:
        case Act::TabBode:
            ui.tab = a == Act::TabBode ? Tab::Bode : Tab::Scope;
            if (ui.tab == Tab::Bode) startBode();
            dirtyPicture_ = true;
            break;
        case Act::TabResults:
        case Act::RunAnalysis:
        case Act::CancelAnalysis:
        case Act::RemoveAnalysis:
            analysisCommand(a);
            break;
        case Act::ToggleTrace:
        case Act::ViewFit:
        case Act::ViewCursors:
        case Act::ViewLogX:
        case Act::ViewLogY:
        case Act::ViewPart:
        case Act::AddPane:
        case Act::RemovePane:
        case Act::ExportCsv:
        case Act::ViewProbe:
        case Act::AddMath:
            viewCommand(a, "");
            break;
        case Act::Field:
        case Act::PickAnalysis:
        case Act::Splitter:
        case Act::None:
            break;
    }
}

Cursor App::cursor() const {
    switch (drag_) {
        case DragKind::Pan: return Cursor::Hand;
        case DragKind::Move: return Cursor::Move;
        case DragKind::Box: return Cursor::Cross;
        case DragKind::Splitter: return Cursor::SizeNS;
        case DragKind::Maybe:
        case DragKind::ViewMaybe: return Cursor::Arrow;
        case DragKind::ViewPan: return Cursor::Hand;
        case DragKind::Probe: return Cursor::Cross;
        case DragKind::ViewBox: return Cursor::Cross;
        case DragKind::ViewCursor: return Cursor::SizeWE;
        case DragKind::None: break;
    }
    if (ui.mouseX < 0 || ui.mouseY < 0) return Cursor::Arrow;
    const UiLayout l = layoutUi(ui, ed, eng);
    for (const Button& b : l.buttons)
        if (b.act == Act::Splitter && b.r.has(ui.mouseX, ui.mouseY)) return Cursor::SizeNS;
    if (l.toolbar.has(ui.mouseX, ui.mouseY) || l.palette.has(ui.mouseX, ui.mouseY) ||
        l.props.has(ui.mouseX, ui.mouseY) || l.scope.has(ui.mouseX, ui.mouseY) ||
        l.status.has(ui.mouseX, ui.mouseY))
        return Cursor::Arrow;
    return ui.mode == Mode::Select && !(ui.view.probing && ui.tab == Tab::Results) ? Cursor::Arrow : Cursor::Cross;
}

}  // namespace ohm