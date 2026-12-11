// src/core/sch_deck.cpp - the deck of an imported drawing or netlist: its directives and element lines, read with the SPICE
// reader; a line that it refuses is made simpler or left out, and noted.  See sch_deck.h.
#include "sch_deck.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

#include "sim_spice.h"
#include "sim_spice_expand.h"

namespace ohm::deck {

int Reader::net(const std::string& rawName) {
    const std::string name = lower(rawName) == "gnd" ? "0" : lower(rawName);
    const auto [it, fresh] = nets_.try_emplace(name, static_cast<int>(d.nets.size()));
    if (fresh) {
        kicad::Net n;
        n.ground = name == "0";
        const bool plain = name[0] == 'n' && name.size() > 1 && std::all_of(name.begin() + 1, name.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
        if (named && !n.ground && !plain && name.size() > 1 && std::isalpha(static_cast<unsigned char>(name[0]))) n.names.push_back(rawName);
        d.nets.push_back(std::move(n));
    }
    return it->second;
}

namespace {

/// The expression in {a} or 'a', or the text itself.
std::string bare(const std::string& v) {
    return v.size() >= 2 && (v.front() == '{' || v.front() == '\'') ? v.substr(1, v.size() - 2) : v;
}
/// {a} around a value that is no plain number.
std::string braced(const std::string& v) {
    double x = 0;
    return spiceNumber(v, x) ? spiceFmt(x) : "{" + bare(v) + "}";
}

/// .tran T, or .tran step T start most: what Melange takes; "" when it has no time.  `late`: LTspice saves it from a later time on.
std::string tranLine(const std::vector<std::string>& t, bool& late) {
    std::vector<std::string> v;
    bool uic = false;
    for (size_t k = 1; k < t.size(); ++k) {
        if (t[k] == "uic" || t[k] == "startup") uic = true;
        else if (t[k] != "steady" && t[k] != "nodiscard" && t[k] != "step") v.push_back(t[k]);
    }
    if (v.empty()) return {};
    const std::string stop = v.size() == 1 ? v[0] : v[1];
    double step = 0, end = 0, start = 0;
    std::string every = "{(" + bare(stop) + ")/1000}";
    if (spiceNumber(stop, end)) every = spiceFmt(end / 1000);
    if (v.size() > 1 && spiceNumber(v[0], step) && step > 0 && end / step < 2e5 && end / step > 50) every = spiceFmt(step);
    late = v.size() > 2 && (!spiceNumber(v[2], start) || start > 0);
    const bool most = v.size() > 3 && !(spiceNumber(v[3], start) && start <= 0);
    return ".tran " + every + " " + braced(stop) + (most ? " 0 " + braced(v[3]) : std::string()) + (uic ? " uic" : "");
}

/// A value like 4k7, as LTspice allows: 4.7k.
std::string pointed(const std::string& s) {
    size_t k = 0;
    while (k < s.size() && std::isdigit(static_cast<unsigned char>(s[k]))) ++k;
    if (k == 0 || k + 1 >= s.size() || !std::isdigit(static_cast<unsigned char>(s[k + 1]))) return s;
    size_t e = k + 1;
    while (e < s.size() && std::isdigit(static_cast<unsigned char>(s[e]))) ++e;
    const char c = s[k];
    if (e != s.size() || std::string("rkmunpfgt").find(c) == std::string::npos) return s;
    return s.substr(0, k) + "." + s.substr(k + 1) + (c == 'r' ? "" : std::string(1, c));
}

/// An element line with what LTspice writes otherwise; `t` in lower case.
std::string tidied(std::vector<std::string> t) {
    if (t.size() < 4) return spiceJoin(t);
    const char letter = t[0][0];
    const std::string rest = spiceJoin(t, 3);
    if ((letter == 'r' || letter == 'b') && rest.rfind("r=", 0) == 0)   // a resistance that is an expression
        return (letter == 'r' ? "b_" : "") + t[0] + " " + t[1] + " " + t[2] + " i=v(" + t[1] + "," + t[2] + ")/(" + rest.substr(2) + ")";
    if (letter == 'r' || letter == 'c' || letter == 'l') {
        if (t[3].size() > 2 && t[3][0] == letter && t[3][1] == '=') t[3] = t[3].substr(2);
        t[3] = pointed(t[3]);
        double v = 0;
        if (letter == 'r' && spiceNumber(t[3], v) && v == 0) t[3] = "1e-6";
    }
    return spiceJoin(t);
}

}  // namespace

void Reader::directive(const std::string& text, int scope, kicad::At at) {
    for (const SpiceLogical& l : spiceLogicalLines(text, nullptr)) {
        const std::string low = spiceTrim(lower(l.text));
        const std::vector<std::string> t = spiceTokens(low);
        if (t.empty()) continue;
        if (t[0] == ".subckt") ++depth_;
        if (depth_ > 0) {
            defs_.text += l.text + "\n";
            if (t[0] == ".ends") --depth_;
            continue;
        }
        if (t[0][0] != '.') {
            if (!std::isalpha(static_cast<unsigned char>(t[0][0]))) continue;
            Item item;
            item.line = spiceTrim(l.text);
            item.ref = spiceTokens(item.line)[0];
            item.symbol.ref = item.ref;
            item.symbol.scope = scope;
            item.symbol.at = at;
            if (t[0][0] == 'k' && t.size() > 4 && t[3].find('=') == std::string::npos) {   // more than two inductors: each pair
                for (size_t a = 1; a + 1 < t.size(); ++a)
                    for (size_t b = a + 1; b + 1 < t.size(); ++b) {
                        Item pair = item;
                        pair.ref += "_" + std::to_string(a) + std::to_string(b);
                        pair.line = pair.ref + " " + t[a] + " " + t[b] + " " + t.back();
                        items_.push_back(std::move(pair));
                    }
                continue;
            }
            items_.push_back(std::move(item));
        } else if (t[0] == ".lib" || t[0] == ".inc" || t[0] == ".include") {
            std::string f = spiceTrim(spiceTrim(l.text).substr(t[0].size()));
            if (f.size() >= 2 && (f[0] == '"' || f[0] == '\'')) f = f.substr(1, f.find(f[0], 1) - 1);
            defs_.files.push_back(f);
        } else if (t[0] == ".model") {
            std::vector<std::string> ignored;
            const std::string tidy = spiceTidyModel(spiceTrim(l.text), ignored);
            lines_.push_back(tidy);
            defs_.text += tidy + "\n";
        } else if (t[0] == ".param" || t[0] == ".params") {
            for (const std::string& w : spicex::spiceParamWords(low)) {
                lines_.push_back(".param " + w);
                defs_.text += lines_.back() + "\n";
            }
        } else if (t[0] == ".tran") {
            bool late = false;
            const std::string line = tranLine(t, late);
            if (!line.empty()) lines_.push_back(line);
            if (late) notes.push_back("The transient analysis is shown from its start (" + low + ")");
        } else if (t[0] == ".step") {
            size_t k = 1;
            while (k < t.size() && (t[k] == "dec" || t[k] == "oct" || t[k] == "lin")) ++k;
            if (k + 2 < t.size() && t[k] == "param") stepped_[t[k + 1]] = t[k + 2] == "list" && k + 3 < t.size() ? t[k + 3] : t[k + 2];
            else notes.push_back("One point of it is drawn: " + low);
        } else if (t[0] == ".ac" || t[0] == ".dc" || t[0] == ".op" || t[0] == ".noise" || t[0] == ".tf") {
            lines_.push_back(low);
        } else if (t[0] == ".temp") {
            if (t.size() == 2) lines_.push_back(low);
        } else if (t[0] == ".options" || t[0] == ".option") {
            if (low.find("gear") != std::string::npos) lines_.push_back(".options method=gear");
        } else {
            static const std::set<std::string> kQuiet = { ".end", ".ends", ".save", ".probe", ".plot", ".print", ".backanno", ".wave", ".four", ".fourier", ".global", ".width", ".title", ".endl", "." };
            if (kQuiet.count(t[0]) == 0) ignored_.insert(t[0]);
        }
    }
}

/// The model that every D, Q, J and M line names: the deck's own, one of its files', LTspice's, Melange's, or a plain one.
void Reader::modelLines(std::vector<Line>& lines) {
    std::set<std::string> have;
    for (const std::string& l : lines_) {
        const std::vector<std::string> t = spiceTokens(lower(l));
        if (t.size() > 1 && t[0] == ".model") have.insert(t[1]);
    }
    for (Item& item : items_) {
        const std::vector<std::string> t = spiceTokens(spiceTightEquals(lower(item.line)));
        const char letter = t.empty() ? ' ' : t[0][0];
        if (std::string("dqjmsw").find(letter) == std::string::npos) continue;
        size_t at = item.pins.size() + 1;
        if (item.pins.empty()) {   // a line without a symbol
            const auto word = [&](size_t k) { return k < t.size() && t[k].find('=') == std::string::npos && std::isalpha(static_cast<unsigned char>(t[k][0])); };
            at = letter == 'd' ? 3 : letter == 's' ? 5 : 4;
            if (letter == 'm' && t.size() > 5 && t[5].find('=') == std::string::npos) at = 5;
            if (letter == 'q' && have.count(t.size() > 4 ? t[4] : "") == 0 && word(5) && t[5] != "off") at = 5;
        }
        if (at >= t.size()) continue;
        const std::string name = t[at];
        if (letter == 'm' && item.pins.size() == 3)   // the body on the source
            item.line = t[0] + " " + t[1] + " " + t[2] + " " + t[3] + " " + t[3] + " " + spiceJoin(t, 4);
        if (have.count(name) != 0) continue;
        std::string line = defs_.model(name);
        if (line.empty() && letter != 's' && letter != 'w') line = ltspiceModel(name);
        if (!line.empty()) {
            std::vector<std::string> ignored;
            line = spiceTidyModel(line, ignored);
            models_[name] = spiceTokens(line)[1];
            lines.push_back({ line });
            have.insert(name);
            continue;
        }
        if (letter == 's' || letter == 'w') continue;
        const std::string symbol = lower(item.symbol.lib) + " " + name;
        const bool p = symbol.find("pnp") != std::string::npos || symbol.find("pmos") != std::string::npos || symbol.find("pjf") != std::string::npos;
        const char* type = letter == 'd' ? "D" : letter == 'q' ? (p ? "PNP" : "NPN") : letter == 'j' ? (p ? "PJF" : "NJF") : (p ? "PMOS" : "NMOS");
        std::string model = ".model " + name + " " + type;
        static const std::set<std::string> kPlain = { "d", "npn", "pnp", "nmos", "pmos", "njf", "pjf" };
        if (kPlain.count(name) == 0) {
            const LibraryModel* m = lib.model(name);
            const bool fits = m != nullptr && (m->type == "D") == (letter == 'd') && (m->type == "NPN" || m->type == "PNP") == (letter == 'q') && (m->type == "NJFET" || m->type == "PJFET") == (letter == 'j');
            if (fits) bound_[name] = *m;
            else generic_.insert(name);
        } else if (letter == 'm') {
            model += "(VTO=0 KP=20u)";   // LTspice's plain one
        }
        lines.push_back({ model });
        have.insert(name);
    }
}

std::vector<Reader::Line> Reader::deckLines() {
    std::vector<Line> lines{ { "deck" }, { "rmelange0 melange0 0 1" } };   // an empty deck is an error: one part that is always there
    std::set<std::string> set;
    for (const std::string& l : lines_) {
        if (l.rfind(".param ", 0) == 0) set.insert(l.substr(7, l.find('=') - 7));
        lines.push_back({ l });
    }
    std::vector<std::string> stepped;
    for (const auto& [name, value] : stepped_) {
        if (set.count(name) == 0) lines.push_back({ ".param " + name + "=" + value });
        stepped.push_back(name + (set.count(name) == 0 ? " = " + value : ""));
    }
    if (!stepped.empty()) notes.push_back("LTspice steps " + kicad::listed(stepped, 8) + "; one value of it is drawn");
    modelLines(lines);
    for (size_t before = SIZE_MAX; before != params_.size();) {   // the parameters' values, for the subcircuits; one may use a later one
        before = params_.size();
        for (const Line& l : lines) {
            const size_t eq = l.text.find('=');
            if (l.text.rfind(".param ", 0) != 0 || eq == std::string::npos) continue;
            try {
                params_[l.text.substr(7, eq - 7)] = spicex::evalConst(bare(l.text.substr(eq + 1)), params_, 0);
            } catch (const CircuitError&) {}
        }
    }
    std::map<std::string, std::string> deckNames;   // a part's name in the drawing -> in the deck: an inductor called T1 is L_T1
    for (const Item& i : items_) {
        const std::vector<std::string> t = spiceTokens(lower(i.line));
        if (!t.empty() && t[0] != lower(i.ref)) deckNames[lower(i.ref)] = t[0];
    }
    for (size_t k = 0; k < items_.size(); ++k) {
        std::string plain;   // an ohm sign or so goes
        for (char c : lower(items_[k].line))
            if (static_cast<unsigned char>(c) < 128) plain += c;
        std::vector<std::string> t = spiceTokens(spiceTightEquals(plain));
        if (!t.empty() && t[0][0] == 'k')
            for (size_t j = 1; j < t.size(); ++j)
                if (const auto it = deckNames.find(t[j]); it != deckNames.end()) t[j] = it->second;
        if (!t.empty() && t[0][0] != 'x' && t[0][0] != 'a') lines.push_back({ tidied(t), k });   // those two are not for the reader
    }
    return lines;
}

/// A line that the reader refuses: simpler, or gone.
void Reader::refuse(Line& l, const std::string& why) {
    const std::vector<std::string> t = spiceTokens(l.text);
    if (l.item == SIZE_MAX) {
        if (t.size() > 2 && lower(t[0]) == ".model" && l.weak++ == 0) {
            notes.push_back("The model " + t[1] + " is taken without its values: " + why);
            l.text = ".model " + t[1] + " " + t[2].substr(0, t[2].find('('));
            return;
        }
        notes.push_back("Left out: " + l.text + " (" + why + ")");
        l.text = "*";
        return;
    }
    const Item& item = items_[l.item];
    if ((t[0][0] == 'v' || t[0][0] == 'i') && t.size() > 3 && l.weak < 2) {
        const auto ac = std::find(t.begin() + 3, t.end(), "ac");
        double dc = 0;
        if (l.weak++ == 0 && ac != t.end()) {
            l.text = spiceJoin(std::vector<std::string>(t.begin(), ac)) + (ac == t.begin() + 3 ? " 0" : "");
            return;
        }
        l.weak = 2;
        const std::string value = spiceNumber(t[3], dc) ? spiceFmt(dc) : "0";
        l.text = t[0] + " " + t[1] + " " + t[2] + " " + value;
        notes.push_back(item.ref + " is a steady source of " + value + " now: " + why);
        return;
    }
    left_.push_back(item.ref + " (" + why + ")");
    l.text = "*";
}

}  // namespace ohm::deck
