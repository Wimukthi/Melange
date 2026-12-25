// src/app/ai_fix_lines.cpp - ai_fix_lines.h: finding a repair's lines in an answer, and the names its nets have.
#include "ai_fix_lines.h"

#include <algorithm>
#include <cctype>
#include <sstream>

#include "component_geom.h"
#include "label_place.h"

namespace ohm {

namespace {

constexpr size_t kLongestLine = 300;            ///< of a line Melange reads

/// A line without a list's number or dash, and without the marks of code and bold.
std::string bare(const std::string& line) {
    size_t a = line.find_first_not_of(" \t\r`*->");
    if (a == std::string::npos) return {};
    size_t d = a;
    while (d < line.size() && std::isdigit(static_cast<unsigned char>(line[d])) != 0) ++d;
    if (d > a && d < line.size() && (line[d] == '.' || line[d] == ')')) a = line.find_first_not_of(" \t\r`*-", d + 1);
    if (a == std::string::npos) return {};
    const size_t b = line.find_last_not_of(" \t\r`*");
    return b < a ? std::string() : line.substr(a, b - a + 1);
}

struct Word { const char* text; FixLine::Kind kind; };
constexpr Word kWords[] = { { "SET", FixLine::Kind::Set }, { "GROUND", FixLine::Kind::Ground }, { "CONNECT", FixLine::Kind::Connect },
                            { "DISCONNECT", FixLine::Kind::Disconnect }, { "ADD", FixLine::Kind::Add }, { "INSERT", FixLine::Kind::Insert },
                            { "REMOVE", FixLine::Kind::Remove }, { "SWAP", FixLine::Kind::Swap }, { "PROBE", FixLine::Kind::Probe } };

const Word* wordOf(const std::string& t) {
    const std::string first = t.substr(0, t.find(' '));
    for (const Word& w : kWords)
        if (first == w.text && t.size() > first.size()) return &w;
    return nullptr;
}

/// The words after the first, without a remark at the end and the small words between.
std::vector<std::string> wordsOf(std::string t) {
    for (const char* end : { " (", " #", " //", " \xE2\x80\x94", " - " })
        if (const size_t at = t.find(end); at != std::string::npos) t.resize(at);
    std::istringstream in(t);
    std::vector<std::string> out;
    std::string w;
    in >> w;
    while (in >> w && out.size() < 20) {
        while (!w.empty() && (w.back() == ',' || w.back() == ';' || w.back() == '.' || w.back() == '`' || w.back() == '"')) w.pop_back();
        while (!w.empty() && (w.front() == '`' || w.front() == '"')) w.erase(0, 1);
        if (!w.empty()) out.push_back(w);
    }
    return out;
}

void drop(std::vector<std::string>& w, std::initializer_list<const char*> small, size_t keep) {
    for (size_t k = 0; k < w.size() && w.size() > keep;)
        if (std::any_of(small.begin(), small.end(), [&](const char* s) { return w[k] == s; })) w.erase(w.begin() + static_cast<long long>(k));
        else ++k;
}

bool partName(const std::string& s) {
    size_t k = 0;
    while (k < s.size() && std::isalpha(static_cast<unsigned char>(s[k])) != 0) ++k;
    return k > 0 && k < s.size() && s.size() < 20 && std::all_of(s.begin() + static_cast<long long>(k), s.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
}

/// "R 10k", "R R7 10k", "R of 10 kOhm".
void readPart(FixLine& l, std::vector<std::string> w) {
    drop(w, { "a", "an", "of", "new", "=", "value" }, 1);
    if (w.empty()) return;
    l.type = w[0];
    size_t from = 1;
    if (w.size() > 1 && partName(w[1]) && (w.size() > 2 || l.type == "D") && w[1][0] == l.type[0]) l.name = w[1], from = 2;
    for (size_t k = from; k < w.size(); ++k) l.value += (k > from ? " " : "") + w[k];
    if (l.value.rfind("=", 0) == 0) l.value.erase(0, 1);
}

FixLine readLine(const std::string& t, FixLine::Kind kind) {
    FixLine l;
    l.kind = kind;
    l.text = t;
    if (kind == FixLine::Kind::Set) return l;
    std::vector<std::string> w = wordsOf(t);
    if (kind == FixLine::Kind::Add || kind == FixLine::Kind::Insert) {
        const bool add = kind == FixLine::Kind::Add;
        const auto at = std::find(w.begin(), w.end(), add ? "between" : "at");
        std::vector<std::string> where(at == w.end() ? at : at + 1, w.end());
        readPart(l, { w.begin(), at });
        drop(where, { "and", "to", "net", "pin" }, add ? 2 : 1);
        if (!where.empty()) l.a = where[0];
        if (where.size() > 1) l.b = where[1];
        if (at == w.end() || l.type.empty() || where.size() != (add ? 2u : 1u)) l.error = add ? "it does not say what to add between which two points" : "it does not say what to put in at which pin";
        return l;
    }
    const bool two = kind == FixLine::Kind::Connect || (kind == FixLine::Kind::Swap && w.size() > 1);
    drop(w, { "to", "and", "with", "from", "net", "pin", "at" }, two ? 2 : 1);
    if (!w.empty()) l.a = w[0];
    if (two && w.size() > 1) l.b = w[1];
    if (kind == FixLine::Kind::Disconnect && w.size() > 1) w.resize(1);   // "from" what does not matter: a pin is on one net
    if (w.size() != (two ? 2u : 1u)) l.error = "Melange cannot read this line";
    return l;
}

}  // namespace

std::vector<FixLine> fixLines(const std::string& answer) {
    std::vector<FixLine> out;
    std::istringstream in(answer);
    for (std::string line; std::getline(in, line) && out.size() < kMostFixLines;) {
        const std::string t = bare(line);
        const Word* w = wordOf(t);
        if (w == nullptr) continue;
        FixLine l = readLine(t.size() > kLongestLine ? t.substr(0, kLongestLine) : t, w->kind);
        if (t.size() > kLongestLine) l.error = "this line is too long";
        if (std::none_of(out.begin(), out.end(), [&](const FixLine& o) { return o.text == l.text; })) out.push_back(std::move(l));
    }
    return out;
}

std::string fixProse(const std::string& answer) {
    std::string out;
    std::istringstream in(answer);
    for (std::string line; std::getline(in, line);) {
        const std::string t = bare(line);
        if (wordOf(t) != nullptr || (t.empty() && line.find_first_not_of(" \t\r") != std::string::npos)) continue;   // also a lonely ``` or "1."
        if (t == "REPAIR" || t == "REPAIR:" || t == "NO REPAIR" || t == "NO REPAIR.") continue;
        out += line + "\n";
    }
    constexpr size_t kMost = 6000;
    if (out.size() > kMost) {
        size_t end = kMost;
        while (end > 0 && (static_cast<unsigned char>(out[end]) & 0xC0) == 0x80) --end;   // not within a letter
        out = out.substr(0, end) + "\xE2\x80\xA6";
    }
    return aiProse(out);
}

std::string fixWords(const std::string& text, const std::map<std::string, std::string>& map) {
    const auto word = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '.'; };
    std::string out;
    for (size_t k = 0; k < text.size();) {
        if (!word(text[k])) {
            out += text[k++];
            continue;
        }
        size_t e = k;
        while (e < text.size() && word(text[e])) ++e;
        std::string w = text.substr(k, e - k), dots;
        while (!w.empty() && w.back() == '.') w.pop_back(), dots += '.';   // the end of a sentence
        const auto it = map.find(w);
        out += (it == map.end() ? w : it->second) + dots;
        k = e;
    }
    return out;
}

FixNames fixNames(const Schematic& whole) {
    FixNames out;
    Schematic s = whole;
    s.real = false;   // its nets are the drawn ones
    Netlist net;
    for (int k = 0;; ++k) {
        try {
            net = buildNetlist(s);
            break;
        } catch (const std::exception&) {
            if (k > 0) return out;
            Part g;   // without a ground there are no nets: one that touches nothing
            g.type = Part::Type::Ground;
            g.comp.id = "GND_none";
            g.pos = { 2000000, 2000000 };
            s.parts.push_back(g);
        }
    }
    std::map<std::string, std::vector<std::string>> pins;   // a net -> "R1.a"
    std::map<std::string, std::string> probes;
    std::vector<std::string> order;
    const auto list = [&](const std::vector<Part>& parts, const std::string& prefix, const auto& self, int depth) -> void {
        for (const Part& p : parts) {
            const auto it = net.pinNodes.find(prefix + p.comp.id);
            if (it != net.pinNodes.end() && p.type == Part::Type::Probe && p.comp.model.empty()) probes[it->second[0]] += "; probe " + prefix + p.comp.id;
            if (it != net.pinNodes.end() && p.type == Part::Type::Component) {
                const TypeInfo* t = findType(p.comp.type);
                const std::vector<std::string>& names = p.comp.type == "X" || t == nullptr ? p.comp.nodes : t->pins;
                for (size_t k = 0; k < it->second.size(); ++k) {
                    if (it->second[k].empty()) continue;   // a bus
                    std::vector<std::string>& on = pins[it->second[k]];
                    if (on.empty()) order.push_back(it->second[k]);
                    on.push_back(prefix + p.comp.id + "." + (k < names.size() ? names[k] : std::to_string(k + 1)));
                }
            }
            if (isBlock(p) && depth < 8)
                if (const Sheet* sheet = findSheet(whole, p.comp.subckt); sheet != nullptr) self(sheet->parts, prefix + p.comp.id + ".", self, depth + 1);
        }
    };
    refreshBlocks(s);
    list(s.parts, "", list, 0);
    int n = 0;
    std::ostringstream lines;
    for (const std::string& node : order) {
        std::string name = node;
        const size_t dot = node.rfind('.');
        if (dot != std::string::npos && dot + 1 < node.size() && node.find_first_not_of("0123456789", dot + 1) == std::string::npos) {
            do name = "N" + std::to_string(++n);
            while (pins.count(name) != 0);
            out.toAi[node] = name;
            out.toNode[name] = node;
            out.toPerson[name] = netTitle(whole, node);
        }
        lines << (node == "0" ? "0 (ground)" : name) << ":";
        for (const std::string& p : pins[node]) lines << " " << p;
        if (pins[node].size() == 1) lines << " (only this pin: it is connected to nothing)";
        lines << probes[node] << "\n";
        if (lines.tellp() > 30000) break;
    }
    if (pins.count("0") == 0) lines << "0 (ground): nothing is connected to ground\n";
    out.wiring = lines.str();
    return out;
}

}  // namespace ohm
