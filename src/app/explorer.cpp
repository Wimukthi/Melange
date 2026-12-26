// src/app/explorer.cpp - explorer.h: what the parts explorer finds, how it is sorted, and where everything is.
#include "explorer.h"

#include "dialogs.h"
#include "editor_internal.h"
#include "palette.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>
#include <sstream>

namespace ohm {

namespace {

/// A figure's factor and unit from what stands behind its number: "mohm" is 1e-3 and "ohm".  An empty unit: it is none.
std::pair<double, std::string> unitOf(const std::string& word) {
    static const std::pair<const char*, const char*> units[] = { { "ohms", "ohm" }, { "ohm", "ohm" }, { "Ohm", "ohm" }, { "Hz", "Hz" }, { "hz", "Hz" }, { "VA", "VA" }, { "V", "V" }, { "v", "V" },
                                                                 { "A", "A" }, { "a", "A" }, { "W", "W" }, { "w", "W" }, { "F", "F" }, { "s", "s" } };
    static const std::map<std::string, double> prefix = { { "", 1 }, { "p", 1e-12 }, { "n", 1e-9 }, { "u", 1e-6 }, { "m", 1e-3 }, { "k", 1e3 }, { "K", 1e3 }, { "M", 1e6 }, { "G", 1e9 } };
    for (const auto& [text, unit] : units) {
        const std::string t = text;
        if (word.size() < t.size() || word.compare(word.size() - t.size(), t.size(), t) != 0) continue;
        std::string front = word.substr(0, word.size() - t.size());
        if (std::string(unit) == "Hz" && front == "m") front = "M";   // nobody means millihertz
        const auto it = prefix.find(front);
        if (it != prefix.end()) return { it->second, unit };
    }
    return { 0, "" };
}

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

/// Reads a number and its unit at `at`, which moves behind them.
bool readFigure(const std::string& s, size_t& at, double& value, std::string& unit) {
    const char* from = s.c_str() + at;
    char* end = nullptr;
    value = std::strtod(from, &end);
    size_t k = at + static_cast<size_t>(end - from);
    at = std::max(k, at + 1);
    if (end == from) return false;
    if (k < s.size() && s[k] == ' ') ++k;
    size_t to = k;
    while (to < s.size() && std::isalpha(static_cast<unsigned char>(s[to]))) ++to;
    if (to < s.size() && (s[to] == '/' || std::isdigit(static_cast<unsigned char>(s[to])))) return false;   // "13 V/us"
    const auto [factor, name] = unitOf(s.substr(k, to - k));
    if (name.empty()) return false;
    value *= factor;
    unit = name;
    at = to;
    return true;
}

/// ">60V", "<=10mohm", "5V": what a part's figure has to be.
struct Limit {
    enum class Is { Above, Below, Equal } is = Is::Above;
    double value = 0;
    std::string unit, word;                     ///< word: as typed, of an Equal one; it may also be a part of the name
};

bool holds(const Limit& l, const std::vector<std::pair<double, std::string>>& figures) {
    return std::any_of(figures.begin(), figures.end(), [&](const auto& f) {
        return f.second == l.unit && (l.is == Limit::Is::Below || f.first >= l.value * (1 - 1e-9)) && (l.is == Limit::Is::Above || f.first <= l.value * (1 + 1e-9));
    });
}

/// The limits in a text, taken out of it; one still being typed (">", ">6") limits nothing.
std::vector<Limit> takeLimits(std::string& text) {
    std::vector<Limit> out;
    std::string rest;
    for (size_t k = 0; k < text.size();) {
        if (text[k] != '<' && text[k] != '>') {
            rest += text[k++];
            continue;
        }
        Limit l;
        l.is = text[k++] == '>' ? Limit::Is::Above : Limit::Is::Below;
        while (k < text.size() && (text[k] == '=' || text[k] == ' ')) ++k;
        size_t at = k;
        if (readFigure(text, at, l.value, l.unit)) out.push_back(l);
        else while (at < text.size() && text[at] != ' ') ++at;
        k = std::min(at, text.size());
        rest += ' ';
    }
    text.clear();
    std::istringstream words(rest);
    for (std::string w; words >> w;) {   // "5V": the library writes it "5 V"
        Limit l;
        l.is = Limit::Is::Equal;
        l.word = w;
        size_t at = 0;
        if (std::isdigit(static_cast<unsigned char>(w[0])) && readFigure(w, at, l.value, l.unit) && at == w.size()) out.push_back(l);
        else text += (text.empty() ? "" : " ") + w;
    }
    return out;
}

void placeRow(ExplorerRow& r, const Library& lib) {
    if (r.part.what != Part::Type::Component) {
        r.group = kBasicParts, r.section = "Markers";
    } else if (r.part.model.empty()) {
        const TypeInfo* t = findType(r.part.type);
        r.group = kBasicParts, r.section = t != nullptr ? paletteGroupOf(*t) : "";
    } else {
        const PartPlace& at = lib.place(r.part.model);
        r.group = at.own ? kOwnParts : at.group.empty() ? "Other" : at.group;
        r.section = at.own ? at.group : at.section;
    }
}

}  // namespace

std::vector<std::pair<double, std::string>> figuresIn(const std::string& text) {
    std::vector<std::pair<double, std::string>> out;
    for (size_t k = 0; k < text.size();) {
        const char c = text[k];
        const bool starts = std::isdigit(static_cast<unsigned char>(c)) && (k == 0 || !std::isalnum(static_cast<unsigned char>(text[k - 1])));
        double value = 0;
        std::string unit;
        if (!starts) ++k;
        else if (readFigure(text, k, value, unit)) out.emplace_back(value, unit);
    }
    return out;
}

std::vector<ExplorerRow> explorerFind(const Library& lib, const std::string& text) {
    std::string words = text;
    const std::vector<Limit> limits = takeLimits(words);
    std::vector<ExplorerRow> out;
    for (FinderRow& f : finderRows(lib, nullptr, words, {})) {
        if (f.model.rfind("sheet:", 0) == 0 || (f.type == "X" && f.model.empty())) continue;   // the chips themselves are here
        ExplorerRow r;
        const std::vector<std::pair<double, std::string>> figures = f.model.empty() ? std::vector<std::pair<double, std::string>>() : figuresIn(f.detail);
        if (!std::all_of(limits.begin(), limits.end(), [&](const Limit& l) { return holds(l, figures) || (!l.word.empty() && lower(f.label + " " + f.detail).find(lower(l.word)) != std::string::npos); })) continue;
        for (const auto& [value, unit] : figures) {
            if (unit == "V" && r.volts == 0) r.volts = value;
            if (unit == "A" && r.amps == 0) r.amps = value;
        }
        if (const size_t to = f.detail.find(" V to "); to != std::string::npos)   // "1.8 V to 5.5 V": the most it takes
            if (const auto most = figuresIn(f.detail.substr(to + 6)); !most.empty() && most[0].second == "V") r.volts = std::max(r.volts, most[0].first);
        r.part = std::move(f);
        placeRow(r, lib);
        out.push_back(std::move(r));
    }
    return out;
}

void explorerLook(Explorer& x, const Library& lib) {
    // Every group and section there is, in the order of the files, then how many of each fit the text.
    std::vector<ExplorerArea> all = { {} };
    const auto areaFor = [&](const std::string& group, const std::string& section) -> ExplorerArea& {
        auto it = std::find_if(all.begin(), all.end(), [&](const ExplorerArea& a) { return a.group == group && a.section == section; });
        if (it != all.end()) return *it;
        it = std::find_if(all.begin(), all.end(), [&](const ExplorerArea& a) { return a.group == group; });
        while (it != all.end() && it->group == group) ++it;
        return *all.insert(it, { group, section, 0 });
    };
    static const std::string none;
    for (const ExplorerRow& r : explorerFind(lib, none)) {
        (void)areaFor(r.group, "");
        if (!r.section.empty()) (void)areaFor(r.group, r.section);
    }
    if (const auto own = std::find_if(all.begin(), all.end(), [](const ExplorerArea& a) { return a.group == kOwnParts; }); own != all.end())
        std::stable_partition(all.begin(), all.end(), [](const ExplorerArea& a) { return a.group != kOwnParts; });   // last
    std::vector<ExplorerRow> found = explorerFind(lib, x.text);
    for (const ExplorerRow& r : found) {
        ++all[0].count;
        ++areaFor(r.group, "").count;
        if (!r.section.empty()) ++areaFor(r.group, r.section).count;
    }
    x.areas.clear();
    for (const ExplorerArea& a : all) {
        const bool alone = !a.section.empty() && std::count_if(all.begin(), all.end(), [&](const ExplorerArea& o) { return o.group == a.group; }) < 3;
        if (a.section.empty() || (a.group == x.group && !alone)) x.areas.push_back(a);
    }
    x.found.clear();
    for (ExplorerRow& r : found)
        if ((x.group.empty() || r.group == x.group) && (x.section.empty() || r.section == x.section)) x.found.push_back(std::move(r));
    if (x.sort != 0) {
        const int by = std::abs(x.sort);
        std::stable_sort(x.found.begin(), x.found.end(), [&](const ExplorerRow& a, const ExplorerRow& b) {
            if (by == 1) {
                const std::string p = lower(a.part.label), q = lower(b.part.label);
                return x.sort > 0 ? p < q : q < p;
            }
            const double p = by == 2 ? a.volts : a.amps, q = by == 2 ? b.volts : b.amps;
            if (p == 0 || q == 0) return p != 0 && q == 0;   // those without come last, whichever way
            return x.sort > 0 ? p < q : q < p;
        });
    }
    x.hot = x.found.empty() ? -1 : 0;
    x.top = 0;
}

ExplorerFacts explorerFacts(const Library& lib, const ExplorerRow& row) {
    ExplorerFacts f;
    f.title = row.part.label;
    f.where = row.group + (row.section.empty() ? "" : ", " + row.section);
    f.about = row.part.detail;
    if (row.part.what != Part::Type::Component) return f;
    const TypeInfo* t = findType(row.part.type);
    const auto pinsOf = [&](const std::vector<std::string>& pins) {
        for (const std::string& p : pins) f.pins += (f.pins.empty() ? "" : "  ") + p;
    };
    if (const Subcircuit* def = row.part.type == "X" ? lib.subckt(row.part.model) : nullptr; def != nullptr) {
        for (const auto& [name, value] : def->params) f.values.emplace_back(name, spaced(formatValue(value)));
        const ChipDrawing d = drawingOf(*def);
        std::vector<std::string> pins;
        for (size_t k = 0; k < def->pins.size(); ++k) pins.push_back(k < d.pins.size() && !d.pins[k].label.empty() ? d.pins[k].label : def->pins[k]);
        pinsOf(pins);
        return f;
    }
    if (t == nullptr) return f;
    if (row.part.model.empty()) f.about = "A part whose values you set yourself";
    const LibraryModel* m = row.part.model.empty() ? nullptr : lib.model(row.part.model);
    for (const ParamDef& p : t->params) {
        if (p.advanced || !p.choices.empty() || !p.onlyIf.empty()) continue;
        double value = p.def;
        if (m != nullptr) {
            const auto it = m->params.find(p.name);
            if (it == m->params.end()) continue;
            value = it->second;
        }
        f.values.emplace_back(p.label, spaced(formatValue(value * p.display, p.unit)));
    }
    pinsOf(t->pins);
    return f;
}

std::vector<int> explorerUses(const FinderRow& part, size_t most) {
    std::vector<int> out;
    const auto same = [](const std::string& a, const std::string& b) {
        return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](unsigned char x, unsigned char y) { return std::tolower(x) == std::tolower(y); });
    };
    if (part.what != Part::Type::Component || part.model.empty()) return out;   // a resistor is in all of them
    const std::vector<Example>& all = examples();
    for (size_t k = 0; k < all.size() && out.size() < most; ++k) {
        const std::vector<Part>& parts = all[k].schematic.parts;
        if (std::any_of(parts.begin(), parts.end(), [&](const Part& p) { return p.type == Part::Type::Component && same(part.type == "X" ? p.comp.subckt : p.comp.model, part.model); })) out.push_back(static_cast<int>(k));
    }
    return out;
}

