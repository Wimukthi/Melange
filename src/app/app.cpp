// src/app/app.cpp - the controller's core: construction, sync, tick, commands, buttons, files.
#include "app_internal.h"
#include "palette.h"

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

/// True when the two components agree in all the simulation uses (not id, not nodes).
bool sameComponent(const Component& a, const Component& b) {
    return a.type == b.type && a.params == b.params && a.refs == b.refs && a.expr == b.expr;
}

}  // namespace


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
    ui.menu.open = false;
    if (!sized_) {
        sized_ = true;
        fitView(ui, ed, eng);
    } else {
        // The canvas keeps its middle.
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
    eng.restart(ed.whole());
    eng.setSecondsPerDiv(spd);
    eng.setRunning(wantRun_);
}

/// The editor shows another sheet: the engine speaks of its parts, the view fits it.
void App::sheetShown() {
    seenPrefix_ = ed.prefix();
    eng.showSheet(seenPrefix_);
    known_.clear();
    ui.mode = Mode::Select;
    ui.wireStarted = false;
    ui.menu.open = false;
    closeDialogs();
    captureLost();
    fitView(ui, ed, eng);
    dirtyPicture_ = true;
}

void App::goSheet(const std::vector<std::string>& ids) {
    ed.show(ids);
    sync();
}

void App::sync() {
    if (ed.prefix() != seenPrefix_) sheetShown();
    const int sr = ed.structureRevision();
    const int vr = ed.valueRevision();
    if (sr != seenStructure_ || (!eng.error().empty() && vr != seenValue_)) {
        // A new structure, or a circuit that had an error: restart and run; the time base stays.
        seenStructure_ = sr;
        ++circuit_;
        seenValue_ = vr;
        restartEngine();
    } else if (vr != seenValue_) {
        // Only values changed: update() the components that differ; the time carries on.
        ++circuit_;
        seenValue_ = vr;
        for (const Part& part : ed.doc().parts) {
            if (part.type != Part::Type::Component) continue;
            const auto it = known_.find(part.comp.id);
            if (it != known_.end() && sameComponent(part.comp, it->second)) continue;
            for (const std::string& prefix : ed.instances()) {   // a sheet may stand in several blocks
                Component c = part.comp;
                c.id = prefix + c.id;
                eng.update(c);
            }
        }
    }
    known_.clear();
    for (const Part& part : ed.doc().parts)
        if (part.type == Part::Type::Component) known_[part.comp.id] = part.comp;
    if (reportEngineError(*this)) dirtyPicture_ = true;
    refreshChecks();
    dirtyPicture_ = true;
}

void App::waitForJobs() {
    for (const FormCheck& c : ui.component.checks) c.job.wait();
    FrameDesk::aiWait(*this);
    for (int k = 0; k < 2; ++k) {   // twice: the first may start a sweep that follows the circuit
        for (const RunJob& r : runJobs_) r.job.wait();
        if (takeRuns()) dirtyPicture_ = true;
    }
    syncView();
}

bool App::tick(double wall) {
    const Engine::Hold hold(eng);   // one moment of the run for everything below
    wall = std::clamp(wall, 0.0, 0.1);
    if (takeRuns()) dirtyPicture_ = true;
    syncView();
    if (ui.still < kTipDelay && ui.still + wall >= kTipDelay) dirtyPicture_ = true;
    ui.still += wall;
    bool redraw = dirtyPicture_;
    dirtyPicture_ = false;
    if (wall > 0) {
        eng.advance(wall);
        scopeTick();
        measureTick(*this);
        stressTick(*this);
        FrameDesk::formTick(*this);
        FrameDesk::aiTick(*this);
        FrameDesk::assistTick(*this, wall);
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
        refreshChecks();
    }
    // A message goes after four seconds, an error about something the user typed or opened after eight;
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
    CodeDesk::settle(*this);
    if (!ed.dirty()) return true;
    const Host::Answer answer = host_.askUnsaved(name_.empty() ? "Untitled" : name_);
    if (answer == Host::Answer::Save) return save();
    return answer == Host::Answer::Discard;
}

