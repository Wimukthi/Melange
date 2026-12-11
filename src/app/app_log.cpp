// src/app/app_log.cpp - the message panel's contents: the checks of the circuit as it is now (the engine's error and
// the netlist's warnings, kept in step), and the log of what happened (runs that failed, files and libraries that could
// not be read).  A row that names a part selects it and brings it into the middle of the drawing.
#include "app_internal.h"

#include <algorithm>
#include <cctype>

namespace ohm {

std::vector<LogEntry> messageList(const UiState& s) {
    std::vector<LogEntry> out = s.checks;
    out.insert(out.end(), s.log.rbegin(), s.log.rend());
    return out;
}

std::string partNamed(const std::string& text, const Schematic& doc) {
    size_t i = 0;
    while (i < text.size()) {
        const auto word = [&](size_t k) { return k < text.size() && (std::isalnum(static_cast<unsigned char>(text[k])) || text[k] == '_'); };
        if (!word(i)) {
            ++i;
            continue;
        }
        size_t j = i;
        while (word(j)) ++j;
        const std::string w = text.substr(i, j - i);
        for (const Part& p : doc.parts)
            if (p.comp.id == w) return w;
        i = j;
    }
    return {};
}

void App::note(LogEntry::Kind kind, const std::string& source, const std::string& text) {
    LogEntry e{kind, source, text};
    if (ui.log.empty() || !(ui.log.back() == e)) {   // the same line twice in a row is kept once
        ui.log.push_back(std::move(e));
        if (ui.log.size() > 500) ui.log.erase(ui.log.begin(), ui.log.begin() + static_cast<long long>(ui.log.size() - 500));
    }
    if (kind == LogEntry::Kind::Error) say(text, true);
    dirtyPicture_ = true;
}

std::vector<LogEntry> circuitChecks(const Schematic& doc, const Engine& g) {
    std::vector<LogEntry> now;
    if (doc.parts.empty()) return now;   // an empty sheet has nothing wrong with it
    if (!g.error().empty()) now.push_back({LogEntry::Kind::Error, "Circuit", g.error()});
    for (const std::string& w : g.warnings()) {   // a part with two open pins is told once
        LogEntry m{LogEntry::Kind::Warning, "Circuit", w};
        if (std::find(now.begin(), now.end(), m) == now.end()) now.push_back(std::move(m));
    }
    return now;
}

void App::refreshChecks() {
    static const Schematic somewhere = [] {   // an empty sheet of a circuit is not an empty circuit
        Schematic s;
        s.parts.resize(1);
        return s;
    }();
    std::vector<LogEntry> now = circuitChecks(ed.prefix().empty() ? ed.doc() : somewhere, eng);
    if (now != ui.checks) {
        ui.checks = std::move(now);
        dirtyPicture_ = true;
    }
}

void App::showMessage(int row) {
    const std::vector<LogEntry> rows = messageList(ui);
    if (row < 0 || row >= static_cast<int>(rows.size())) return;
    const std::string& text = rows[static_cast<size_t>(row)].text;
    std::string id;
    // "X1.R1": part R1 of the sheet of block X1; a plain id is the main drawing's.
    for (size_t i = 0; i < text.size() && id.empty();) {
        std::vector<std::string> ids(1);
        for (; i < text.size() && (std::isalnum(static_cast<unsigned char>(text[i])) || text[i] == '_' || text[i] == '.'); ++i) {
            if (text[i] == '.') ids.emplace_back();
            else ids.back() += text[i];
        }
        ++i;
        if (!ed.locate(ids)) continue;
        id = ids.back();
        ids.pop_back();
        goSheet(ids);
    }
    if (id.empty()) return;
    const auto& parts = ed.doc().parts;
    for (size_t k = 0; k < parts.size(); ++k) {
        if (parts[k].comp.id != id) continue;
        ed.selectPart(static_cast<int>(k));
        const Rc c = layout().canvas;
        ui.originX = (c.x0 + c.x1) / 2 - parts[k].pos.x * ui.zoom;
        ui.originY = (c.y0 + c.y1) / 2 - parts[k].pos.y * ui.zoom;
        say("Selected " + id, false);
        return;
    }
}

}  // namespace ohm
