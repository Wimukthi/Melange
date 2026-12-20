// src/core/sim_real.cpp - real parts (real.h): reading the kinds, evaluating their numbers for a part, and the parts a
// real resistor, capacitor, inductor or source is made of.
#include "real.h"

#include <cctype>
#include <cmath>
#include <set>
#include <sstream>

#include "sim_expr.h"
#include "sim_spice.h"

namespace ohm {

namespace {

const std::map<std::string, std::set<std::string>>& keysByType() {
    static const std::map<std::string, std::set<std::string>> keys = {
        { "R", { "esl", "cpar", "power", "tol", "tc", "rth", "tau", "tmax" } },
        { "C", { "esr", "esl", "leak", "volts", "tol", "vh" } },
        { "L", { "dcr", "cpar", "rpar", "isat", "tol" } },
        { "V", { "rint", "amps", "limit" } },
        { "I", { "rpar" } },
        { "D", { "amps", "power", "rth", "tau", "tmax" } },
        { "NPN", { "amps", "power", "rth", "tau", "tmax" } },
        { "PNP", { "amps", "power", "rth", "tau", "tmax" } },
        { "NMOS", { "amps", "power", "rth", "tau", "tmax" } },
        { "PMOS", { "amps", "power", "rth", "tau", "tmax" } },
    };
    return keys;
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

/// The expression with every word `value` replaced by the number, in parentheses.
std::string withValue(const std::string& expr, double value) {
    std::string out;
    const std::string num = "(" + spiceFmt(value) + ")";
    for (size_t i = 0; i < expr.size();) {
        const bool start = i == 0 || !(std::isalnum(static_cast<unsigned char>(expr[i - 1])) || expr[i - 1] == '_');
        if (start && expr.compare(i, 5, "value") == 0 &&
            (i + 5 == expr.size() || !(std::isalnum(static_cast<unsigned char>(expr[i + 5])) || expr[i + 5] == '_'))) {
            out += num;
            i += 5;
        } else {
            out += expr[i++];
        }
    }
    return out;
}

Component part(const std::string& id, const std::string& type, const std::string& a, const std::string& b, double value) {
    Component c;
    c.id = id;
    c.type = type;
    c.nodes = { a, b };
    c.params["value"] = value;
    return c;
}

}  // namespace

std::vector<RealKind> readRealKinds(const std::string& text, std::vector<std::string>& warnings) {
    std::vector<RealKind> out;
    std::istringstream in(text);
    std::string raw;
    int line = 0;
    bool skipping = false;   // the lines of a section that could not be read
    while (std::getline(in, raw)) {
        ++line;
        const std::string t = trim(raw);
        if (t.empty() || t.front() == '#' || t.front() == ';') continue;   // a comment line
        const std::string where = "line " + std::to_string(line) + ": ";
        if (t.front() == '[') {
            skipping = true;
            const size_t colon = t.find(':');
            if (t.back() != ']' || colon == std::string::npos) {
                warnings.push_back(where + "a kind is written [TYPE: NAME]");
                continue;
            }
            RealKind k;
            k.type = trim(t.substr(1, colon - 1));
            k.name = trim(t.substr(colon + 1, t.size() - colon - 2));
            if (!hasRealKinds(k.type)) {
                warnings.push_back(where + "real kinds are for R C L V I D NPN PNP NMOS and PMOS, not " + k.type);
                continue;
            }
            if (k.name.empty() || k.name.size() > 40) {
                warnings.push_back(where + "a kind's name has 1 to 40 characters");
                continue;
            }
            bool twice = false;
            for (const RealKind& o : out) twice = twice || (o.type == k.type && o.name == k.name);
            if (twice) {
                warnings.push_back(where + "a second kind " + k.type + ": " + k.name);
                continue;
            }
            out.push_back(std::move(k));
            skipping = false;
            continue;
        }
        if (skipping) continue;
        const size_t eq = t.find('=');
        if (out.empty() || eq == std::string::npos) {
            warnings.push_back(where + (out.empty() ? "a [TYPE: NAME] line comes first" : "expected key = value"));
            continue;
        }
        RealKind& k = out.back();
        const std::string key = trim(t.substr(0, eq)), val = trim(t.substr(eq + 1));
        if (key == "note") {
            k.note = val;
        } else if (key == "models") {
            if (ratingsOnly(k.type)) k.models = val;
            else warnings.push_back(where + "models is for D and transistors; a real " + k.type + " is chosen by its Real part field");
        } else if (key == "default") {
            bool ok = val == "yes" || (k.type == "V" && (val == "dc" || val == "signal"));
            if (!ok && k.type != "V" && !ratingsOnly(k.type)) {   // an expression of value: the kind is the default where it is not 0
                try {
                    ok = sim::Expression(withValue(val, 1)).vars().empty();
                } catch (const CircuitError&) {
                }
            }
            if (!ok) warnings.push_back(where + (k.type == "V" ? "default is yes, dc or signal" : "default is yes or an expression of value"));
            else k.def = val;
        } else if (keysByType().at(k.type).count(key) == 0) {
            warnings.push_back(where + "a real " + k.type + " has no number named " + key);
        } else {
            try {
                (void)realValues(RealKind{ k.type, k.name, "", "", "", { { key, val } } }, part("X", k.type, "a", "b", 1));
                k.values[key] = val;
            } catch (const CircuitError& e) {
                warnings.push_back(where + e.what());
            }
        }
    }
    return out;
}

std::string formatRealKind(const RealKind& k) {
    std::string s = "[" + k.type + ": " + k.name + "]\n";
    if (!k.note.empty()) s += "note = " + k.note + "\n";
    if (!k.def.empty()) s += "default = " + k.def + "\n";
    if (!k.models.empty()) s += "models = " + k.models + "\n";
    for (const auto& [key, val] : k.values) s += key + " = " + val + "\n";
    return s;
}

bool hasRealKinds(const std::string& type) { return keysByType().count(type) != 0; }

bool ratingsOnly(const std::string& type) { return type == "D" || type == "NPN" || type == "PNP" || type == "NMOS" || type == "PMOS"; }

bool modelFits(const std::string& model, const std::string& patterns) {
    const auto low = [](std::string t) {
        for (char& ch : t) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        return t;
    };
    const std::string m = low(model);
    // A glob with * only, matched the classic way: on a mismatch, back to the last star, which takes one letter more.
    const auto fits = [&](const std::string& p) {
        size_t i = 0, j = 0, star = std::string::npos, mark = 0;
        while (i < m.size()) {
            if (j < p.size() && p[j] == m[i] && p[j] != '*') {
                ++i;
                ++j;
            } else if (j < p.size() && p[j] == '*') {
                star = j++;
                mark = i;
            } else if (star != std::string::npos) {
                j = star + 1;
                i = ++mark;
            } else {
                return false;
            }
        }
        while (j < p.size() && p[j] == '*') ++j;
        return j == p.size();
    };
    std::stringstream in(low(patterns));
    std::string p;
    while (std::getline(in, p, ','))
        if (!trim(p).empty() && fits(trim(p))) return true;
    return false;
}

const RealKind* realKindOf(const Component& c, const std::vector<RealKind>& kinds) {
    if (!hasRealKinds(c.type)) return nullptr;
    if (ratingsOnly(c.type)) {   // the first whose models fit the part's library model, else the default, else the first
        const RealKind *fit = nullptr, *byDefault = nullptr, *first = nullptr;
        for (const RealKind& k : kinds) {
            if (k.type != c.type) continue;
            if (first == nullptr) first = &k;
            if (fit == nullptr && !c.model.empty() && modelFits(c.model, k.models)) fit = &k;
            if (byDefault == nullptr && k.def == "yes") byDefault = &k;
        }
        return fit ? fit : byDefault ? byDefault : first;
    }
    const RealKind *named = nullptr, *byDefault = nullptr, *first = nullptr;
    const bool source = c.type == "V" || c.type == "I";
    const std::string want = c.type == "V" ? (c.wave().type == Wave::Type::DC ? "dc" : "signal") : "yes";
    for (const RealKind& k : kinds) {
        if (k.type != c.type) continue;
        if (first == nullptr) first = &k;
        if (!c.model.empty() && k.name == c.model) named = &k;
        if (byDefault != nullptr || k.def.empty()) continue;
        bool is = k.def == want || k.def == "yes";
        if (!is && !source && k.def != "dc" && k.def != "signal") {
            try {
                is = sim::Expression(withValue(k.def, c.get("value"))).eval(nullptr, 0, nullptr) != 0;
            } catch (const CircuitError&) {
            }
        }
        if (is) byDefault = &k;
    }
    return named ? named : byDefault ? byDefault : first;
}

std::map<std::string, double> realValues(const RealKind& k, const Component& c) {
    std::map<std::string, double> out;
    const auto keys = keysByType().find(k.type);
    if (keys == keysByType().end()) return out;
    double value = 0;
    if (k.type == "R" || k.type == "C" || k.type == "L") value = c.get("value");
    else if (k.type == "V" || k.type == "I") value = c.wave().type == Wave::Type::DC ? c.get("offset") : c.get("amplitude");
    for (const std::string& key : keys->second) {
        const auto it = k.values.find(key);
        if (it == k.values.end()) {
            out[key] = 0;
            continue;
        }
        double v = 0;
        try {
            const sim::Expression e(withValue(it->second, value));
            if (!e.vars().empty()) throw CircuitError("it reads a voltage or a current");
            v = e.eval(nullptr, 0, nullptr);
        } catch (const CircuitError& err) {
            throw CircuitError("the real " + k.type + " " + k.name + ": " + key + " = " + it->second + ": " + err.what());
        }
        if (!std::isfinite(v) || (v < 0 && key != "tc")) throw CircuitError("the real " + k.type + " " + k.name + ": " + key + " is " + spiceFmt(v) + " for this part; it must be 0 or more");
        out[key] = v;
    }
    return out;
}

std::vector<Component> realParts(const Component& c, const std::vector<RealKind>& kinds) {
    const RealKind* k = realKindOf(c, kinds);
    if (k != nullptr && ratingsOnly(c.type)) {   // 1 mOhm leads where the model has none, so a burnt one can open
        Component leads = c;
        for (const char* key : c.type == "D" ? std::vector<const char*>{ "rs" } : c.type == "NPN" || c.type == "PNP" ? std::vector<const char*>{ "rc", "re" } : std::vector<const char*>{ "rd", "rs" })
            if (!(leads.get(key) > 0)) leads.set(key, 1e-3);
        return { leads };
    }
    if (k == nullptr || c.nodes.size() != 2) return { c };
    const std::map<std::string, double> v = realValues(*k, c);
    const std::string a = c.nodes[0], b = c.nodes[1], n1 = c.id + "#1", n2 = c.id + "#2";
    std::vector<Component> out;
    Component main = c;
    if (c.type == "R") {             // a - R - [ESL] - b, CPAR across
        const bool esl = v.at("esl") > 0;
        main.nodes = { a, esl ? n1 : b };
        if (v.at("tc") != 0 && main.get("tc1") == 0) main.set("tc1", v.at("tc"));   // its drift with its temperature
        out.push_back(main);
        if (esl) out.push_back(part(c.id + "#esl", "L", n1, b, v.at("esl")));
        if (v.at("cpar") > 0) out.push_back(part(c.id + "#cpar", "C", a, b, v.at("cpar")));
    } else if (c.type == "C") {      // a - [ESL] - [ESR] - C - b, LEAK across C
        std::string at = a;
        if (v.at("esl") > 0) {
            out.push_back(part(c.id + "#esl", "L", at, n1, v.at("esl")));
            at = n1;
        }
        if (v.at("esr") > 0) {
            out.push_back(part(c.id + "#esr", "R", at, n2, v.at("esr")));
            at = n2;
        }
        main.nodes = { at, b };
        if (v.at("vh") > 0) main.set("vh", v.at("vh"));   // a ceramic's loss with DC bias
        out.insert(out.begin(), main);
        if (v.at("leak") > 0) out.push_back(part(c.id + "#leak", "R", at, b, v.at("leak")));
    } else if (c.type == "L") {      // a - L - [DCR] - b, RPAR across L, CPAR across the whole
        const bool dcr = v.at("dcr") > 0;
        main.nodes = { a, dcr ? n1 : b };
        if (v.at("isat") > 0) main.set("isat", v.at("isat"));   // it saturates
        out.push_back(main);
        if (dcr) out.push_back(part(c.id + "#dcr", "R", n1, b, v.at("dcr")));
        if (v.at("rpar") > 0) out.push_back(part(c.id + "#rpar", "R", a, dcr ? n1 : b, v.at("rpar")));
        if (v.at("cpar") > 0) out.push_back(part(c.id + "#cpar", "C", a, b, v.at("cpar")));
    } else if (c.type == "V") {      // a - RINT - V - b: the source's + side through its resistance
        const bool rint = v.at("rint") > 0;
        main.nodes = { rint ? n1 : a, b };
        if (v.at("limit") > 0) main.set("ilim", v.at("limit"));   // a bench supply's constant-current limit
        out.push_back(main);
        if (rint) out.push_back(part(c.id + "#rint", "R", a, n1, v.at("rint")));
    } else {                         // I: RPAR across
        out.push_back(main);
        if (v.at("rpar") > 0) out.push_back(part(c.id + "#rpar", "R", a, b, v.at("rpar")));
    }
    return out;
}

Circuit realCircuit(const Circuit& c, const std::vector<RealKind>& kinds) {
    Circuit out = c;
    out.components.clear();
    for (const Component& comp : c.components)
        for (Component& p : realParts(comp, kinds)) out.components.push_back(std::move(p));
    return out;
}

}  // namespace ohm
