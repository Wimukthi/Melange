// src/app/assist.cpp - assist.h: what the assistant knows about the drawing now.
#include "assist.h"

#include <algorithm>
#include <cstdlib>
#include <sstream>

#include "ai_work.h"
#include "app_internal.h"

namespace ohm {

namespace {

constexpr double kLookAfter = 0.12;             ///< seconds without a change before the rules look at the drawing: not while something is dragged
constexpr double kMarkAfter = 0.7;              ///< seconds without a change before a mark appears
constexpr double kUnfinishedAfter = 6;          ///< ... one about something not finished yet
constexpr size_t kMostTrials = 6;               ///< at a time

HelpLevel level(const UiState& s) { return static_cast<HelpLevel>(std::clamp(static_cast<int>(s.prefs.helpLevel), 0, 2)); }

/// The rules as the program has them, and the person's own.
std::shared_ptr<const HintBook> readBook(App& a, Host& host) {
    auto book = std::make_shared<HintBook>();
    readHints(*book, host.modelText(Host::ModelFrom::Hints, ""), "Hints.txt");
    readHints(*book, host.modelText(Host::ModelFrom::Hints, "own"), "Your hints", true);
    for (const std::string& w : book->warnings) a.note(LogEntry::Kind::Warning, "Hints", w);
    return book;
}

std::vector<AssistMark> wantedMarks(const App& a, const AssistState& st) {
    std::vector<AssistMark> out;
    const auto has = [&](const std::string& part) { return std::any_of(out.begin(), out.end(), [&](const AssistMark& m) { return m.part == part; }); };
    for (size_t k = 0; k < st.found.size(); ++k) {
        const HintFound& f = st.found[k];
        if (f.mark.empty() || has(f.on) || assistOff(a.ui, f.rule->key)) continue;
        out.push_back({ f.id(), f.on, f.mark, f.rule->name, f.rule->level, static_cast<int>(k) });
    }
    for (const PartStress& p : a.eng.stress())
        if ((p.burnt || p.ratio >= 1) && !has(p.id))
            out.push_back({ "stress|" + p.id, p.id, p.id + (p.burnt ? " burnt out: " : " is over its rating: ") + stressText(p), p.burnt ? "Burnt out" : "Over its rating", HintLevel::Mistake, -1 });
    for (const LogEntry& e : a.ui.checks) {
        const std::string part = partNamed(e.text, a.ed.doc());
        const bool error = e.kind == LogEntry::Kind::Error;
        if (part.empty() || has(part)) continue;
        out.push_back({ "check|" + e.text, part, e.text, error ? "The circuit cannot run" : "Not finished", error ? HintLevel::Mistake : HintLevel::Unfinished, -1 });
    }
    return out;
}

}  // namespace

const AssistMark* AssistState::markOf(const std::string& part) const {
    for (const AssistMark& m : marks)
        if (m.part == part) return &m;
    return nullptr;
}
const AssistMark* AssistState::mark(const std::string& id) const {
    for (const AssistMark& m : marks)
        if (m.id == id) return &m;
    return nullptr;
}
const AssistState::Trying* AssistState::trying(const std::string& mark, size_t fix) const {
    for (const Trying& t : trials)
        if (t.mark == mark && t.fix == fix) return &t;
    return nullptr;
}
const HintFound* AssistState::aboutOf(const std::string& part) const {
    for (const HintFound& f : found)
        if (f.aboutPart(part) != nullptr) return &f;
    return nullptr;
}

// The hidden settings "tipsTaken" ("led-no-resistor=3 divider=1") and "tipsOff" ("leds-share ").

int assistTimes(const UiState& s, const std::string& rule) {
    const std::string text = " " + s.prefs.tipsTaken, key = " " + rule + "=";
    const size_t at = text.find(key);
    return at == std::string::npos ? 0 : std::atoi(text.c_str() + at + key.size());
}

void assistCount(UiState& s, const std::string& rule) {
    const int n = assistTimes(s, rule) + 1;
    std::istringstream in(s.prefs.tipsTaken);
    std::string out;
    for (std::string w; in >> w;)
        if (w.rfind(rule + "=", 0) != 0) out += w + " ";
    s.prefs.tipsTaken = out + rule + "=" + std::to_string(std::min(n, 99));
}

bool assistOff(const UiState& s, const std::string& rule) { return (" " + s.prefs.tipsOff + " ").find(" " + rule + " ") != std::string::npos; }

std::string assistTyped(const UiState& s, const Editor& e, int part, const std::string& key, const std::string& text, bool& wrong) {
    wrong = false;
    if (s.assist.book == nullptr || part < 0 || part >= static_cast<int>(e.doc().parts.size()) || s.assist.book->rules.empty()) return {};
    const std::string id = e.doc().parts[static_cast<size_t>(part)].comp.id;
    Editor copy;
    copy.setLibrary(e.library());
    copy.load(e.whole());
    copy.show(e.path());
    std::string error;
    if (key == "id" || !copy.setField(part, key, text, error)) return {};
    const std::vector<HintFound> found = findHints(*s.assist.book, copy.library(), copy.whole(), copy.prefix());
    for (const HintFound& f : found) {   // what would be wrong with it comes first
        if (f.mark.empty() || f.rule->level == HintLevel::Unfinished || assistOff(s, f.rule->key)) continue;
        if (std::none_of(f.parts.begin(), f.parts.end(), [&](const auto& p) { return p.second == id; })) continue;
        wrong = true;
        return f.mark;
    }
    for (const HintFound& f : found)
        if (const std::string* t = f.typingPart(id)) return *t;
    return {};
}

void FrameDesk::assistTick(App& a, double wall) {
    AssistState& st = a.ui.assist;
    if (st.book == nullptr) st.book = readBook(a, a.host_);
    if (st.book->rules.empty()) return;
    if (st.structure != a.ed.structureRevision() || st.value != a.ed.valueRevision() || st.prefix != a.ed.prefix()) {
        const bool fresh = st.structure < 0;
        st.quiet = 0;
        for (const AssistMark& m : st.marks) st.seen.insert(m.id);
        for (AssistState::Trying& t : st.trials) t.job.cancel();
        st.trials.clear();
        st.looking.cancel();
        st.looked = nullptr;
        st.card = {};
        st.ghost = {};
        st.structure = a.ed.structureRevision();
        st.value = a.ed.valueRevision();
        st.prefix = a.ed.prefix();
        st.due = true;
        if (fresh) st.quiet = kLookAfter;   // just opened: nobody is dragging anything
        a.dirtyPicture_ = true;
    }
    st.quiet += wall;
    if (st.due && st.looked == nullptr && st.quiet >= kLookAfter) {
        st.looked = std::make_shared<std::vector<HintFound>>();
        st.looking = aiLater(a, [out = st.looked, book = st.book, lib = a.ed.library(), whole = a.ed.whole(), prefix = st.prefix](const RunControl&) { *out = findHints(*book, lib, whole, prefix); });
    }
    if (st.looked != nullptr && st.looking.done()) {
        st.found = std::move(*st.looked);
        st.looked = nullptr;
        st.due = false;
        st.marks.clear();   // made again below
        a.dirtyPicture_ = true;
    }

    std::vector<AssistMark> now;
    if (st.due) return;   // the marks of a moment ago stay until it is known what is wrong now
    const bool drawing = a.ui.mode == Mode::Wire && a.ui.wireStarted;
    for (AssistMark& m : wantedMarks(a, st)) {
        if (st.hidden.count(m.id) != 0 || (level(a.ui) == HelpLevel::Quiet && m.level != HintLevel::Mistake)) continue;
        const double wait = m.level == HintLevel::Unfinished ? kUnfinishedAfter : kMarkAfter;
        if (st.seen.count(m.id) == 0 && (st.quiet < wait || drawing)) continue;
        now.push_back(std::move(m));
    }
    const auto same = [](const AssistMark& p, const AssistMark& q) { return p.id == q.id && p.text == q.text && p.found == q.found; };
    if (now.size() != st.marks.size() || !std::equal(now.begin(), now.end(), st.marks.begin(), same)) {
        st.marks = std::move(now);
        if (st.card.what == AssistCard::What::Mark && st.mark(st.card.mark) == nullptr) st.card = {}, st.ghost = {};
        a.dirtyPicture_ = true;
    }

    // Each fix is tried out before anybody asks for it.
    if (st.quiet < kMarkAfter || st.due) return;
    size_t under = 0;
    for (const AssistState::Trying& t : st.trials) under += !t.job.done();
    for (const AssistMark& m : st.marks) {
        if (m.found < 0) continue;
        const HintFound& f = st.found[static_cast<size_t>(m.found)];
        for (size_t k = 0; k < f.fixes.size() && under < kMostTrials; ++k) {
            if (st.trying(m.id, k) != nullptr) continue;
            AssistState::Trying t{ m.id, k, std::make_shared<AssistTrial>(), {} };
            t.job = aiLater(a, [trial = t.trial, before = a.ed.whole(), book = st.book, lib = a.ed.library(), prefix = st.prefix, f, k](const RunControl& c) {
                *trial = assistTry(before, *book, lib, prefix, f, k, c);
            });
            st.trials.push_back(std::move(t));
            ++under;
        }
    }
    if (st.card.open() && under > 0) a.dirtyPicture_ = true;   // "trying it out" becomes what came of it
}

void FrameDesk::assistFresh(App& a) {   // another document
    AssistState& st = a.ui.assist;
    for (AssistState::Trying& t : st.trials) t.job.cancel();
    st.looking.cancel();
    const std::shared_ptr<const HintBook> book = st.book;
    st = {};
    st.book = book;
}

void FrameDesk::assistRead(App& a) {
    assistFresh(a);   // what was found points into the old rules
    a.ui.assist.book = readBook(a, a.host_);
}

void FrameDesk::assistWait(App& a) {
    for (int round = 0; round < 8; ++round) {
        a.ui.assist.quiet = std::max(a.ui.assist.quiet, 100.0);
        assistTick(a, 0.001);
        a.ui.assist.looking.wait();
        for (const AssistState::Trying& t : a.ui.assist.trials) t.job.wait();
    }
}

}  // namespace ohm