void App::setDocument(Schematic s, const std::string& path, const std::string& name) {
    ui.code.open = false;
    ed.load(std::move(s));
    path_ = path;
    name_ = name;
    ui.fileName = name_;
    seenStructure_ = -1;
    seenValue_ = -1;  // the next sync() restarts the engine
    drag_ = DragKind::None;
    wantRun_ = ui.prefs.runOnOpen != 0;
    ui.scopePaused = false;
    ui.frozen.clear();
    ui.memory = ScopeCapture{};
    ui.boxing = false;
    ui.topic.clear();
    ui.mode = Mode::Select;
    ui.wireStarted = false;
    ui.wireHorizontalFirst = true;
    closeDialogs();
    FrameDesk::aiFresh(*this);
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
    // The document's own time base, trigger, measurements and math.
    eng.setSecondsPerDiv(ed.doc().secondsPerDiv);
    setTrigger(ed.doc().trigger);
    setMeasures(*this, ed.doc().measures);
    ui.maths = ed.doc().maths, ui.mathDraft = {}, ui.xy = ed.doc().xy;
    dirtyPicture_ = true;
}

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
        case Act::PickMessage:
            showMessage(std::atoi(b.key.c_str()));
            dirtyPicture_ = true;
            break;
        case Act::PickAnalysis:
            showTab(Tab::Results);
            ui.analysis = std::atoi(b.key.c_str());
            FrameDesk::open(*this, "");   // the right panel shows the analysis
            syncView();
            dirtyPicture_ = true;
            break;
        case Act::Overview:   // a row of the overview: a check, a probe or an analysis
            if (b.key == "messages") {
                command(Act::TabMessages);
            } else if (b.key.rfind("m:", 0) == 0) {
                showMessage(std::atoi(b.key.c_str() + 2));
            } else if (b.key.rfind("p:", 0) == 0) {
                for (size_t k = 0; k < ed.doc().parts.size(); ++k)
                    if (ed.doc().parts[k].type == Part::Type::Probe && ed.doc().parts[k].comp.id == b.key.substr(2)) ed.selectPart(static_cast<int>(k));
            } else if (b.key.rfind("do:", 0) == 0 || b.key.rfind("ai:", 0) == 0) {
                infoPress(b.key);
            } else if (b.key.rfind("a:", 0) == 0) {
                command(Act::TabResults);
                ui.analysis = std::atoi(b.key.c_str() + 2);
                syncView();
            }
            dirtyPicture_ = true;
            break;
        case Act::ToggleTrace:
            viewCommand(b.act, b.key);
            break;
        case Act::Channel:
        case Act::ChannelShow:
            channelPress(b);
            break;
        case Act::Trigger:
            FrameDesk::open(*this, "trig");
            break;
        case Act::Page: FrameDesk::run(*this, b.key, b.r.x0, b.r.y1 + 2); break;
        case Act::Single:
            armSingle();
            break;
        case Act::Measure:
            FrameDesk::open(*this, "meas");
            break;
        case Act::Cursors:
        case Act::XY:
        case Act::Math: mathPress(b); break;
        case Act::MeasureRemove:
            measureCommand(*this, "meas:remove|" + b.key);
            break;
        case Act::MeasureReset:
            measureCommand(*this, "meas:reset");
            break;
        case Act::PaletteGroup:
            togglePaletteGroup(ui.prefs, b.key);
            dirtyPicture_ = true;
            break;
        case Act::PlaceKind:
            enterPlace(*this, Part::Type::Component, b.kind);
            ui.placeModel = b.model;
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
        case Act::GoSheet: {
            std::vector<std::string> ids = ed.path();
            ids.resize(std::min(ids.size(), static_cast<size_t>(std::atoi(b.key.c_str()))));
            goSheet(ids);
            break;
        }
        case Act::PlaceLabel:
        case Act::PlaceNote:
            command(b.act);
            break;
        case Act::Splitter:
        case Act::PanelGrip:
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
        case Act::RealMode:
            ed.setReal(!ed.real());
            ui.message = ed.real() ? "Real parts: ESR, ESL, leakage and source resistance from lib\\Real parts.ini; choose a part's kind in its properties"
                                   : "Ideal parts";
            ui.messageIsError = false;
            sync();
            break;
        case Act::Ghosts:   // Real mode only: the tolerances come from the real kinds
            ed.setGhosts(!ed.doc().ghosts);
            if (ed.doc().ghosts && !ed.real()) ed.setReal(true);
            say(ed.doc().ghosts ? "Real builds: the scope also shows 8 circuits with every R, C and L somewhere in its tolerance" : "Only the circuit as drawn", false);
            sync();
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
        case Act::WireBus:
            ui.mode = Mode::Wire;
            ui.wireBus = a == Act::WireBus;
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
        case Act::PlacePort:
            enterPlace(*this, Part::Type::Label, ui.placeKind);
            ui.placeModel = "port";
            dirtyPicture_ = true;
            break;
        case Act::PlaceSheet:
            enterPlace(*this, Part::Type::Component, "X");
            ui.placeModel = "sheet:";
            dirtyPicture_ = true;
            break;
        case Act::Settings:
            openSettings();
            break;
        case Act::About:
            openAbout();
            break;
        case Act::MakeSheet: {
            std::string error;
            if (ed.makeSheet(error)) {
                sync();
                say("Made " + ed.doc().parts.back().comp.subckt + ": double-click its block to open it", false);
            } else {
                say(error, true);
            }
            break;
        }
        case Act::DetachScope:
        case Act::DetachProps:
        case Act::DetachPalette:
        case Act::ResetPanels:
            panelCommand(a);
            break;
        case Act::FindPart:
            openFinder(-1);
            break;
        case Act::NewComponent:
            FrameDesk::newComponent(*this, "");
            break;
        case Act::EditSource:
            openSource();
            break;
        case Act::Renumber: {
            const int n = ed.renumber();
            sync();
            say(n == 0 ? std::string("Every part is numbered in order already") : "Renumbered " + std::to_string(n) + (n == 1 ? " part" : " parts"), false);
            break;
        }
        case Act::Slower:
        case Act::Faster:
            FrameDesk::timeStep(*this, a == Act::Slower ? 1 : -1);
            break;
        case Act::Pause:
            togglePause(*this);
            dirtyPicture_ = true;
            break;
        case Act::TabScope:
        case Act::TabMessages:
            showTab(a == Act::TabMessages ? Tab::Messages : Tab::Scope);
            break;
        case Act::ClearMessages:
            ui.log.clear();
            ui.logScroll = 0;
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
        case Act::Overview:
        case Act::PickMessage:
        case Act::PickWave:
        case Act::GoSheet:
        case Act::Channel:
        case Act::ChannelShow:
        case Act::Trigger:
        case Act::Single:
        case Act::Measure:
        case Act::MeasureRemove:
        case Act::MeasureReset:
        case Act::Cursors:
        case Act::XY:
        case Act::Math:
        case Act::Dialog:
        case Act::CloseDialog:
        case Act::Splitter:
        case Act::PanelGrip:
        case Act::None:
            break;
    }
}

}  // namespace ohm