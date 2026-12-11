// src/core/sim_spice_ltspice.cpp - what LTspice's decks have and SPICE has not: the resistances inside its C, L and V,
// the words that only concern its own solver, its A devices (the amplifier OTA and the logic).  All
// become plain lines of the reader.  See spiceDialect in sim_spice.h.
#include "sim_spice.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <set>

namespace ohm {

namespace {

using Lines = std::vector<std::vector<std::string>>;

/// The name=value words of a line, and the plain ones.
struct Words {
    std::map<std::string, std::string> value;
    std::set<std::string> flags;
    double get(const char* key, double other) const {
        const auto it = value.find(key);
        double v = 0;
        return it != value.end() && spiceNumber(it->second, v) ? v : other;
    }
    bool has(const char* key) const { return value.count(key) != 0; }
};

std::string diff(const std::string& a, const std::string& b) { return "v(" + a + "," + b + ")"; }

/// A device's lines; its nodes are t[1] to t[8]: five inputs, the inverted output, the output, the common one.
struct ADevice {
    const std::vector<std::string>& t;
    Words w;
    int line;
    Lines out;

    const std::string& pin(size_t k) const { return t[k]; }
    const std::string& com() const { return t[8]; }
    bool used(size_t k) const { return t[k] != t[8]; }
    std::string name(const char* letter, const char* end = "") const { return std::string(letter) + "_" + t[0] + end; }
    void source(const std::string& id, const std::string& a, const std::string& b, const char* kind, const std::string& e) { out.push_back({ id, a, b, std::string(kind) + "=" + e }); }
    void two(const std::string& id, const std::string& a, const std::string& b, double v) { out.push_back({ id, a, b, spiceFmt(v) }); }

    void ota() {
        const double g = w.get("g", 1e-6), iout = std::fabs(w.get("iout", 10e-6));
        const double up = std::fabs(w.get("isource", w.get("isrc", iout))), down = std::fabs(w.get("isink", iout));
        const std::string d = "(" + spiceFmt(g) + "*(" + diff(pin(2), pin(1)) + "-(" + spiceFmt(w.get("ref", 0)) + "))" + (t[3] != t[4] ? "*" + diff(pin(3), pin(4)) : std::string()) + ")";   // the second input multiplies
        std::string i;
        if (w.flags.count("linear")) i = "max(min(" + d + "," + spiceFmt(up) + "),-" + spiceFmt(down) + ")";
        else if (up == down) i = spiceFmt(up) + "*tanh(" + d + "/" + spiceFmt(up) + ")";
        else i = "(" + d + ">0?" + spiceFmt(up) + "*tanh(" + d + "/" + spiceFmt(up) + "):" + spiceFmt(down) + "*tanh(" + d + "/" + spiceFmt(down) + "))";
        const double high = w.get("vhigh", 1), low = w.get("vlow", 0);
        for (const size_t o : { size_t{ 7 }, size_t{ 6 } }) {
            if (!used(o)) continue;
            const std::string v = diff(pin(o), com());
            std::string e = g == 0 ? "0" : (o == 6 ? "-(" + i + ")" : i);
            if (high < 1e100) e += "+min(" + spiceFmt(high) + "-" + v + ",0)";
            if (low > -1e100) e += "+max(" + spiceFmt(low) + "-" + v + ",0)";
            const char* end = o == 6 ? "n" : "";
            if (e != "0") source(name("b", end), com(), pin(o), "i", e);
            if (w.get("rout", 1e15) < 1e15) two(name("r", end), pin(o), com(), w.get("rout", 1));
            if (w.get("cout", 0) > 0) two(name("c", end), pin(o), com(), w.get("cout", 0));
        }
    }

    /// 0 to 1: how far an input is above the reference.
    std::string level(size_t k, const std::string& ref, double width) const { return "(0.5+0.5*tanh((" + diff(pin(k), com()) + "-" + ref + ")/" + spiceFmt(width) + "))"; }

