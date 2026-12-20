// src/core/sch_trigger.cpp - the scope trigger's "trigger" line: the settings that differ from the default.
#include "schematic.h"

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
        throw CircuitError("the trigger's " + key + " is not a number: " + text);
    return v;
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

const std::vector<std::string>& measureKinds() {
    static const std::vector<std::string> k = {"max", "min", "pkpk", "top", "base", "amp", "mean", "cmean", "rms", "crms", "acrms", "freq",
                                               "period", "pwidth", "nwidth", "duty", "nduty", "rise", "fall", "over", "pre", "edges", "delay", "phase"};
    return k;
}

}  // namespace ohm