std::string explorerFits(const Editor& e, const FinderRow& part) {
    const std::vector<int> chosen = e.selectedParts();
    if (chosen.size() != 1 || part.what != Part::Type::Component || part.model.empty()) return {};
    const Part& p = e.doc().parts[static_cast<size_t>(chosen[0])];
    if (p.type != Part::Type::Component || !ed::hasModel(p.comp)) return {};
    const std::string kind = ed::modelKind(p.comp);
    if (kind == "X") return part.type == "X" ? p.comp.id : std::string();
    const LibraryModel* m = part.type == "X" ? nullptr : e.library().model(part.model);
    return m != nullptr && ed::modelFits(p.comp, *m) ? p.comp.id : std::string();
}

ExplorerGeom explorerGeom(const UiState& s, const Editor& e) {
    ExplorerGeom g;
    const Explorer& x = s.explorer;
    if (!x.open) return g;
    constexpr float kTop = 58, kArea = 25, kRow = 28, kHead = 26, kFoot = 28;
    g.box = dialogBox(s, Surface::Explorer);
    const Rc& b = g.box;
    const float listW = std::clamp(b.w() * 0.19f, 185.0f, 240.0f), sideW = std::clamp(b.w() * 0.27f, 260.0f, 380.0f);
    g.foot = { b.x0, b.y1 - kFoot, b.x1, b.y1 };
    g.list = { b.x0 + 10, b.y0 + 13, b.x0 + 10 + listW, g.foot.y0 - 4 };
    g.side = { b.x1 - sideW - 14, b.y0 + 13, b.x1 - 14, g.foot.y0 - 4 };
    g.input = { g.list.x1 + 14, b.y0 + 13, g.side.x0 - 22, b.y0 + 44 };
    g.head = { g.input.x0, b.y0 + kTop, g.input.x1, b.y0 + kTop + kHead };
    g.table = { g.head.x0, g.head.y1, g.head.x1, g.foot.y0 - 4 };

    const int areas = static_cast<int>(x.areas.size()), n = static_cast<int>(x.found.size());
    g.areaRoom = std::max(1, static_cast<int>(g.list.h() / kArea));
    g.areaTop = std::clamp(x.areaTop, 0, std::max(0, areas - g.areaRoom));
    for (int k = 0; k < g.areaRoom && g.areaTop + k < areas; ++k) g.areas.push_back({ g.list.x0, g.list.y0 + kArea * static_cast<float>(k), g.list.x1, g.list.y0 + kArea * static_cast<float>(k + 1) });
    g.room = std::max(1, static_cast<int>(g.table.h() / kRow));
    g.top = std::clamp(x.top, 0, std::max(0, n - g.room));
    for (int k = 0; k < g.room && g.top + k < n; ++k) g.rows.push_back({ g.table.x0, g.table.y0 + kRow * static_cast<float>(k), g.table.x1, g.table.y0 + kRow * static_cast<float>(k + 1) });
    if (n > g.room) g.bar = { g.table.x1 + 4, g.table.y0, g.table.x1 + 16, g.table.y0 + kRow * static_cast<float>(g.room) };
    const float c1 = g.head.x0 + 196, c2 = c1 + 66, c3 = c2 + 66;
    g.columns = { { g.head.x0, g.head.y0, c1, g.head.y1 }, { c1, g.head.y0, c2, g.head.y1 }, { c2, g.head.y0, c3, g.head.y1 }, { c3, g.head.y0, g.head.x1, g.head.y1 } };

    if (x.hot < 0 || x.hot >= n) return g;
    const std::string fits = explorerFits(e, x.found[static_cast<size_t>(x.hot)].part);
    g.place = { g.side.x0, g.side.y1 - 34, fits.empty() ? g.side.x1 : g.side.x0 + g.side.w() / 2 - 4, g.side.y1 - 2 };
    if (!fits.empty()) g.use = { g.place.x1 + 8, g.place.y0, g.side.x1, g.place.y1 };
    g.picture = { g.side.x0, g.side.y0 + 44, g.side.x1, g.side.y0 + 44 + std::clamp(g.side.h() * 0.3f, 110.0f, 260.0f) };
    const float y = g.place.y0 - 10 - 20 * static_cast<float>(x.uses.size());
    for (size_t k = 0; k < x.uses.size(); ++k) g.uses.push_back({ g.side.x0, y + 20 * static_cast<float>(k), g.side.x1, y + 20 * static_cast<float>(k + 1) });
    return g;
}

}  // namespace ohm