    /// The logic value y (an expression from 0 to 1 that may read the state, v(stateNode)) put on the outputs, a delay later.
    std::string state() const { return t[0] + "_y"; }
    void logic(const std::string& y, double high, double low) {
        const double tau = std::max({ w.get("tau", 0), w.get("td", 0), w.get("trise", 0) / 2, 1e-9 });
        source(name("b"), t[0] + "_x", com(), "v", y);
        two(name("r"), t[0] + "_x", state(), 1e3);
        two(name("c"), state(), com(), tau / 1e3);
        const double rout = std::clamp(w.get("rout", 1), 1e-3, 1e6);
        for (const size_t o : { size_t{ 7 }, size_t{ 6 } }) {
            if (!used(o)) continue;
            const char* end = o == 6 ? "n" : "q";
            const std::string q = o == 6 ? "(1-" + diff(state(), com()) + ")" : diff(state(), com());
            source(name("b", end), t[0] + "_" + end, com(), "v", spiceFmt(low) + "+(" + spiceFmt(high - low) + ")*" + q);
            two(name("r", end), t[0] + "_" + end, pin(o), rout);
        }
    }

    void gate(const std::string& kind) {
        const double high = w.get("vhigh", 1), low = w.get("vlow", 0), ref = w.get("ref", (high + low) / 2);
        const double width = std::max(std::fabs(high - low) * 0.05, 1e-3);
        const std::string r = "(" + spiceFmt(ref) + ")", y = diff(state(), com());
        if (kind == "schmitt") {
            const double vt = w.get("vt", ref), vh = std::fabs(w.get("vh", 0));
            const std::string x = used(2) && used(1) ? diff(pin(1), pin(2)) : used(2) ? "(-" + diff(pin(2), com()) + ")" : diff(pin(1), com());
            const double soft = vh > 0 ? vh / 4 : 5e-3 * std::max(1.0, std::fabs(vt));
            return logic("0.5+0.5*tanh((" + x + "-(" + spiceFmt(vt) + ")+" + spiceFmt(vh) + "*(2*" + y + "-1))/" + spiceFmt(soft) + ")", high, low);
        }
        if (kind == "srflop")
            return logic("0.5+0.5*tanh(8*(" + y + "-0.5+1.5*(" + level(1, r, width) + "-" + level(2, r, width) + ")))", high, low);
        if (kind == "dflop") {   // two latches: the first follows D while the clock is low, the second the first while it is high
            const std::string c = level(3, r, width), m = diff(t[0] + "_m", com());
            const std::string force = (used(4) ? "+1.5*" + level(4, r, width) : std::string()) + (used(5) ? "-1.5*" + level(5, r, width) : std::string());
            source(name("b", "m"), t[0] + "_w", com(), "v", "0.5+0.5*tanh(8*((1-" + c + ")*(" + level(1, r, width) + "-0.5)+" + c + "*(" + m + "-0.5)" + force + "))");
            two(name("r", "m"), t[0] + "_w", t[0] + "_m", 1e3);
            two(name("c", "m"), t[0] + "_m", com(), 1e-12);
            return logic("0.5+0.5*tanh(8*(" + c + "*(" + m + "-0.5)+(1-" + c + ")*(" + y + "-0.5)" + force + "))", high, low);
        }
        std::string e;
        for (size_t k = 1; k <= 5; ++k) {
            if (!used(k)) continue;   // an input on the common node is none
            const std::string x = level(k, r, width);
            if (kind == "or") e += (e.empty() ? "" : "*") + ("(1-" + x + ")");
            else if (kind == "xor") e = e.empty() ? x : "(" + e + "+" + x + "-2*" + e + "*" + x + ")";
            else e += (e.empty() ? "" : "*") + x;
        }
        if (e.empty()) e = "0";
        else if (kind == "or") e = "1-" + e;
        logic(e, high, low);
    }

