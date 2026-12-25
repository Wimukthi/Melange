// src/app/overview.cpp - overviewRows of overview.h.
#include "overview.h"
#include "page.h"
#include "render_internal.h"
#include "../core/sch_analysis.h"
#include "theme.h"

#include <algorithm>
#include <set>

namespace ohm {

bool RowList::add(OverviewRow::Kind kind, std::wstring text, std::wstring value, std::string key, LogEntry::Kind tone) {
    const float h = kind == OverviewRow::Kind::Title ? 26.0f : kind == OverviewRow::Kind::Heading ? 26.0f
                    : kind == OverviewRow::Kind::Row ? 24.0f : 19.0f;
    if (full || y + h > bottom) {
        full = true;
        return false;
    }
    OverviewRow r;
    r.kind = kind;
    r.text = std::move(text);
    r.value = std::move(value);
    r.key = std::move(key);
    r.tone = tone;
    r.r = {x0, y, x1, y + h - (kind == OverviewRow::Kind::Row ? 2.0f : 0.0f)};
    out.push_back(r);
    y += h;
    return true;
}

void RowList::text(const std::string& utf8, size_t maxLines) {   // about 5.6 px a letter
    const size_t perLine = static_cast<size_t>(std::max(20.0f, (x1 - x0 - 6) / 5.6f));
    std::vector<std::wstring> lines(1);
    size_t at = 0;
    const std::wstring all = wide(utf8);
    while (at < all.size()) {
        size_t end = all.find(L' ', at);
        if (end == std::wstring::npos) end = all.size();
        const std::wstring word = all.substr(at, end - at);
        if (!lines.back().empty() && lines.back().size() + 1 + word.size() > perLine) lines.emplace_back();
        lines.back() += (lines.back().empty() ? L"" : L" ") + word;
        at = end + 1;
    }
    if (lines.size() > maxLines) {
        lines.resize(maxLines);
        lines.back() += L" ...";
    }
    for (const std::wstring& l : lines) add(OverviewRow::Kind::Text, l);
}

std::vector<OverviewRow> overviewRows(const UiState& s, const Editor& e, const Engine& g, Rc panel) {
    RowList list;
    list.x0 = panel.x0 + 8, list.x1 = panel.x1 - 8, list.y = panel.y0 + 6, list.bottom = panel.y1 - 40;
    std::vector<OverviewRow>& out = list.out;
    float& y = list.y;
    const Schematic& doc = e.doc();
    const auto add = [&](OverviewRow::Kind kind, std::wstring text, std::wstring value = L"", std::string key = "",
                         LogEntry::Kind tone = LogEntry::Kind::Info) { return list.add(kind, std::move(text), std::move(value), std::move(key), tone); };

    if (!pageTopic(s, e).empty()) return out;   // page.h has the panel
    if (const PanelTarget t = panelTarget(s, e); t.part >= 0 || t.analysis >= 0) {   // below the fields
        y = panelRows(s, e, panel).end + 4;
        if (t.part >= 0) {
            const Part& p = doc.parts[static_cast<size_t>(t.part)];
            if (p.type == Part::Type::Component && (p.comp.type == "V" || p.comp.type == "I")) y += 38;   // Edit waveform
            partInfo(list, p, doc, e.library(), g);
        } else {
            analysisInfo(list, s, doc.analyses[static_cast<size_t>(t.analysis)], t.analysis);
        }
        if (!out.empty() && out.back().kind == OverviewRow::Kind::Heading) out.pop_back();
        return out;
    }

    const std::vector<int>& sel = e.selectedParts();
    if (sel.size() > 1 || (sel.empty() && !e.selectedWires().empty())) {   // several things: what can be done to them
        const size_t wires = e.selectedWires().size();
        std::wstring what = sel.empty() ? std::to_wstring(wires) + (wires == 1 ? L" wire" : L" wires")
                                        : std::to_wstring(sel.size()) + L" parts" +
                                              (wires == 0 ? L"" : L" and " + std::to_wstring(wires) + (wires == 1 ? L" wire" : L" wires"));
        add(OverviewRow::Kind::Title, what + L" selected");
        add(OverviewRow::Kind::Text, L"Drag one of them to move them all.");
        add(OverviewRow::Kind::Heading, L"What you can do");
        if (!sel.empty()) {
            add(OverviewRow::Kind::Key, L"Ctrl+R", L"rotate them");
            add(OverviewRow::Kind::Key, L"Ctrl+M", L"mirror them");
        }
        add(OverviewRow::Kind::Key, L"Ctrl+C", L"copy");
        add(OverviewRow::Kind::Key, L"Del", L"delete");
        add(OverviewRow::Kind::Key, L"Esc", L"select nothing");
        if (!sel.empty()) add(OverviewRow::Kind::Key, L"Right click", L"make a sheet of them");
        return out;
    }

    // What the circuit is.
    std::string name = !doc.title.empty() ? doc.title : s.fileName.empty() ? std::string("New circuit") : s.fileName;
    add(OverviewRow::Kind::Title, wide(name));
    size_t parts = 0, probes = 0;
    for (const Part& p : doc.parts) {
        if (p.type == Part::Type::Component) ++parts;
        if (p.type == Part::Type::Probe) ++probes;
    }
    std::set<std::string> nets;
    for (const auto& pn : g.netlist().pinNodes)
        for (const std::string& n : pn.second) if (n != "0") nets.insert(n);
    const auto count = [](size_t n, const wchar_t* one, const wchar_t* many) { return std::to_wstring(n) + L" " + (n == 1 ? one : many); };
    add(OverviewRow::Kind::Text, count(parts, L"part", L"parts") + L"  \u00B7  " + count(nets.size(), L"net", L"nets") + L"  \u00B7  " +
                                     count(probes, L"probe", L"probes"));
    if (parts == 0) {
        add(OverviewRow::Kind::Text, L"Empty. Pick a part on the left and click");
        add(OverviewRow::Kind::Text, L"here to place it, or open an example.");
    } else {
        add(OverviewRow::Kind::Text, g.running() ? L"Running, at " + num(g.time(), "s")
                                     : !g.error().empty() ? std::wstring(L"Stopped: see the problems below")
                                                          : L"Stopped at " + num(g.time(), "s") + L" (Run goes on)");
    }

    // What it shows and what to try, wrapped to the panel (about 5.6 px a letter) and kept to 10 lines.
    if (!doc.description.empty()) {
        y += 6;
        list.text(doc.description);
    }

    // What is wrong with it: the checks, the first rows of the Messages tab.
    if (!s.checks.empty()) {
        add(OverviewRow::Kind::Heading, s.checks.size() == 1 ? std::wstring(L"1 problem") : std::to_wstring(s.checks.size()) + L" problems");
        const size_t shown = s.checks.size() > 4 ? 3 : s.checks.size();
        for (size_t k = 0; k < shown; ++k)
            add(OverviewRow::Kind::Row, wide(s.checks[k].text), L"", "m:" + std::to_string(k), s.checks[k].kind);
        if (shown < s.checks.size()) add(OverviewRow::Kind::Row, L"All of them in Messages", L"", "messages");
    }

    // What the AI can do here, once one is set up.
    if (aiThere(s)) {
        add(OverviewRow::Kind::Heading, L"Ask the AI");
        for (const AiFeature& f : aiFeatures()) {
            const std::string k = f.key;
            const bool fits = parts == 0 ? k == "draw" : k == "ask" || k == "goal" || (k == "fix" && !s.checks.empty());
            if (fits) add(OverviewRow::Kind::Row, wide(f.menu), L"", "ai:open|" + k);
        }
    }

    // The probes, with what they read now.
    if (probes > 0) {
        add(OverviewRow::Kind::Heading, L"Probes");
        for (const Part& p : doc.parts) {
            if (p.type != Part::Type::Probe) continue;
            const auto it = g.netlist().probes.find(p.comp.id);
            std::wstring v = it == g.netlist().probes.end() ? L"not connected" : num(showV(g.nodeVoltage(it->second)), "V");
            if (!p.comp.model.empty()) v = num(showV(g.current(p.comp.model)), "A");   // a current probe
            const std::wstring label = p.comp.model.empty() ? wide(p.comp.id) : wide(p.comp.id) + L" I(" + wide(p.comp.model) + L")";
            if (!add(OverviewRow::Kind::Row, label, v, "p:" + p.comp.id)) break;
        }
    }

    // The analyses: a click shows one in the Results tab.
    add(OverviewRow::Kind::Heading, L"Analyses");
    if (doc.analyses.empty()) {
        add(OverviewRow::Kind::Text, L"None yet: Analyze on the toolbar adds");
        add(OverviewRow::Kind::Text, L"one (Bode plot, DC sweep, noise, ...).");
    }
    for (size_t k = 0; k < doc.analyses.size(); ++k)
        if (!add(OverviewRow::Kind::Row, wide(analysisSummary(doc.analyses[k])), L"", "a:" + std::to_string(k))) break;

    // The keys that help most, while there is room.
    if (add(OverviewRow::Kind::Heading, L"Keys")) {
        static const wchar_t* const kKeys[][2] = { { L"W", L"wire" }, { L"F", L"fit the view" }, { L"Space", L"pause the scope" },
                                                   { L"Ctrl+R", L"rotate" }, { L"Del", L"delete" }, { L"Ctrl+Z", L"undo" },
                                                   { L"Right click", L"what you can do there" } };
        for (const auto& k : kKeys) add(OverviewRow::Kind::Key, k[0], k[1]);
    }
    if (!out.empty() && out.back().kind == OverviewRow::Kind::Heading) out.pop_back();   // a heading with nothing under it
    return out;
}

}  // namespace ohm
