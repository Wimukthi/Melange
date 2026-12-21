// src/core/sch_trigger.cpp - the scope's lines in the file: "trigger", "math" and "xy", the settings that differ from the
// default.
#include "schematic.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>

namespace ohm {

namespace {

std::string number(double v) {
    char buf[64];
    const auto r = std::to_chars(buf, buf + sizeof(buf), v);
    return std::string(buf, r.ptr);
}

double read(const std::string& key, const std::string& text) {
    double v = 0;
    const auto r = std::from_chars(text.data(), text.data() + text.size(), v);
    if (r.ec != std::errc() || r.ptr != text.data() + text.size() || !std::isfinite(v))
        throw CircuitError(key + " is not a number: " + text);
    return v;
}

/// A blank inside a value as "\\s", as ids have it: a line is split at its blanks.
std::string packed(const std::string& t) {
    std::string o;
    for (const char c : t)
        if (c == ' ' || c == '\t') o += "\\s";
        else if (c != '\\' && static_cast<unsigned char>(c) >= 32) o += c;
    return o;
}

std::string unpacked(const std::string& t) {
    std::string o;
    for (size_t k = 0; k < t.size(); ++k)
        if (t[k] == '\\' && k + 1 < t.size() && t[k + 1] == 's') o += ' ', ++k;
        else o += t[k];
    return o;
}

bool isMathName(const std::string& n) {
    return !n.empty() && n.size() <= 16 && std::isalpha(static_cast<unsigned char>(n[0])) != 0 &&
           std::all_of(n.begin(), n.end(), [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_'; });
}

}  // namespace

std::string formatTrigger(const ScopeTrigger& t) {
    const ScopeTrigger d;
    std::string s;
    const auto add = [&](const std::string& kv) { s += (s.empty() ? "" : " ") + kv; };
    if (!t.source.empty()) add("source=" + t.source);
    if (t.slope != d.slope) add("slope=" + std::to_string(static_cast<int>(t.slope)));
    if (!t.autoLevel) add("level=" + number(t.level));
    if (t.mode != d.mode) add("mode=" + std::to_string(static_cast<int>(t.mode)));
    if (t.pos != d.pos) add("pos=" + number(t.pos));
    return s;
}

ScopeTrigger parseTrigger(const std::vector<std::string>& tokens) {
    ScopeTrigger t;
    for (const std::string& tok : tokens) {
        const size_t eq = tok.find('=');
        if (eq == std::string::npos || eq == 0) throw CircuitError("expected key=value: " + tok);
        const std::string key = tok.substr(0, eq), val = tok.substr(eq + 1);
        if (key == "source") {
            if (val.empty()) throw CircuitError("the trigger's source is empty");
            t.source = val;
        } else if (key == "slope" || key == "mode") {
            const double v = read(key, val);
            const bool ok = v == 0 || v == 1 || v == 2 || (v == 3 && key == "mode");
            if (!ok) throw CircuitError(key == "mode" ? "the trigger's mode is 0, 1, 2 or 3" : "the trigger's slope is 0, 1 or 2");
            if (key == "slope") t.slope = static_cast<ScopeTrigger::Slope>(static_cast<int>(v));
            else t.mode = static_cast<ScopeTrigger::Mode>(static_cast<int>(v));
        } else if (key == "level") {
            t.level = read(key, val);
            t.autoLevel = false;
        } else if (key == "pos") {
            t.pos = read(key, val);
            if (t.pos < 0 || t.pos > 1) throw CircuitError("the trigger's pos is 0 to 1");
        } else {
            throw CircuitError("the trigger has no setting named " + key);
        }
    }
    return t;
}

const char* mathOpKey(ScopeMath::Op op) {
    switch (op) {
        case ScopeMath::Op::Add: return "add";
        case ScopeMath::Op::Sub: return "sub";
        case ScopeMath::Op::Mul: return "mul";
        case ScopeMath::Op::Div: return "div";
        case ScopeMath::Op::FFT: return "fft";
        case ScopeMath::Op::Formula: return "formula";
        case ScopeMath::Op::Off: break;
    }
    return "";
}

ScopeMath::Op mathOpOf(const std::string& key) {
    using Op = ScopeMath::Op;
    for (const Op o : {Op::Add, Op::Sub, Op::Mul, Op::Div, Op::FFT, Op::Formula})
        if (key == mathOpKey(o)) return o;
    return Op::Off;
}

std::string freeMathName(const std::vector<ScopeMath>& maths, ScopeMath::Op op, const std::vector<std::string>& taken) {
    for (int k = 1;; ++k) {
        const std::string n = (op == ScopeMath::Op::FFT ? "F" : "M") + std::to_string(k);
        if (std::none_of(maths.begin(), maths.end(), [&](const ScopeMath& m) { return m.name == n; }) && std::find(taken.begin(), taken.end(), n) == taken.end()) return n;
    }
}

std::string formatMath(const ScopeMath& m) {
    if (m.op == ScopeMath::Op::Off) return "";
    const ScopeMath d;
    std::string s = std::string("op=") + mathOpKey(m.op);
    if (!m.name.empty()) s += " name=" + m.name;
    if (!m.a.empty()) s += " a=" + packed(m.a);
    if (!m.b.empty()) s += " b=" + packed(m.b);
    if (m.op == ScopeMath::Op::Formula) s += " expr=" + packed(m.expr);
    if (m.vdiv != d.vdiv) s += " vdiv=" + number(m.vdiv);
    if (m.pos != d.pos) s += " pos=" + number(m.pos);
    if (!m.shown) s += " shown=0";
    if (m.window != d.window) s += " window=" + std::to_string(m.window);
    if (m.logFreq != d.logFreq) s += m.logFreq ? " log=1" : " log=0";
    return s;
}

ScopeMath parseMath(const std::vector<std::string>& tokens) {
    ScopeMath m;
    bool op = false;
    for (const std::string& tok : tokens) {
        const size_t eq = tok.find('=');
        if (eq == std::string::npos || eq == 0) throw CircuitError("expected key=value: " + tok);
        const std::string key = tok.substr(0, eq), val = tok.substr(eq + 1);
        if (key == "op") {
            m.op = mathOpOf(val);
            op = m.op != ScopeMath::Op::Off;
            if (!op) throw CircuitError("the math op is add, sub, mul, div, fft or formula: " + val);
        } else if (key == "name") {
            if (!isMathName(val)) throw CircuitError("a math trace's name is letters and digits: " + val);
            m.name = val;
        } else if (key == "expr") {
            m.expr = unpacked(val);
        } else if (key == "vdiv") {
            m.vdiv = read(key, val);
            if (!(m.vdiv > 0)) throw CircuitError("the math's vdiv is above 0");
        } else if (key == "pos") {
            m.pos = read(key, val);
            if (std::abs(m.pos) > 100) throw CircuitError("the math's pos is -100 to 100");
        } else if (key == "shown") {
            if (val != "0" && val != "1") throw CircuitError("the math's shown is 0 or 1");
            m.shown = val == "1";
        } else if (key == "a" || key == "b") {
            if (val.empty()) throw CircuitError("the math's " + key + " is empty");
            (key == "a" ? m.a : m.b) = unpacked(val);
        } else if (key == "window") {
            const double v = read(key, val);
            if (v != std::floor(v) || v < 0 || v > 5) throw CircuitError("the math's window is 0 to 5");
            m.window = static_cast<int>(v);
        } else if (key == "log") {
            if (val != "0" && val != "1") throw CircuitError("the math's log is 0 or 1");
            m.logFreq = val == "1";
        } else {
            throw CircuitError("the math has no setting named " + key);
        }
    }
    if (!op) throw CircuitError("the math line needs op=");
    if (m.op == ScopeMath::Op::Formula && m.expr.empty()) throw CircuitError("a math formula needs expr=");
    return m;
}

std::string formatXY(const ScopeXY& xy) {
    if (!xy.on) return "";
    std::string s = "on";
    if (!xy.x.empty()) s += " x=" + xy.x;
    if (!xy.y.empty()) s += " y=" + xy.y;
    return s;
}

ScopeXY parseXY(const std::vector<std::string>& tokens) {
    ScopeXY xy;
    if (tokens.empty() || tokens[0] != "on") throw CircuitError("the xy line starts with on");
    xy.on = true;
    for (size_t i = 1; i < tokens.size(); ++i) {
        const std::string& tok = tokens[i];
        const size_t eq = tok.find('=');
        const std::string key = eq == std::string::npos ? tok : tok.substr(0, eq), val = eq == std::string::npos ? "" : tok.substr(eq + 1);
        if (key != "x" && key != "y") throw CircuitError("xy has no setting named " + key);
        if (val.empty()) throw CircuitError("xy's " + key + " is empty");
        (key == "x" ? xy.x : xy.y) = val;
    }
    return xy;
}

bool isScopeLine(const std::string& key) { return key == "trigger" || key == "math" || key == "xy"; }

void readScopeLine(Schematic& s, const std::string& key, const std::vector<std::string>& kv) {
    if (key == "trigger") s.trigger = parseTrigger(kv);
    else if (key == "math") {
        if (s.maths.size() >= kMaxMaths) throw CircuitError("at most " + std::to_string(kMaxMaths) + " math traces");
        ScopeMath m = parseMath(kv);
        for (const ScopeMath& o : s.maths)
            if (o.name == m.name) throw CircuitError("two math traces named " + m.name);
        if (m.name.empty()) m.name = freeMathName(s.maths, m.op);   // a file from before they had names
        s.maths.push_back(std::move(m));
    }
    else if (key == "xy") s.xy = parseXY(kv);
}

const std::vector<std::string>& measureKinds() {
    static const std::vector<std::string> k = {"max", "min", "pkpk", "top", "base", "amp", "mean", "cmean", "rms", "crms", "acrms", "freq",
                                               "period", "pwidth", "nwidth", "duty", "nduty", "rise", "fall", "over", "pre", "edges", "delay", "phase"};
    return k;
}

}  // namespace ohm
