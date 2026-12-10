// src/core/sim_spice.cpp - readSpice: the SPICE netlist reader of spice.h.  One pass over the
// logical lines (continuations joined, comments removed, lower case), then the model lines are
// resolved and the sources of the .dc and .ac lines checked, so that the order of the lines does
// not matter.  The element and dot lines are parsed in sim_spice_elements.cpp and
// sim_spice_dot.cpp; the parsing helpers are here.
#include "sim_spice.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <utility>
#include <vector>

namespace ohm {

std::string spiceLower(const std::string& s) {
    std::string r = s;
    for (char& c : r) c = (c >= 'A' && c <= 'Z') ? static_cast<char>(c + 32) : c;
    return r;
}

std::string spiceTrim(const std::string& s) {
    size_t b = 0, e = s.size();
    while (b < e && (s[b] == ' ' || s[b] == '\t')) ++b;
    while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t')) --e;
    return s.substr(b, e - b);
}

bool spiceStartsWith(const std::string& s, const std::string& p) {
    return s.size() >= p.size() && s.compare(0, p.size(), p) == 0;
}

namespace {

/// The plain number in `s`, or false: strtod decides, and an exponent that overflows is no number.
bool readPlain(const std::string& s, double& out) {
    if (s.empty()) return false;
    const char* begin = s.c_str();
    char* stop = nullptr;
    errno = 0;
    const double v = std::strtod(begin, &stop);
    if (static_cast<size_t>(stop - begin) != s.size() || errno == ERANGE) return false;
    out = v;
    return true;
}

}  // namespace

bool spiceNumber(const std::string& word, double& out) {
    size_t pos = 0;
    if (pos < word.size() && (word[pos] == '+' || word[pos] == '-')) ++pos;
    size_t digits = 0;
    while (pos < word.size() && std::isdigit(static_cast<unsigned char>(word[pos]))) {
        ++pos;
        ++digits;
    }
    while (pos < word.size() && word[pos] == '.') {
        ++pos;
        while (pos < word.size() && std::isdigit(static_cast<unsigned char>(word[pos]))) {
            ++pos;
            ++digits;
        }
    }
    if (digits == 0) return false;
    std::string mantissa = word.substr(0, pos);
    if (pos < word.size() && (word[pos] == 'e' || word[pos] == 'E')) {
        size_t q = pos + 1;
        if (q < word.size() && (word[q] == '+' || word[q] == '-')) ++q;
        if (q < word.size() && std::isdigit(static_cast<unsigned char>(word[q]))) {
            while (q < word.size() && std::isdigit(static_cast<unsigned char>(word[q]))) ++q;
            mantissa += word.substr(pos, q - pos);
            pos = q;
        }
    }
    double scale = 1;
    if (pos < word.size()) {
        static const struct {
            const char* text;
            double mult;
        } kSuffix[] = {{"mil", 25.4e-6}, {"meg", 1e6}, {"k", 1e3}, {"m", 1e-3}, {"g", 1e9},
                       {"t", 1e12},      {"u", 1e-6},  {"n", 1e-9}, {"p", 1e-12}, {"f", 1e-15}};
        const std::string rest = spiceLower(word.substr(pos));
        for (const auto& sf : kSuffix) {
            const size_t len = std::strlen(sf.text);
            if (rest.size() >= len && rest.compare(0, len, sf.text) == 0) {
                scale = sf.mult;
                break;
            }
        }
    }
    double v = 0;
    if (!readPlain(mantissa, v)) return false;
    out = v * scale;
    return true;
}

bool spiceParenContents(const std::string& tok, std::vector<std::string>& out) {
    const size_t open = tok.find('(');
    const size_t close = tok.rfind(')');
    if (open == std::string::npos || close == std::string::npos || close < open) return false;
    out.clear();
    std::string cur;
    for (size_t k = open + 1; k < close; ++k) {
        if (tok[k] == ' ' || tok[k] == '\t') {
            if (!cur.empty()) {
                out.push_back(cur);
                cur.clear();
            }
        } else {
            cur += tok[k];
        }
    }
    if (!cur.empty()) out.push_back(cur);
    return true;
}

// -------------------------------------------------------------------------------- the builder

void SpiceDeckBuilder::fail(int line, const std::string& what) {
    throw CircuitError("line " + std::to_string(line) + ": " + what);
}

double SpiceDeckBuilder::number(const std::string& tok, int line, const std::string& who) {
    double v = 0;
    if (!spiceNumber(tok, v)) fail(line, who + ": " + tok + " is not a number");
    return v;
}

size_t SpiceDeckBuilder::addComponent(Component comp, int line) {
    if (std::find(ids.begin(), ids.end(), comp.id) != ids.end()) fail(line, "two parts named " + comp.id);
    ids.push_back(comp.id);
    compLines.push_back(line);
    deck.circuit.components.push_back(std::move(comp));
    return deck.circuit.components.size() - 1;
}

namespace {

/// Sets the component's parameter `to` from the model's `from`, when the model has it.
void setModelParam(const SpiceDeckBuilder::ModelDef& md, const char* from, const char* to, Component& comp) {
    const auto it = md.params.find(from);
    if (it != md.params.end()) comp.set(to, it->second);
}

}  // namespace

SpiceDeck SpiceDeckBuilder::finish() {
    if (deck.circuit.components.empty() && deck.analyses.empty()) fail(1, "the deck is empty");

    // The models are resolved now, so that the order of the lines does not matter.
    for (const Pending& pe : pending) {
        Component& comp = deck.circuit.components[pe.comp];
        const auto mit = models.find(pe.model);
        if (mit == models.end()) fail(pe.line, comp.id + " names no model " + pe.model);
        const ModelDef& md = mit->second;
        comp.set("tnom", md.params.count("tnom") ? md.params.at("tnom") : tnom);   // every semiconductor has TNOM
        if (pe.letter == 'd') {
            if (md.type != "d") fail(pe.line, comp.id + ": the model " + pe.model + " is not a diode");
            for (const char* key : { "is", "n", "rs", "cjo", "vj", "m", "fc", "tt", "bv", "ibv", "eg", "xti" }) setModelParam(md, key, key, comp);
            setModelParam(md, "cj0", "cjo", comp);   // SPICE's other spelling
        } else if (pe.letter == 'j') {
            if (md.type != "njf" && md.type != "pjf") fail(pe.line, comp.id + ": the model " + pe.model + " is not a JFET");
            comp.type = md.type == "pjf" ? "PJFET" : "NJFET";
            for (const char* key : { "vto", "beta", "lambda", "b", "rd", "rs", "cgs", "cgd", "pb", "is", "n", "fc", "vtotc", "betatce" })
                setModelParam(md, key, key, comp);
        } else if (pe.letter == 'q') {
            if (md.type != "npn" && md.type != "pnp")
                fail(pe.line, comp.id + ": the model " + pe.model + " is not a transistor");
            comp.type = md.type == "pnp" ? "PNP" : "NPN";
            setModelParam(md, "bf", "beta", comp);
            setModelParam(md, "br", "betaR", comp);
            for (const char* key : { "is", "nf", "nr", "vaf", "var", "ikf", "ikr", "ise", "ne", "isc", "nc", "rb", "rbm", "irb", "re",
                                     "rc", "cje", "vje", "mje", "cjc", "vjc", "mjc", "fc", "tf", "xtf", "vtf", "itf", "tr", "eg", "xti", "xtb" })
                setModelParam(md, key, key, comp);
            // SPICE's other spellings
            for (const auto& [from, to] : { std::pair<const char*, const char*>{ "va", "vaf" }, { "vb", "var" }, { "ik", "ikf" },
                                            { "pe", "vje" }, { "me", "mje" }, { "pc", "vjc" }, { "mc", "mjc" } })
                setModelParam(md, from, to, comp);
        } else {
            if (md.type != "nmos" && md.type != "pmos") fail(pe.line, comp.id + ": the model " + pe.model + " is not a MOSFET");
            const auto level = md.params.find("level");
            if (level != md.params.end() && level->second != 1)
                fail(pe.line, comp.id + ": MOS level " + std::to_string(static_cast<int>(level->second)) + " is not supported yet");
            const bool p = md.type == "pmos";
            comp.type = comp.nodes.size() == 4 ? (p ? "PMOS4" : "NMOS4") : (p ? "PMOS" : "NMOS");
            setModelParam(md, "vto", "vth", comp);
            if (md.params.count("vto") == 0) comp.set("vth", 0);   // SPICE's default
            for (const char* key : { "lambda", "gamma", "phi", "rd", "rs", "is", "cbd", "cbs", "pb", "cj", "mj", "cjsw", "mjsw",
                                     "fc", "cgso", "cgdo", "cgbo", "tox", "ld" })
                setModelParam(md, key, key, comp);
            // KP: given, or from U0 and TOX, or SPICE's 2e-5
            const auto kp = md.params.find("kp"), tox = md.params.find("tox"), u0 = md.params.find("u0");
            if (kp != md.params.end()) comp.set("kp", kp->second);
            else if (tox != md.params.end()) comp.set("kp", (u0 != md.params.end() ? u0->second : 600.0) * 1e-4 * 3.9 * 8.854214871e-12 / tox->second);
            else comp.set("kp", 2e-5);
            for (const auto& [key, value] : pe.inst) comp.set(key, value);
        }
    }

    for (Analysis& an : deck.analyses)
        if (an.type == Analysis::Type::Tran) an.gear = gear;
    // The sources of the .dc and .ac lines, now that every part is known.
    for (const SrcRef& sr : srcRefs) {
        Analysis& an = deck.analyses[sr.analysis];
        if (sr.needAc) {
            if (acSource.empty()) fail(sr.line, ".ac has no source with AC");
            an.source = acSource;
        } else {
            const auto it = std::find_if(deck.circuit.components.begin(), deck.circuit.components.end(),
                                         [&an](const Component& comp) { return comp.id == an.part; });
            if (it == deck.circuit.components.end()) fail(sr.line, ".dc " + an.part + " is not a part");
            if (it->type != "V" && it->type != "I") fail(sr.line, ".dc " + an.part + " is not a source");
        }
    }

    for (size_t k = 0; k < deck.circuit.components.size(); ++k) {
        const std::string error = checkComponent(deck.circuit.components[k]);
        if (!error.empty()) fail(compLines[k], error);
    }
    return deck;
}

// -------------------------------------------------------------------------------- readSpice

SpiceDeck readSpice(const std::string& text) {
    // The physical lines.
    std::vector<std::string> raw;
    {
        size_t start = 0;
        for (;;) {
            const size_t nl = text.find('\n', start);
            if (nl == std::string::npos) {
                raw.push_back(text.substr(start));
                break;
            }
            raw.push_back(text.substr(start, nl - start));
            start = nl + 1;
        }
    }

    // The logical lines: the first non-blank non-comment line is the title; '*' comments, blank
    // lines and the .control block go away; '+' continues the line before.
    SpiceDeckBuilder b;
    std::string title;
    bool titleDone = false;
    bool inControl = false;
    std::vector<SpiceLogical> logical;
    for (size_t i = 0; i < raw.size(); ++i) {
        std::string ln = raw[i];
        if (!ln.empty() && ln.back() == '\r') ln.pop_back();
        const size_t semi = ln.find(';');
        if (semi != std::string::npos) ln.erase(semi);
        ln = spiceTrim(ln);
        if (ln.empty()) continue;
        if (ln[0] == '*') continue;
        if (inControl) {
            if (spiceStartsWith(spiceLower(ln), ".endc")) inControl = false;
            continue;
        }
        if (spiceStartsWith(spiceLower(ln), ".control")) {
            inControl = true;
            continue;
        }
        if (!titleDone) {
            titleDone = true;
            title = ln;
            continue;
        }
        if (ln[0] == '+' && !logical.empty()) {
            logical.back().text += " " + ln.substr(1);
            continue;
        }
        if (ln[0] == '+') continue;  // a stray continuation
        logical.push_back({ static_cast<int>(i) + 1, ln });
    }
    b.deck.title = title;

    for (const SpiceLogical& lg : logical) {
        const std::string low = spiceLower(lg.text);
        // The tokens; a parenthesised group ("sin(...)", "npn(...)") stays one token.
        std::vector<std::string> tokens;
        {
            int depth = 0;
            std::string cur;
            for (char ch : low) {
                if ((ch == ' ' || ch == '\t') && depth == 0) {
                    if (!cur.empty()) {
                        tokens.push_back(cur);
                        cur.clear();
                    }
                } else {
                    if (ch == '(') ++depth;
                    else if (ch == ')') {
                        if (depth > 0) --depth;
                    }
                    cur += ch;
                }
            }
            if (!cur.empty()) tokens.push_back(cur);
        }
        if (tokens.empty()) continue;
        if (tokens[0][0] == '.') {
            if (spiceDotLine(b, tokens, lg.number)) break;
        } else {
            spiceElement(b, tokens, lg.number);
        }
    }
    return b.finish();
}

}  // namespace ohm