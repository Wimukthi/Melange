// src/app/assist_block.cpp - assist.h: ready-made blocks (lib/Blocks.txt).  The part search finds them by words and
// numbers; the chosen one hangs on the mouse until a click puts it down, as one step to undo.
#include "assist.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <sstream>

#include "app_internal.h"

namespace ohm {

namespace {

/// The next of 1, 2, 5 at or above.
double roundTime(double v) {
    const double p = std::pow(10.0, std::floor(std::log10(v)));
    for (const double k : { 1.0, 2.0, 5.0 })
        if (v <= k * p * 1.001) return k * p;
    return 10 * p;
}

}  // namespace

bool assistMake(Part& out, bool real, const Library& lib, const std::string& type, const std::string& what, std::string& error) {
    const TypeInfo* t = findType(type);
    if (t == nullptr) return error = "there is no part type " + type, false;
    Editor e;
    e.setLibrary(lib);
    Schematic empty;
    empty.real = real;
    e.load(empty);
    const bool source = type == "V" || type == "I", byValue = t->mainParam == "value" || source;
    if (!byValue && !what.empty() && lib.model(what) == nullptr && lib.subckt(what) == nullptr) return error = "the library has no " + what, false;
    const int k = e.place(Part::Type::Component, type, { 0, 0 }, 0, byValue ? std::string() : what);
    if (k < 0) return error = "it cannot be placed", false;
    if (byValue && !what.empty() && what != "sine") {
        if (source && what == "square") {
            if (!e.setField(k, "wave", "2", error)) return false;
        } else {
            if (source) (void)e.setField(k, "wave", "0", error);
            if (!e.setField(k, source ? "offset" : "value", what, error)) return false;
        }
    }
    out = e.doc().parts[static_cast<size_t>(k)];
    return true;
}

Schematic assistBlock(const std::vector<std::string>& lines, bool real, const Library& lib, std::string& error) {
    Schematic s;
    s.real = real;
    error.clear();
    std::map<std::string, int> names;
    for (const std::string& l : lines) {
        std::istringstream in(l);
        std::string kind;
        int x = 0, y = 0, x1 = 0, y1 = 0;
        const auto wrong = [&](const std::string& why) { error = "\"" + l + "\": " + why; return s; };
        in >> kind;
        if (!(in >> x >> y)) return wrong("expected KIND x y");
        if (kind == "WIRE") {
            if (!(in >> x1 >> y1) || (x != x1 && y != y1)) return wrong("expected WIRE x y x y, straight");
            s.wires.push_back({ { x, y }, { x1, y1 } });
            continue;
        }
        Part p;
        if (kind == "GROUND" || kind == "PROBE" || kind == "LABEL" || kind == "TEXT") {
            p.type = kind == "GROUND" ? Part::Type::Ground : kind == "PROBE" ? Part::Type::Probe : kind == "LABEL" ? Part::Type::Label : Part::Type::Note;
            if (kind == "LABEL" || kind == "TEXT") {
                std::getline(in >> std::ws, p.comp.expr);
                if (p.comp.expr.empty()) return wrong("has no text");
            }
        } else {
            int turn = 0;
            std::string what, more;
            if (!(in >> turn)) return wrong("expected KIND x y turn");
            const std::streampos here = in.tellg();
            if (in >> what && what.find('=') != std::string::npos) {   // a setting, not a value
                what.clear();
                in.seekg(here);
            }
            in.clear(in.rdstate() & ~std::ios::failbit);
            if (!assistMake(p, real, lib, kind, what, error)) return wrong(error);
            p.rot = turn & 7;
            Editor e;   // the settings, as typed into its fields
            e.setLibrary(lib);
            Schematic one;
            one.real = real;
            one.parts.push_back(p);
            if (const Subcircuit* d = kind == "X" ? lib.subckt(what) : nullptr; d != nullptr) {
                one.subckts.push_back(*d);
                if (std::none_of(s.subckts.begin(), s.subckts.end(), [&](const Subcircuit& q) { return q.name == d->name; })) s.subckts.push_back(*d);
            }
            e.load(one);
            while (in >> more) {
                const size_t eq = more.find('=');
                if (eq == std::string::npos || !e.setField(0, more.substr(0, eq), more.substr(eq + 1), error)) return wrong(eq == std::string::npos ? "expected setting=value" : error);
            }
            p = e.doc().parts[0];
        }
        p.pos = { x, y };
        const std::string before = p.type == Part::Type::Component ? findType(p.comp.type)->idPrefix : kind;
        p.comp.id = before + std::to_string(++names[before]);
        s.parts.push_back(std::move(p));
    }
    return s;
}

void FrameDesk::assistFind(App& a) {
    AssistState& st = a.ui.assist;
    if (!a.ui.finder.part.empty()) return;   // a model is being picked
    if (st.blocks == nullptr) {
        auto book = std::make_shared<BlockBook>();
        readBlocks(*book, a.host_.modelText(Host::ModelFrom::Hints, "blocks"), "Blocks.txt");
        readBlocks(*book, a.host_.modelText(Host::ModelFrom::Hints, "own blocks"), "Your blocks");
        for (const std::string& w : book->warnings) a.note(LogEntry::Kind::Warning, "Blocks", w);
        st.blocks = book;
    }
    std::string typed = a.ui.finder.text;
    typed.erase(0, typed.find_first_not_of(' ') == std::string::npos ? typed.size() : typed.find_first_not_of(' '));
    if (typed.size() == 1) return;   // one letter means a part
    std::vector<FinderRow> rows;
    bool numbers = false;
    for (const BlockFound& f : findBlocks(*st.blocks, typed)) {
        FinderRow r;
        r.type = kBlockRow;
        r.model = f.rule->key;
        r.label = f.title;
        r.detail = f.error.empty() ? f.about : f.error;
        numbers = numbers || f.numbers;
        rows.push_back(std::move(r));
    }
    // After the parts that begin with what was typed, before those that only mention it; all of them last when nothing is typed.
    const auto low = [](std::string s) { for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; };
    std::vector<FinderRow>& all = a.ui.finder.rows;
    size_t at = 0;
    if (typed.empty()) at = all.size();
    else while (!numbers && at < all.size() && low(all[at].label).rfind(low(typed), 0) == 0) ++at;
    all.insert(all.begin() + static_cast<long long>(at), rows.begin(), rows.end());
}

void FrameDesk::assistTakeBlock(App& a, const std::string& key, const std::string& typed) {
    AssistState& st = a.ui.assist;
    if (st.blocks == nullptr) return;
    for (const BlockFound& f : findBlocks(*st.blocks, typed)) {
        if (f.rule->key != key) continue;
        if (!f.error.empty()) return a.say(f.error, true);
        std::vector<std::string> lines = f.draw;
        const bool empty = a.ed.doc().parts.empty() && a.ed.doc().wires.empty() && a.ed.prefix().empty();
        if (empty) lines.insert(lines.end(), f.demo.begin(), f.demo.end());
        std::string error;
        st.block = assistBlock(lines, a.ed.whole().real, a.ed.library(), error);
        if (!error.empty()) return a.say("The block " + key + " has a mistake in its line " + error, true);
        st.blockTitle = f.title;
        st.blockAlone = empty;
        st.blockTime = f.time;
        a.ui.mode = Mode::Place;
        a.ui.placeType = Part::Type::Note;
        a.ui.placeKind.clear();
        a.ui.placeModel = kPlaceBlock;
        a.ui.placeRot = 0;
        tell(a, f.title + ": " + f.about);
        a.dirtyPicture_ = true;
        return;
    }
}

bool FrameDesk::assistPlace(App& a, Pt at) {
    if (a.ui.placeModel != kPlaceBlock) return false;
    AssistState& st = a.ui.assist;
    if (st.blockAlone) {
        Editor t;
        t.setLibrary(a.ed.library());
        t.load(a.ed.whole());
        t.insert(st.block, at);
        Schematic s = t.whole();
        if (st.blockTime > 0) {
            s.secondsPerDiv = roundTime(st.blockTime / 10);
            s.dt = s.secondsPerDiv / 1000;
            a.eng.setSecondsPerDiv(s.secondsPerDiv);
        }
        a.ed.adopt(std::move(s));
    } else {
        a.ed.insert(st.block, at);
    }
    a.ui.mode = Mode::Select;
    a.ui.placeModel.clear();
    a.sync();
    if (st.blockAlone) a.command(Act::Fit);
    a.dirtyPicture_ = true;
    if (!a.ui.messageIsError) tell(a, "Placed: " + st.blockTitle + ".  Rest on a part to see what it does; Ctrl+Z takes it back");
    return true;
}

}  // namespace ohm
