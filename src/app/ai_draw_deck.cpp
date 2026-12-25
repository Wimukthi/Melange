// src/app/ai_draw_deck.cpp - ai_draw_deck.h: a stranger's netlist.  Only element lines and a few harmless directives reach
// the importer, so no file is read and nothing is run for it.
#include "ai_draw_deck.h"

#include "../core/sch_deck.h"
#include "../core/sim_spice.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>
#include <sstream>

namespace ohm::drawing {

namespace {

constexpr size_t kMostLine = 600, kMostElements = 90;

/// The nodes of an element line.
std::vector<std::string> nodesOf(const std::vector<std::string>& t) {
    size_t n = 2;
    switch (t[0][0]) {
        case 'q': case 'j': n = 3; break;
        case 'm': case 's': case 't': n = 4; break;
        case 'e': case 'g': n = t.size() > 4 && t[3].find_first_of("={(") == std::string::npos && t[3] != "value" && t[3] != "poly" && t[3] != "laplace" ? 4 : 2; break;
        case 'k': n = 0; break;
        case 'x':
            n = t.size();
            while (n > 1 && (t[n - 1].find('=') != std::string::npos || t[n - 1] == "params:")) --n;
            n = n > 2 ? n - 2 : 0;
            break;
        default: break;
    }
    std::vector<std::string> out;
    for (size_t k = 1; k <= n && k < t.size(); ++k) out.push_back(t[k] == "gnd" ? "0" : t[k]);
    return out;
}
/// A chip's line against the library: the AI is told the right pins.
void checkChip(const std::vector<std::string>& t, size_t nodes, const Library& lib, AiDrawing& d) {
    const std::string name = nodes + 1 < t.size() ? t[nodes + 1] : "";
    const std::string head = t[0] + ": ";
    if (const Subcircuit* def = lib.subckt(name); def == nullptr) {
        std::string digits, like;
        for (const char c : name)
            if (std::isdigit(static_cast<unsigned char>(c))) digits += c;
        for (const Subcircuit& s : lib.subckts)
            if (digits.size() > 1 && s.name.find(digits) != std::string::npos && like.size() < 60) like += (like.empty() ? "" : ", ") + subcktTitle(s);
        d.wrong.push_back(head + "Melange has no part \"" + plain(name, 40) + "\"" + (like.empty() ? "" : "; there is " + like));
    } else if (def->pins.size() != nodes) {
        std::string pins;
        for (const std::string& p : def->pins) pins += " " + p;
        d.wrong.push_back(head + subcktTitle(*def) + " has " + std::to_string(def->pins.size()) + " pins, in this order:" + pins + "; the line has " + std::to_string(nodes) + " nodes");
    } else if (d.pins.size() < 12) {
        std::string wired = t[0] + " " + subcktTitle(*def) + ":";
        for (size_t k = 0; k < nodes; ++k) wired += " " + def->pins[k] + "=" + t[k + 1];
        d.pins.push_back(plain(wired, 400));
    }
}

/// How fast a source is: SIN(vo va freq), PULSE(v1 v2 td tr tf pw per).
double speedOf(const std::string& low) {
    for (const auto& [word, at] : { std::pair<const char*, size_t>{ "sin(", 2 }, { "pulse(", 6 } }) {
        const size_t k = low.find(word);
        if (k == std::string::npos) continue;
        std::vector<std::string> in;
        double v = 0;
        if (!spiceParenContents(low.substr(k, low.find(')', k) - k + 1), in) || in.size() <= at || !spiceNumber(in[at], v) || !(v > 0)) return 0;
        return at == 2 ? v : 1 / v;
    }
    return 0;
}
}  // namespace

void replaceAll(std::string& s, const std::string& from, const std::string& to) {
    for (size_t at = 0; (at = s.find(from, at)) != std::string::npos; at += to.size()) s.replace(at, from.size(), to);
}

/// One line of plain text, at most so many bytes and no half letter.
std::string plain(const std::string& s, size_t most) {
    std::string out;
    for (const char c : s) {
        if (c == '`' || c == '*' || (static_cast<unsigned char>(c) < 32 && c != ' ' && c != '\t')) continue;
        if (c == ' ' || c == '\t') {
            if (!out.empty() && out.back() != ' ') out += ' ';
        } else {
            out += c;
        }
    }
    if (out.size() > most) {
        out.resize(most);
        while (!out.empty() && (static_cast<unsigned char>(out.back()) & 0xC0) == 0x80) out.pop_back();
        if (!out.empty() && static_cast<unsigned char>(out.back()) >= 0xC0) out.pop_back();
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

Deck screened(std::string text, const Library& lib, AiDrawing& d) {
    for (const auto& [from, to] : { std::pair<const char*, const char*>{ "\xC2\xB5", "u" }, { "\xCE\xBC", "u" }, { "\xCE\xA9", "" }, { "\xE2\x84\xA6", "" }, { "\xE2\x88\x92", "-" }, { "\xE2\x80\x93", "-" } })
        replaceAll(text, from, to);
    Deck out;
    std::set<std::string> refused, ignored;
    std::string kept;   // a function may stand for more text than there is memory: none reaches the reader
    std::istringstream raw(text);
    for (std::string l; std::getline(raw, l);)
        if (const std::string s = spiceLower(spiceTrim(l)); starts(s, ".func") || starts(s, ".control")) refused.insert(s.substr(0, s.find_first_of(" \t(")));
        else kept += l + "\n";
    bool first = true;
    for (const SpiceLogical& l : spiceLogicalLines(kept, nullptr)) {
        std::string line = spiceTrim(l.text), low = spiceLower(line), tight = low;
        const std::vector<std::string> t = spiceTokens(spiceTightEquals(low));
        if (t.empty()) continue;
        const bool title = first && t[0][0] != '.' && (t.size() < 4 || (t[0].size() > 2 && low.find_first_of("0123456789=") == std::string::npos));
        first = false;
        if (title) continue;
        std::erase_if(tight, [](char c) { return c == ' ' || c == '\t'; });
        if (line.size() > kMostLine) {
            d.wrong.push_back("The line of " + plain(t[0], 30) + " is too long");
            continue;
        }
        if (tight.find("file=") != std::string::npos) {
            refused.insert("file=");
            continue;
        }
        if (t[0][0] == '.') {
            static const std::set<std::string> kTaken{ ".model", ".param", ".tran", ".ac", ".dc", ".op", ".options", ".option", ".temp" };
            static const std::set<std::string> kIgnored{ ".title", ".save", ".probe", ".print", ".plot", ".ic", ".nodeset", ".meas", ".measure", ".noise", ".four", ".backanno", ".global" };
            if (t[0] == ".end") break;
            if (kTaken.count(t[0]) != 0) out.text += line + "\n";
            else (kIgnored.count(t[0]) != 0 ? ignored : refused).insert(plain(t[0], 30));
            continue;
        }
        if (std::string("rclkvidqmjefghbsxtw").find(t[0][0]) == std::string::npos || t.size() < 4) {
            d.wrong.push_back("This is no element line that Melange reads: " + plain(line, 80));
            continue;
        }
        std::vector<std::string> word = spiceTokens(line);
        if (t[0][0] == 'r' && word.size() > 3 && word[3].size() > 1 && word[3].back() == 'M' && std::isdigit(static_cast<unsigned char>(word[3][word[3].size() - 2]))) {
            d.notes.push_back(word[0] + ": " + word[3] + " is read as megaohms");   // in SPICE it would be milli
            word[3] += "EG";
            line = spiceJoin(word);
        }
        if (t[0][0] == 'm' && std::count_if(t.begin(), t.end(), [](const std::string& w) { return w.find('=') == std::string::npos; }) == 5) {   // three nodes: the body on the source
            const std::string source = word[3];
            word.insert(word.begin() + 3, source);
            line = spiceJoin(word);
        }
        std::vector<std::string> nodes = nodesOf(t[0][0] == 'm' ? spiceTokens(spiceLower(line)) : t);
        if (t[0][0] == 'x') checkChip(t, nodes.size(), lib, d);
        out.fastest = std::max(out.fastest, speedOf(low));
        out.elements.emplace_back(t[0], std::move(nodes));
        out.text += line + "\n";
        if (out.elements.size() > kMostElements) {
            d.wrong.push_back("The netlist has more than " + std::to_string(kMostElements) + " parts: make it smaller");
            break;
        }
    }
    for (const std::string& r : refused) d.wrong.push_back("\"" + r + "\" is not allowed: only the element lines and directives that were named");
    for (const std::string& r : ignored) d.notes.push_back("Left out: " + r);
    if (out.elements.empty() && d.wrong.empty()) d.wrong.push_back("The netlist has no parts");
    std::map<std::string, int> uses;
    for (const auto& [id, nodes] : out.elements)
        for (const std::string& n : nodes) uses[n] += id[0] == 'x' ? 2 : 1;   // a chip's pin may be left open
    for (const auto& [n, count] : uses)
        if (count == 1 && n != "0" && std::none_of(d.probes.begin(), d.probes.end(), [&](const DrawProbe& p) { return p.node == n; })) out.loose.push_back("The node " + plain(n, 40) + " is connected to one part only");
    if (!out.elements.empty() && uses.count("0") == 0) d.wrong.push_back("Nothing is connected to ground: call it 0");
    return out;
}
}  // namespace ohm::drawing
