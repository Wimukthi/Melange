// src/core/sch_kicad_convert.cpp - switching converters without a library part of their own: a chip with its switch inside
// becomes BUCK or BOOST, a ready-made module DCDC, with the figures that the symbol's description and part number say.
// The names of the pins and the feedback voltages are in lib/Import names.txt.  See sch_kicad_parts.h.
#include "sch_kicad_parts.h"

#include <cmath>
#include <cstdlib>
#include <regex>

namespace ohm::kicad {

namespace {

const char kNumber[] = "(\\d+(?:\\.\\d+)?)";

/// The first group of the first expression that is found, as a number; 0.
double firstOf(const std::string& text, std::initializer_list<std::string> expressions) {
    std::smatch m;
    for (const std::string& e : expressions)
        if (std::regex_search(text, m, std::regex(e))) return std::atof(m[1].str().c_str());
    return 0;
}

std::string replaced(std::string s, const std::string& from, const std::string& to) {
    for (size_t at = 0; (at = s.find(from, at)) != std::string::npos; at += to.size()) s.replace(at, from.size(), to);
    return s;
}

/// A description in capitals that the expressions can read: "3V3" is 3.3V, plus-minus, long dashes and "..." are gone.
std::string tidy(const std::string& text) {
    std::string s = replaced(replaced(text, "\xC2\xB1", ""), "+/-", "");
    s = replaced(replaced(s, "\xE2\x80\x93", "-"), "...", "-");
    s = replaced(replaced(s, "..", "-"), " TO ", "-");
    return std::regex_replace(replaced(s, "VOLTS", "V"), std::regex("(\\d)V(\\d)"), "$1.$2V");
}

/// "5 V", "100 mA".
std::string amount(double v, const char* unit) {
    const std::string s = formatValue(v);
    const size_t k = s.find_last_of("0123456789") + 1;
    return s.substr(0, k) + " " + s.substr(k) + unit;
}

struct Input {
    double low = 0, high = 0;
};

Input inputIn(const std::string& s) {
    const std::string n = kNumber, range = n + " ?V? ?- ?" + n + " ?-?V?(?:DC)?";
    std::smatch m;
    for (const std::string& e : { range + " ?(?:DC )?(?:INPUT|VIN|IN(?![A-Z]))", "(?:INPUT|VIN)(?: VOLTAGE)?(?: RANGE)?[:=,]? ?" + range })
        if (std::regex_search(s, m, std::regex(e))) return { std::atof(m[1].str().c_str()), std::atof(m[2].str().c_str()) };
    const double one = firstOf(s, { n + " ?V(?:DC)? ?(?:INPUT|VIN|IN(?![A-Z]))", "(?:INPUT|VIN)(?: VOLTAGE)?[:=,]? ?" + n + " ?V", "^ ?" + n + " ?V-" });
    return { 0.9 * one, one };
}

/// `ranges`: "24V-5V output" is in and out, as modules write it; for a chip "2.5V-20V output" is a range, which says nothing.
double outputIn(const std::string& text, bool ranges) {
    const std::string n = kNumber;
    const std::string s = ranges ? text : std::regex_replace(text, std::regex(n + " ?V? ?- ?" + n + " ?V"), "");
    return firstOf(s, { "(?:FIXED|OUTPUT|VOUT)(?: VOLTAGE)?[:=]? ?" + n + " ?V(?!-)", "(?:^|[^-.\\d]|V-)" + n + " ?V(?:DC)? (?:FIXED )?(?:OUTPUT|OUT(?![A-Z])|VOUT)", "V-" + n + " ?V ", "^" + n + " ?V," });
}

}  // namespace

/// Its volts and amps or watts, in and out: "Isolated 15W 4:1 input DC/DC converter module, 9-36V input voltage, 5V output voltage".
bool Mapper::module(const Symbol& s) {
    const std::string text = tidy(about(s));
    const auto pin = [&](const char* ours, std::initializer_list<const Pin*> taken) {
        const Pin* best = nullptr;
        int rank = -1;
        for (const Pin& p : s.pins) {
            const int r = p.kind == "no_connect" ? -1 : fits(p, ours, "DCDC");
            bool free = true;
            for (const Pin* t : taken) free = free && (t == nullptr || (t->number != p.number && t->name != p.name));
            if (free && r >= 0 && (rank < 0 || r < rank)) best = &p, rank = r;
        }
        return best;
    };
    bool converts = has(text, "SWITCHING REGULATOR");
    for (const char* w : { "DC/DC", "DC-DC", "DC DC", "STEP-DOWN", "STEP DOWN", "BUCK", "CONVERTER MODULE" }) converts = converts || has(text, w);
    for (const char* w : { "CONTROLLER", "/-", "CHARGE PUMP", "INVERT", "QUAD", "TRIPLE", "UART" }) converts = converts && !has(text, w);
    if (!converts) return false;
    const Pin* ip = pin("inp", {});
    const Pin* op = pin("outp", { ip });
    const Pin* in = pin("inn", { ip, op });
    const Pin* on = pin("outn", { ip, op, in });
    const Pin* com = pin("voutcom", { ip, op, in, on });
    if (!ip || !op || !in || pin("sw", { ip, op, in, on })) return false;
    const bool isolated = on != nullptr && fits(*on, "com", "") < 0;   // a second ground pin of a plain one is no output
    double volts = outputIn(text, true), amps = ratingIn(text).amps;
    if (volts <= 0 && !isolated) volts = known.output(s.value);
    const double watts = firstOf(text, { "(?:^|[^\\d.])" + std::string(kNumber) + " ?W(?![A-Z])" });
    const bool dual = isolated && com != nullptr;
    if (amps <= 0 && volts > 0) amps = watts / volts / (dual ? 2 : 1);
    Input v = inputIn(text);
    if (v.high <= 0 && !isolated) v = { 1.2 * volts, 2.5 * volts };
    if (volts <= 0 || amps <= 0 || v.high <= 0 || (!dual && has(text, "DUAL"))) return false;
    const Subcircuit* def = lib.subckt(dual ? "DCDC-DUAL" : isolated ? "DCDC" : "DCDC-3PIN");
    if (def == nullptr) return false;
    const bool loose = has(text, "UNREGULATED");
    const double vin = loose ? 0.5 * (v.low + v.high) : std::sqrt(v.low * v.high), power = volts * amps * (dual ? 2 : 1);
    Component c = instance(*def);
    c.set("vo", volts).set("io", amps).set("vin", vin).set("vmin", 0.95 * v.low);
    c.set("eff", loose ? 0.75 : isolated ? 0.85 : 0.9).set("iq", 0.05 * power / vin);
    if (loose) c.set("track", 1).set("rout", 0.1 * volts / amps);
    converters.push_back(s.ref + " " + s.value + " " + (dual ? "+-" : "") + amount(volts, "V ") + amount(amps, "A") + (loose ? " not regulated" : ""));
    return add(s, c, dual ? std::vector<const Pin*>{ ip, in, op, com, on } : isolated ? std::vector<const Pin*>{ ip, in, op, on } : std::vector<const Pin*>{ ip, in, op });
}

/// A chip with its switch inside: which way, the feedback or output voltage, the frequency and the current.
bool Mapper::converter(const Symbol& s) {
    if (s.pins.size() < 3 || !end_.empty()) return false;
    const Pin* sw = pinFor(s, "sw");
    if (sw == nullptr || fits(*sw, "vout", "") >= 0) {   // "OUT" is the switch only of a chip that has a feedback pin too
        bool fb = false;
        for (const Pin& p : s.pins) fb = fb || fits(p, "fb", "") == 0;
        if (sw == nullptr || !fb) return module(s);
    }
    const std::string text = tidy(about(s));
    const bool up = has(text, "BOOST") || has(text, "STEP-UP") || has(text, "STEP UP"), down = has(text, "BUCK") || has(text, "STEP-DOWN") || has(text, "STEP DOWN") || has(text, "STEPDOWN");
    if (up == down) return false;
    for (const char* no : { "CONTROLLER", "EXTERNAL SW", "INVERT", "ISOLATED", "DUAL", "TRIPLE", "QUAD", "OFF-LINE", "SMPS", "3CH" })
        if (has(text, no)) return false;
    const Pin *in = pinFor(s, "vin"), *com = pinFor(s, "com"), *out_ = nullptr, *fb = nullptr, *en = nullptr;
    int rank = -1;
    for (const Pin& p : s.pins) {
        if (&p == sw) continue;
        const int r = fits(p, "fb", ""), o = fits(p, "vout", "");
        if (r >= 0 && (rank < 0 || r < rank)) fb = &p, rank = r;
        if (o >= 0 && o < 6) out_ = &p;
        if (en == nullptr && fits(p, "en", "") >= 0) en = &p;
    }
    if (fb == nullptr) fb = out_;
    if (!in || !com || !fb || fb == in || fb == com) return false;
    const bool adjustable = has(text, "ADJ") || has(upper(s.value), "ADJ");
    double volts = adjustable ? 0 : outputIn(text, false);
    if (!adjustable && volts <= 0) volts = firstOf(upper(s.value), { "-(\\d+\\.\\d+)(?!\\d)" });
    const double fixed = volts;
    if (volts <= 0) volts = known.valueOf("reference", s.value);
    if (volts <= 0) volts = known.valueOf("reference", partName(s));
    std::smatch m;
    if (volts <= 0 && down) {   // the lowest output that a buck can give is its reference
        const std::string n = kNumber;
        volts = firstOf(text, { n + " ?V? ?- ?" + n + " ?V[A-Z ]* OUTPUT", "OUTPUT(?: VOLTAGE)? " + n + " ?V? ?- ?" + n + " ?V" });
        if (volts > 1.3) volts = 0;
    }
    if (volts < 0.4 || volts > 60) return false;   // an adjustable one of which nothing says the reference
    double f = 0, amps = ratingIn(text).amps;
    if (std::regex_search(text, m, std::regex(std::string(kNumber) + " ?([KM])HZ"))) f = std::atof(m[1].str().c_str()) * (m[2].str() == "K" ? 1e3 : 1e6);
    if (f <= 0) f = known.valueOf("frequency", s.value);
    const bool second = up && out_ != nullptr && out_ != fb;
    const bool both = has(text, "SYNCHRONOUS") && !has(text, "ASYNCHRONOUS") && !std::regex_search(text, std::regex("NON-? ?SYNC"));
    const Subcircuit* def = lib.subckt(down ? both ? "BUCK-SYNC" : "BUCK" : (second || both) && out_ ? "BOOST-SYNC" : "BOOST");
    if (def == nullptr) return false;
    Component c = instance(*def);
    const std::string assumed = std::string(f <= 0 ? ", 500 kHz assumed" : "") + (amps <= 0 ? ", 2 A assumed" : "");
    if (f <= 0) f = 5e5;
    if (amps <= 0) amps = 2;
    const bool limit = has(text, "CURRENT LIMIT") || has(text, "SWITCH CURRENT") || has(text, "SWITCHES");
    c.set("vref", volts).set("f", f).set("ilim", limit ? amps : 1.5 * amps).set("ron", 0.3 / amps);
    if (c.subckt == "buck-sync" || c.subckt == "boost-sync") c.set("rlow", 0.2 / amps);
    const Input v = inputIn(text);
    if (v.low > 0 && v.low != 0.9 * v.high) c.set("vuv", 0.9 * v.low);
    const std::string enable = en != nullptr ? upper(en->name) : std::string();
    if (enable.rfind("~{ON", 0) == 0 || enable.rfind("~{EN", 0) == 0 || enable == "SHDN" || enable == "OFF") c.set("enlow", 1);
    converters.push_back(s.ref + " " + s.value + (down ? " buck " : " boost ") + amount(volts, fixed > 0 ? "V " : "V reference ") + amount(f, "Hz ") + amount(amps, "A") + assumed);
    std::vector<const Pin*> pins{ in, com, sw, fb, en };
    if (c.subckt == "boost-sync") pins = { in, com, sw, out_, fb, en };
    return add(s, c, pins);
}

}  // namespace ohm::kicad
