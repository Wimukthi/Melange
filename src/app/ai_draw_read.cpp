// src/app/ai_draw_read.cpp - ai_draw.h: an answer of the AI read.  Its labelled lines say what the circuit is and where to
// look, and what Melange measures there is compared with what the AI expected.
#include "ai_draw_deck.h"

#include "../core/sch_deck.h"
#include "../core/sim_spice.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <set>
#include <sstream>

namespace ohm {

using namespace drawing;

namespace {

constexpr size_t kMostAnswer = 24000, kMostProbes = 4;

/// "TITLE: ..." however it is decorated: its word and what follows; false for any other line.
bool labelled(const std::string& line, std::string& key, std::string& rest) {
    const size_t from = line.find_first_not_of(" \t*-#>`");
    const size_t colon = line.find(':');
    if (from == std::string::npos || colon == std::string::npos || colon < from) return false;
    key.clear();
    for (size_t k = from; k < colon; ++k)
        if (std::isalpha(static_cast<unsigned char>(line[k]))) key += static_cast<char>(std::toupper(static_cast<unsigned char>(line[k])));
        else if (line[k] != '*' && line[k] != ' ') return false;
    rest = line.substr(colon + 1);
    static const std::set<std::string> kKeys{ "TITLE", "ABOUT", "PROBE", "DIV", "NOTE", "SORRY" };
    return kKeys.count(key) != 0;
}

/// The numbers of "0 V to 9 V", "20 mV", "+-5", in order.
std::vector<double> numbersIn(std::string s) {
    replaceAll(s, "\xC2\xB1", " +-");
    replaceAll(s, "+/-", " +-");
    replaceAll(s, "..", " ");
    std::istringstream in(s);
    std::vector<std::string> words;
    for (std::string w; in >> w;) {
        const bool unit = w.size() >= 2 && std::string("munpk").find(w[0]) != std::string::npos && (w[1] == 'V' || w[1] == 'A');
        if (unit && !words.empty() && std::isdigit(static_cast<unsigned char>(words.back().back()))) words.back() += w;
        else words.push_back(w);
    }
    std::vector<double> out;
    for (const std::string& w : words) {
        double v = 0;
        if (starts(w, "+-") && spiceNumber(w.substr(2), v)) out.push_back(-v), out.push_back(v);
        else if (spiceNumber(w, v) && std::isfinite(v)) out.push_back(v);
    }
    return out;
}

void readProbe(const std::string& rest, AiDrawing& d) {
    std::string s = plain(rest, 200);
    DrawProbe p;
    std::istringstream in(s);
    if (!(in >> p.node)) return;
    p.node = spiceLower(p.node);
    if (p.node.size() > 3 && p.node[1] == '(' && p.node.find(')') != std::string::npos) {
        p.current = p.node[0] == 'i';
        p.node = p.node.substr(2, p.node.find(')') - 2);
    }
    while (!p.node.empty() && (p.node.back() == ',' || p.node.back() == ';')) p.node.pop_back();
    if (p.node.empty() || p.node == "0" || p.node == "gnd" || d.probes.size() >= kMostProbes) return;
    for (const DrawProbe& q : d.probes)
        if (q.node == p.node && q.current == p.current) return;
    std::string more;
    std::getline(in, more);
    const std::string low = spiceLower(more);
    p.way = low.find("mov") != std::string::npos ? 1 : low.find("stead") != std::string::npos || low.find("const") != std::string::npos ? 2 : 0;
    const std::vector<double> v = numbersIn(more);
    if (p.way == 1 && v.size() >= 2) p.ranged = true, p.lo = std::min(v[0], v[1]), p.hi = std::max(v[0], v[1]);
    if (p.way == 2 && !v.empty()) p.ranged = true, p.lo = p.hi = v[0];
    d.probes.push_back(p);
}

double division(const std::string& text) {   // "100m", "5 us", "2 ms/div"
    std::string s = text.substr(0, text.find('/'));
    std::erase(s, ' ');
    double v = 0;
    if (!spiceNumber(plain(s, 40), v) || !(v > 0)) return 0;
    v = std::clamp(v, 1e-7, 1.0);
    const double ten = std::pow(10, std::floor(std::log10(v) + 1e-9)), m = v / ten;
    return std::min(ten * (m < 1.5 ? 1 : m < 3.5 ? 2 : m < 7.5 ? 5 : 10), 1.0);
}

/// Where a node is in the drawing: at its label, or at a pin on it.
bool placeOf(const Schematic& s, const Deck& deck, const std::string& node, Pt& at) {
    for (const Part& q : s.parts)
        if (q.type == Part::Type::Label && spiceLower(q.comp.expr) == node) return at = q.pos, true;
    for (const auto& [id, nodes] : deck.elements)
        for (size_t k = 0; k < nodes.size(); ++k) {
            if (nodes[k] != node || id[0] == 's') continue;
            for (const Part& q : s.parts) {
                const std::vector<Pt> pins = q.type == Part::Type::Component && spiceLower(q.comp.id) == id ? pinPositions(q) : std::vector<Pt>{};
                if (k < pins.size()) return at = pins[k], true;
            }
        }
    return false;
}

void setProbes(AiDrawing& d, const Deck& deck) {
    Schematic& s = d.sheet;
    std::vector<Part> made;
    for (DrawProbe& p : d.probes) {
        Part q;
        q.type = Part::Type::Probe;
        bool there = false;
        if (p.current) {
            for (const Part& of : s.parts)
                if (of.type == Part::Type::Component && spiceLower(of.comp.id) == p.node) q.comp.model = of.comp.id, q.pos = { of.pos.x + 2, of.pos.y - 3 }, there = true;
        } else {
            there = placeOf(s, deck, p.node, q.pos);
        }
        if (!there) {
            d.wrong.push_back("PROBE: there is no " + std::string(p.current ? "part " : "node ") + plain(p.node, 40) + " in the circuit");
            continue;
        }
        p.id = q.comp.id = "P" + std::to_string(made.size() + 1);
        made.push_back(q);
    }
    std::erase_if(d.probes, [](const DrawProbe& p) { return p.id.empty(); });
    if (made.empty()) return;   // the importer's own
    std::erase_if(s.parts, [](const Part& q) { return q.type == Part::Type::Probe; });
    for (Part& q : made) {
        while (std::any_of(s.parts.begin(), s.parts.end(), [&](const Part& o) { return o.comp.id == q.comp.id; })) q.comp.id += "_";
        for (DrawProbe& p : d.probes)
            if (q.comp.id.rfind(p.id + "_", 0) == 0) p.id = q.comp.id;
        s.parts.push_back(q);
    }
}

void drawNetlist(const std::string& netlist, double div, const Library& lib, AiDrawing& d) {
    const Deck deck = screened(netlist, lib, d);
    if (!d.wrong.empty()) return;
    if (div > 0 && deck.fastest * div > 5000) {   // no step that shows the one can follow the other
        d.wrong.push_back("A source with " + formatValue(deck.fastest) + "Hz cannot be seen with DIV " + formatValue(div) + "s: choose a shorter DIV, or a slower source");
        return;
    }
    d.wrong = deck.loose;
    try {
        KicadImport k = importNetlistText("* " + d.title + "\n" + deck.text + ".end\n", "", d.title.empty() ? "Drawn by the AI" : d.title, lib);
        d.sheet = std::move(k.schematic);
        d.parts = k.parts;
        for (const std::string& n : k.notes) {
            const bool fine = starts(n, "Taken from") || starts(n, "No model is known") || starts(n, "The transient analysis") || starts(n, "Not taken over");
            (fine ? d.notes : d.wrong).push_back(plain(n, 300));
        }
    } catch (const std::exception& e) {
        d.wrong.push_back(std::string("The netlist cannot be read: ") + plain(e.what(), 300));
        return;
    }
    Schematic& s = d.sheet;
    s.title = d.title.empty() ? s.title : d.title;
    s.description = d.about;
    setProbes(d, deck);
    tidyDrawing(s, d.probes);
    plainNames(s, s.description);
    d.about = s.description;
    if (div > 0) s.secondsPerDiv = div;
    s.dt = s.secondsPerDiv / 500;
    if (deck.fastest > 0) s.dt = std::max(std::min(s.dt, 0.01 / deck.fastest), s.secondsPerDiv / 20000);
    d.drawn = true;
}

std::string unitText(double v, const DrawProbe& p) { return spaced(formatValue(v, p.current ? "A" : "V")); }

}  // namespace

AiDrawing readDrawing(const std::string& answer, const Library& lib) {
    AiDrawing d;
    d.answer = answer.substr(0, kMostAnswer);
    std::vector<std::string> blocks;
    std::string key, rest, loose;
    double div = 0;
    bool in = false, about = false;
    std::istringstream lines(d.answer);
    for (std::string line; std::getline(lines, line);) {
        const size_t mark = line.find("```");
        if (mark != std::string::npos && line.find_first_not_of(" \t") == mark) {
            in = !in;
            about = false;
            if (in) blocks.emplace_back();
            continue;
        }
        if (labelled(line, key, rest)) {
            about = key == "ABOUT" && !in;
            if (key == "TITLE") d.title = plain(rest, 100);
            else if (key == "ABOUT") d.about = plain(rest, 700);
            else if (key == "PROBE") readProbe(rest, d);
            else if (key == "DIV") div = division(rest);
            else if (key == "SORRY") d.sorry = plain(rest, 400);
            else if (d.notes.size() < 6 && !plain(rest, 300).empty()) d.notes.push_back(plain(rest, 300));
        } else if (in) {
            blocks.back() += line + "\n";
        } else if (about && !plain(line, 700).empty()) {   // it goes on
            d.about = plain(d.about + " " + line, 700);
        }
    }
    if (answer.size() > kMostAnswer) d.wrong.push_back("The answer is far too long");
    const auto longest = std::max_element(blocks.begin(), blocks.end(), [](const std::string& a, const std::string& b) { return a.size() < b.size(); });
    if (longest == blocks.end()) {
        if (d.sorry.empty()) d.wrong.push_back("There is no netlist in a code block in the answer");
        return d;
    }
    d.sorry.clear();
    drawNetlist(*longest, div, lib, d);
    return d;
}

void judgeDrawing(AiDrawing& d, const AiTrial& t) {
    d.runs = t.error.empty();
    if (!d.runs) {
        d.wrong.push_back("It does not run: " + plain(t.error, 300));
        return;
    }
    for (const std::string& w : t.warnings)
        if (d.notes.size() < 12) d.notes.push_back(plain(w, 200));
    for (const AiReading& r : t.readings) {
        const auto p = std::find_if(d.probes.begin(), d.probes.end(), [&](const DrawProbe& q) { return q.id == r.probe; });
        AiReading named = r;
        if (p != d.probes.end() && !p->current) named.probe += " at " + p->node;
        const std::string says = aiReadingText(named);
        d.readings.push_back(says);
        if (p == d.probes.end()) continue;
        const double span = r.m.max - r.m.min, big = std::max(std::abs(r.m.max), std::abs(r.m.min)), least = p->current ? 1e-9 : 1e-6;
        const bool still = span <= std::max(0.002 * big, least);
        if (p->way == 1 && still) {
            d.wrong.push_back("It should move but does not: " + says);
        } else if (p->way == 1 && p->ranged && p->hi > p->lo) {
            const double want = p->hi - p->lo, off = std::abs((r.m.max + r.m.min) / 2 - (p->hi + p->lo) / 2);
            const bool ripple = want < 0.3 * std::max(std::abs(p->hi), std::abs(p->lo));   // on a supply: less of it is no fault
            if (ripple ? r.m.max > p->hi + want || r.m.min < p->lo - want : span < 0.3 * want || span > 3.3 * want || off > std::max(0.7 * want, 0.25 * std::max(std::abs(p->hi), std::abs(p->lo))))
                d.wrong.push_back(says + "; expected were " + unitText(p->lo, *p) + " to " + unitText(p->hi, *p));
        } else if (p->way == 2 && p->ranged) {
            if (std::abs(r.m.mean - p->lo) > 0.08 * std::abs(p->lo) + (p->current ? 1e-6 : 0.1) || span > 0.12 * std::abs(p->lo) + (p->current ? 1e-6 : 0.1))
                d.wrong.push_back(says + "; expected was a steady " + unitText(p->lo, *p));
        }
    }
    if (t.readings.empty()) d.wrong.push_back("There is no probe: add a PROBE line");
}

}  // namespace ohm