    void varistor() {
        const std::string v = diff(pin(7), com()), at = diff(pin(1), pin(2));
        source(name("b"), pin(7), com(), "i", "max(" + v + "-max(" + at + ",0),0)/" + spiceFmt(std::max(w.get("rclamp", 1), 1e-3)));
    }
};

/// name(a b c d ...) with at most `most` values: LTspice's number of cycles goes.
std::string shortened(const std::string& word, size_t most) {
    const size_t open = word.find('(');
    if (open == std::string::npos || word.back() != ')') return word;
    std::string inside = word.substr(open + 1, word.size() - open - 2);
    std::replace(inside.begin(), inside.end(), ',', ' ');
    std::vector<std::string> v = spiceTokens(inside);
    if (v.size() > most) v.resize(most);
    return word.substr(0, open + 1) + spiceJoin(v) + ")";
}

/// Words of a line that only LTspice's solver, its noise or its bill of materials reads.
bool idle(const std::string& word) {
    static const std::set<std::string> kFlags = { "noiseless", "load", "off", "nojunction" };
    static const std::set<std::string> kKeys = { "temp", "mfg", "type", "pn", "irms", "ipk", "isat", "vpk", "iave", "tol", "tripdv", "tripdt", "epsilon", "v", "pwr", "rlshunt" };
    const size_t eq = word.find('=');
    return eq == std::string::npos ? kFlags.count(word) != 0 : kKeys.count(word.substr(0, eq)) != 0;
}

}  // namespace

std::vector<std::vector<std::string>> spiceDialect(const std::vector<std::string>& given, int line) {
    std::vector<std::string> t = given;
    const char letter = t[0][0];
    if (letter == 'a') {
        if (t.size() < 10) SpiceDeckBuilder::fail(line, t[0] + ": an A device has eight nodes");
        ADevice a{ t, {}, line, {} };
        for (size_t k = 10; k < t.size(); ++k) {
            std::string s = t[k];
            while (!s.empty() && s.back() == ',') s.pop_back();
            const size_t eq = s.find('=');
            if (eq == std::string::npos) a.w.flags.insert(s);
            else a.w.value[s.substr(0, eq)] = s.substr(eq + 1);
        }
        std::string kind = t[9];
        if (kind == "buf1") kind = "buf";
        if (kind == "inv") {   // its output is the inverted one
            kind = "buf";
        }
        static const std::set<std::string> kGates = { "and", "or", "xor", "buf", "schmitt", "dflop", "srflop" };
        if (kind == "ota") a.ota();
        else if (kind == "varistor" && a.w.flags.empty()) a.varistor();
        else if (kGates.count(kind)) a.gate(kind);
        else SpiceDeckBuilder::fail(line, t[0] + ": LTspice's " + t[9] + " device is not supported yet");
        return a.out;
    }
    if (letter != 'b' && letter != 'x') {
        const size_t from = letter == 'q' || letter == 'j' || letter == 'm' || letter == 'e' || letter == 'g' ? 5 : 4;
        if (t.size() > from) t.erase(std::remove_if(t.begin() + static_cast<std::ptrdiff_t>(from), t.end(), idle), t.end());
    }
    for (std::string& s : t)
        while (s.size() > 1 && s.back() == ',') s.pop_back();
    double v = 0;
    if (letter == 'c' && t.size() > 3 && spiceNumber(t[3], v) && v == 0) return {};   // no capacitor at all
    if ((letter == 'r' || letter == 'c' || letter == 'l') && t.size() > 4 && spiceNumber(t[3], v)) {   // several of them, side by side
        for (size_t k = 4; k < t.size(); ++k) {
            double n = 0;
            const bool m = t[k].rfind("m=", 0) == 0, x = t[k][0] == 'x';
            if (!(m || x) || !spiceNumber(t[k].substr(m ? 2 : 1), n) || !(n > 0)) continue;
            t[3] = spiceFmt(letter == 'c' ? v * n : v / n);
            t.erase(t.begin() + static_cast<std::ptrdiff_t>(k));
            break;
        }
    }
    if (letter == 'q' && t.size() >= 6 && t[5].find('=') == std::string::npos && !spiceNumber(t[5], v)) t.erase(t.begin() + 4);   // the substrate
    if (letter == 'q' || letter == 'd') {   // the area, as a number or m=
        const size_t at = letter == 'q' ? 5 : 4;
        if (t.size() == at + 1 && spiceNumber(t[at], v)) t[at] = "area=" + t[at];
        else if (t.size() == at + 1 && t[at].rfind("m=", 0) == 0) t[at] = "area=" + t[at].substr(2);
    }
    if ((letter == 'e' || letter == 'g') && t.size() == 6 && t[5].rfind("table(", 0) == 0 && t[5].back() == ')')
        return { { t[0], t[1], t[2], "value=table(" + diff(t[3], t[4]) + "," + t[5].substr(6) } };
    if ((letter == 'e' || letter == 'g') && t.size() > 3 && t[3][0] == '(') t = spiceSplitPairs(t);
    if (letter == 'v' || letter == 'i')
        for (size_t k = 3; k < t.size(); ++k) {
            if (t[k] == "ac" && k + 1 < t.size() && spiceNumber(t[k + 1], v) && v == 0) {   // no AC
                t.erase(t.begin() + static_cast<std::ptrdiff_t>(k), t.begin() + static_cast<std::ptrdiff_t>(k) + 2);
                if (t.size() == 3) t.push_back("0");
                break;
            }
            if ((t[k] == "sine" || t[k] == "sin" || t[k] == "pulse" || t[k] == "pwl") && k + 1 < t.size() && t[k + 1][0] == '(') {
                t[k] += t[k + 1];
                t.erase(t.begin() + static_cast<std::ptrdiff_t>(k) + 1);
            }
            if (t[k].rfind("sine(", 0) == 0) t[k] = "sin(" + t[k].substr(5);
            if (t[k].rfind("sin(", 0) == 0) t[k] = shortened(t[k], 6);
            if (t[k].rfind("pulse(", 0) == 0) t[k] = shortened(t[k], 7);
        }
    if (letter == 'g' && t.size() > 6) {   // LTspice: a current from where the control passes vto on
        double vto = 0;
        bool known = true;
        for (size_t k = 6; k < t.size(); ++k) {
            if (t[k].rfind("vto=", 0) == 0) known = known && spiceNumber(t[k].substr(4), vto);
            else known = known && t[k] == "dir=1";
        }
        if (known && spiceNumber(t[5], v)) return { { "b_" + t[0], t[1], t[2], "i=" + spiceFmt(v) + "*max(" + diff(t[3], t[4]) + "-(" + spiceFmt(vto) + "),0)" } };
    }
    Lines out;
    if ((letter == 'c' || letter == 'l' || letter == 'v') && t.size() > 4) {
        Words w;
        std::vector<std::string> rest;
        for (size_t k = 0; k < t.size(); ++k) {
            const size_t eq = t[k].find('=');
            const std::string key = t[k].substr(0, eq == std::string::npos ? 0 : eq);
            if (k > 3 && (key == "rser" || key == "lser" || key == "rpar" || key == "cpar")) w.value[key] = t[k].substr(eq + 1);
            else rest.push_back(t[k]);
        }
        t = rest;
        const std::string a = t[1], z = t[2];
        const double rser = w.get("rser", 0), lser = w.get("lser", 0), rpar = w.get("rpar", 0), cpar = w.get("cpar", 0);
        std::string at = a;
        const auto chain = [&](const char* kind, const char* end, double v) {
            const std::string next = t[0] + end;
            out.push_back({ std::string(kind) + t[0] + end, at, next, spiceFmt(v) });
            at = next;
        };
        if (rser > 0) chain("r", "_rs", rser);
        if (lser > 0) chain("l", "_ls", lser);
        t[1] = at;
        if (rpar > 0) out.push_back({ "r" + t[0] + "_rp", a, z, spiceFmt(rpar) });
        if (cpar > 0) out.push_back({ "c" + t[0] + "_cp", a, z, spiceFmt(cpar) });
    }
    out.insert(out.begin(), t);
    return out;
}

}  // namespace ohm
