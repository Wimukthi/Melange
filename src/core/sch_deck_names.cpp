// src/core/sch_deck_names.cpp - the names of an imported deck in expressions and analyses; the pins of a subcircuit in
// the order of its symbol.  See sch_deck.h.
#include "sch_deck.h"

#include <algorithm>
#include <sstream>

#include "sim_spice_expand.h"

namespace ohm::deck {

using kicad::Placed;

namespace {

/// An expression with each v(...) and i(...) in it replaced by what `each` makes of it.
template <class F>
std::string eachRead(const std::string& e, F each) {
    std::string out;
    for (size_t p = 0; p < e.size();) {
        const bool call = (e[p] == 'v' || e[p] == 'i') && p + 1 < e.size() && e[p + 1] == '(' && (p == 0 || !spicex::identChar(e[p - 1]));
        const size_t close = call ? e.find(')', p) : std::string::npos;
        if (close == std::string::npos) {
            out += e[p++];
            continue;
        }
        std::vector<std::string> args{ "" };
        for (size_t q = p + 2; q < close; ++q) {
            if (e[q] == ',') args.emplace_back();
            else if (e[q] != ' ') args.back() += e[q];
        }
        out += each(e[p], args);
        p = close + 1;
    }
    return out;
}

std::string readOf(char what, const std::vector<std::string>& args) {
    std::string out = std::string(1, what) + "(";
    for (size_t k = 0; k < args.size(); ++k) out += (k ? "," : "") + args[k];
    return out + ")";
}

}  // namespace

/// The names that expressions and analyses read: the deck's nodes become the drawing's labels, its parts their ids.
void rename(kicad::Design& d, kicad::Parts& parts, const std::map<std::string, int>& nets, const std::map<std::string, size_t>& places, std::vector<Analysis>& analyses) {
    const auto netOf = [&](const std::string& node) { const auto it = nets.find(lower(node)); return it == nets.end() ? -1 : it->second; };
    std::set<int> read;
    const auto see = [&](const std::string& node) {
        const int n = netOf(node);
        if (n < 0) return;
        kicad::Net& net = d.nets[static_cast<size_t>(n)];
        if (!read.insert(n).second || net.ground || !net.names.empty()) return;
        net.names.push_back(node.rfind("nx_", 0) == 0 ? "n" + node.substr(3) : node);
    };
    for (Placed& p : parts.placed) {
        if (p.comp.type != "B") continue;
        p.comp.expr = eachRead(p.comp.expr, [&](char what, const std::vector<std::string>& a) {
            if (what == 'v')
                for (const std::string& n : a) see(n);
            return readOf(what, a);
        });
    }
    for (const Analysis& a : analyses) {
        if (!a.output.empty() && !a.outputCurrent) see(a.output);
        if (!a.outputRef.empty()) see(a.outputRef);
    }
    const std::vector<std::string> labels = kicad::labelNames(d);
    std::set<int> there;
    for (const Placed& p : parts.placed)
        for (const Placed::Use& u : p.pins) there.insert(u.net);
    const auto label = [&](const std::string& node) -> std::string {
        const int n = netOf(node);
        return n < 0 ? node : there.count(n) == 0 ? "0" : labels[static_cast<size_t>(n)];   // "0": all that was on it is left out
    };
    const auto idOf = [&](const std::string& part) {
        const auto it = places.find(lower(part));
        return it != places.end() ? parts.placed[it->second].comp.id : part;
    };
    for (Placed& p : parts.placed) {
        for (std::string& ref : p.comp.refs) ref = idOf(ref);
        if (p.comp.type != "B") continue;
        p.comp.expr = eachRead(p.comp.expr, [&](char what, std::vector<std::string> a) {
            for (std::string& n : a) n = what == 'v' ? label(n) : idOf(n);
            if (what == 'v' && a.size() == 2 && a[1] == "0") a.pop_back();
            return readOf(what, a);
        });
    }
    for (Analysis& a : analyses) {
        a.part = idOf(a.part);
        a.source = idOf(a.source);
        a.step.part = idOf(a.step.part);
        if (a.outputCurrent) a.output = idOf(a.output);
        else if (!a.output.empty()) a.output = label(a.output);
        if (!a.outputRef.empty()) a.outputRef = label(a.outputRef);
    }
    std::set<int> tagged;
    for (const kicad::Tag& t : d.tags) tagged.insert(t.net);
    for (const int n : read) {   // a label in the drawing for each net that is read
        if (d.nets[static_cast<size_t>(n)].ground || !tagged.insert(n).second) continue;
        for (const Placed& p : parts.placed) {
            const auto u = std::find_if(p.pins.begin(), p.pins.end(), [&](const Placed::Use& x) { return x.net == n && x.drawn; });
            if (u == p.pins.end()) continue;
            d.tags.push_back({ p.scope, kicad::Tag::Kind::Local, labels[static_cast<size_t>(n)], u->at, 3, n });
            break;
        }
    }
}

/// The pins of a symbol in the order of Melange's block: the left half of them from top to bottom, then the right half.
std::vector<size_t> sides(const std::vector<std::pair<long long, long long>>& at) {
    std::vector<size_t> all(at.size());
    for (size_t k = 0; k < all.size(); ++k) all[k] = k;
    std::stable_sort(all.begin(), all.end(), [&](size_t a, size_t b) { return at[a] < at[b]; });
    const auto half = all.begin() + static_cast<std::ptrdiff_t>((all.size() + 1) / 2);
    const auto higher = [&](size_t a, size_t b) { return at[a].second < at[b].second; };
    std::stable_sort(all.begin(), half, higher);
    std::stable_sort(half, all.end(), higher);
    return all;
}

std::vector<size_t> amplifier(const kicad::Symbol& s) {
    std::vector<size_t> out;
    if (s.pins.size() != 5) return {};
    for (const char* name : { "in+", "in-", "v+", "v-", "out" })
        for (size_t k = 0; k < 5; ++k)
            if (lower(s.pins[k].name) == name) out.push_back(k);
    return out.size() == 5 ? out : std::vector<size_t>();
}

/// A definition with its pins in another order: the new first one is the old order[0].
Subcircuit reordered(const Subcircuit& s, const std::vector<size_t>& order) {
    Subcircuit out = s;   // drawn as the other program draws it, so a drawing of its own goes
    std::string head;
    std::istringstream in(s.text);
    std::string rest;
    bool done = false;
    for (std::string l; std::getline(in, l);) {
        const std::vector<std::string> t = spiceTokens(spiceTrim(l));
        if (!done && t.size() > 1 && lower(t[0]) == ".subckt") {
            done = true;
            if (t.size() < 2 + s.pins.size()) return s;
            head = t[0] + " " + t[1];
            for (const size_t k : order) head += " " + t[2 + k];
            for (size_t k = 2 + s.pins.size(); k < t.size(); ++k) head += " " + t[k];
            l = head;
        }
        if (!t.empty() && lower(t[0]) == "*.drawing") continue;
        rest += l + "\n";
    }
    out.text = rest;
    for (size_t k = 0; k < order.size(); ++k) out.pins[k] = s.pins[order[k]];
    return out;
}

}  // namespace ohm::deck
