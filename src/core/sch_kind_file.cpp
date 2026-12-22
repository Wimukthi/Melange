// src/core/sch_kind_file.cpp - the files of the kinds of components, and values as people type them (kind.h).
#include "kind.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "sim_spice.h"

namespace ohm {

namespace {

std::vector<ComponentKind>& kindList() {
    static std::vector<ComponentKind> k;
    return k;
}

std::vector<std::string> split(const std::string& s, char at) {
    std::vector<std::string> out;
    std::istringstream in(s);
    for (std::string w; std::getline(in, w, at);) out.push_back(spiceTrim(w));
    return out;
}

bool numberOf(const std::string& s, double& v, std::string& rest) {
    char* end = nullptr;
    v = std::strtod(s.c_str(), &end);
    if (end == s.c_str() || !std::isfinite(v)) return false;
    rest = spiceTrim(end);
    return true;
}

}  // namespace

const KindValue* ComponentKind::value(const std::string& key) const {
    for (const KindValue& v : values)
        if (v.key == key) return &v;
    return nullptr;
}
const KindCheck* ComponentKind::check(const std::string& key) const {
    for (const KindCheck& c : checks)
        if (c.key == key) return &c;
    return nullptr;
}
const std::vector<ComponentKind>& componentKinds() { return kindList(); }
void setComponentKinds(std::vector<ComponentKind> kinds) { kindList() = std::move(kinds); }
const ComponentKind* findKind(const std::string& name) {
    for (const ComponentKind& k : kindList())
        if (spiceLower(k.name) == spiceLower(name)) return &k;
    return nullptr;
}

double unitFactor(const std::string& unit) {
    static const std::pair<const char*, double> kOwn[] = { { "V/us", 1e6 }, { "V/\xC2\xB5s", 1e6 }, { "%", 0.01 }, { "mV/V", 1e-3 }, { "nV/\xE2\x88\x9AHz", 1e-9 } };
    for (const auto& [name, f] : kOwn)
        if (unit == name) return f;
    static const char* kBase[] = { "V", "A", "Hz", "s", "F", "H", "W", "C", "S", "\xCE\xA9", "ohm" };
    static const std::pair<const char*, double> kPrefix[] = { { "p", 1e-12 }, { "n", 1e-9 }, { "u", 1e-6 }, { "\xC2\xB5", 1e-6 }, { "m", 1e-3 }, { "k", 1e3 }, { "M", 1e6 }, { "G", 1e9 } };
    for (const char* b : kBase)
        for (const auto& [p, f] : kPrefix)
            if (unit == std::string(p) + b) return f;
    return 1;
}

std::string kindNumber(double v) {
    char buf[40];
    std::snprintf(buf, sizeof buf, "%.4g", v);
    if (std::string(buf).find('e') != std::string::npos && std::fabs(v) >= 1e-3 && std::fabs(v) < 1e7) std::snprintf(buf, sizeof buf, "%.0f", v);
    return buf;
}

std::string keptNumber(double v) {
    char buf[40];
    std::snprintf(buf, sizeof buf, "%.10g", v);
    return buf;
}

std::string readKindValue(const KindValue& q, const std::string& text, double& v) {
    if (!q.choices.empty()) {
        for (const KindChoice& c : q.choices)
            if (spiceLower(c.label) == spiceLower(text)) return v = c.number, "";
        return q.ask + ": choose one of the list";
    }
    std::string rest, t = tidySpiceText(spiceTrim(text));
    if (const size_t comma = t.find(','); comma != std::string::npos && t.find('.') == std::string::npos && std::count(t.begin(), t.end(), ',') == 1 && t.size() - comma - 1 != 3) t[comma] = '.';   // 0,65
    if (!numberOf(t, v, rest)) return q.ask + " is a number" + (q.unit.empty() ? "" : " in " + q.unit) + ", such as " + q.typical;
    if (!rest.empty() && rest != tidySpiceText(q.unit) && rest != q.unit) {   // another prefix: 500k or 500 kHz for a value in MHz
        static const std::pair<const char*, double> kPrefix[] = { { "meg", 1e6 }, { "p", 1e-12 }, { "n", 1e-9 }, { "u", 1e-6 }, { "m", 1e-3 }, { "k", 1e3 }, { "K", 1e3 }, { "M", 1e6 }, { "G", 1e9 }, { "", 1 } };
        std::string base = tidySpiceText(q.unit);   // "MHz" -> "Hz"
        if (unitFactor(q.unit) != 1 && !base.empty() && std::isalpha(static_cast<unsigned char>(base[0]))) base.erase(0, 1);
        bool known = false;
        for (const auto& [p, f] : kPrefix) {
            const std::string s = p;
            if ((s == "meg" ? spiceLower(rest.substr(0, 3)) : rest.substr(0, s.size())) != s) continue;
            const std::string tail = rest.substr(s.size());
            if (!tail.empty() && tail != base) continue;
            if (s.empty() && tail.empty()) continue;
            v *= f / unitFactor(q.unit);
            known = true;
            break;
        }
        if (!known || q.unit.empty() || q.unit == "dB" || q.unit == "%") return q.ask + " is in " + (q.unit.empty() ? "no unit" : q.unit) + "; \"" + rest + "\" is not";
    }
    if (q.low != q.high && (v < q.low * (1 - 1e-9) || v > q.high * (1 + 1e-9)))
        return q.ask + " is from " + kindNumber(q.low) + " to " + kindNumber(q.high) + (q.unit.empty() ? "" : " " + q.unit) + ", not " + kindNumber(v);
    return {};
}

ComponentKind readKind(const std::string& text, std::string& error) {
    ComponentKind k;
    error.clear();
    std::istringstream in(text);
    enum { None, Kind, Value, Model, Check, Example } where = None;
    bool head = true;
    int n = 0;
    const auto wrong = [&](const std::string& what) {
        if (error.empty()) error = "line " + std::to_string(n) + ": " + what;
    };
    for (std::string raw; std::getline(in, raw);) {
        ++n;
        if (!raw.empty() && raw.back() == '\r') raw.pop_back();
        if (n == 1 && raw.rfind("\xEF\xBB\xBF", 0) == 0) raw.erase(0, 3);
        const std::string line = spiceTrim(raw);
        const auto section = [&] {   // in a model and a circuit, [in] on a line of its own is a text put there
            static const char* own[] = { "[Kind]", "[Value ", "[Model]", "[Check ", "[Example " };
            return (where != Model && where != Check) || std::any_of(std::begin(own), std::end(own), [&](const char* s) { return line.rfind(s, 0) == 0; });
        };
        if (!line.empty() && line.front() == '[' && line.back() == ']' && section()) {
            const std::string inside = line.substr(1, line.size() - 2);
            const size_t sp = inside.find(' ');
            const std::string what = inside.substr(0, sp), key = sp == std::string::npos ? "" : spiceTrim(inside.substr(sp));
            head = true;
            if (what == "Kind") where = Kind;
            else if (what == "Model") where = Model;
            else if (what == "Example" && !key.empty()) where = Example, k.examples.push_back({ key, {} });
            else if (what == "Value" && !key.empty()) {
                where = Value;
                if (k.value(key) != nullptr) wrong("two values " + key);
                if (key != spiceLower(key) || !std::all_of(key.begin(), key.end(), [](char c) { return std::isalnum(static_cast<unsigned char>(c)); })) wrong("a value's name is small letters and digits: " + key);
                k.values.push_back({});
                k.values.back().key = key;
            } else if (what == "Check" && !key.empty()) {
                where = Check;
                if (k.value(key) == nullptr || k.check(key) != nullptr) wrong("[Check " + key + "] needs a [Value " + key + "] before it, and only one");
                k.checks.push_back({});
                k.checks.back().key = key;
            } else {
                wrong("no such section: " + line);
            }
            continue;
        }
        if (where == Model) {
            k.model += raw + "\n";
            continue;
        }
        const size_t eq = line.find('=');
        const std::string key = eq == std::string::npos ? "" : spiceTrim(line.substr(0, eq)), val = eq == std::string::npos ? "" : spiceTrim(line.substr(eq + 1));
        if (where == Check && !(head && (key == "how" || key == "within" || key == "take"))) {
            head = head && line.empty();
            if (!line.empty()) k.checks.back().deck += raw + "\n";
            continue;
        }
        if (line.empty() || line[0] == ';' || line[0] == '*') continue;
        if (eq == std::string::npos) {
            wrong("this is not KEY=VALUE: " + line);
        } else if (where == Kind) {
            if (key == "name") k.name = val;
            else if (key == "about") k.about = val;
            else if (key == "note") k.note = val;
            else if (key == "missing") k.missing = val;
            else if (key == "must") {
                const size_t semi = val.find(';'), more = val.find('>');
                if (semi == std::string::npos || more > semi) {
                    wrong("must=VALUE > VALUE; SENTENCE");
                } else {
                    KindRule r;
                    r.equal = val[more + 1] == '=';
                    r.more = spiceTrim(val.substr(0, more));
                    r.less = split(val.substr(more + (r.equal ? 2 : 1), semi - more - (r.equal ? 2 : 1)), '+');
                    r.says = spiceTrim(val.substr(semi + 1));
                    k.rules.push_back(r);
                }
            } else if (key == "order") k.order = std::atoi(val.c_str());
            else wrong("[Kind] has no " + key);
        } else if (where == Value) {
            KindValue& q = k.values.back();
            if (key == "ask") q.ask = val;
            else if (key == "unit") q.unit = val;
            else if (key == "typical") q.typical = manyLines(val);
            else if (key == "text") q.text = val;
            else if (key == "lines") q.lines = std::clamp(std::atoi(val.c_str()), 1, 12);
            else if (key == "look") q.look = val;
            else if (key == "range") {
                const size_t dots = val.find("..");
                if (dots == std::string::npos) wrong("range=LOW..HIGH");
                else q.low = std::atof(val.c_str()), q.high = std::atof(val.c_str() + dots + 2);
            } else if (key == "choices") {
                for (const std::string& c : split(val, ',')) {
                    const std::vector<std::string> f = split(c, ':');
                    if (f.empty()) continue;
                    KindChoice one;
                    one.label = f[0];
                    one.number = f.size() > 1 ? std::atof(f[1].c_str()) : 0;
                    one.word = f.size() > 2 ? f[2] : f[0];
                    q.choices.push_back(one);
                }
            } else {
                wrong("[Value] has no " + key);
            }
        } else if (where == Example) {
            if (k.value(key) == nullptr) wrong("the example has a value nobody asks for: " + key);
            k.examples.back().values[key] = manyLines(val);
        } else if (where == Check) {
            KindCheck& c = k.checks.back();
            if (key == "how") c.how = val;
            else if (key == "take") c.take = val;
            else {
                c.percent = 0;
                for (const std::string& w : split(val, ' ')) {
                    if (w.empty()) continue;
                    (w.back() == '%' ? c.percent : c.within) = std::atof(w.c_str());
                }
            }
        } else {
            wrong("text before the first [section]");
        }
    }
    n = 0;
    if (!error.empty()) return k;
    for (const KindValue& q : k.values) {
        if (!error.empty()) return k;
        double v = 0;
        std::string words;
        if (q.ask.empty()) error = "[Value " + q.key + "] has no ask=";
        else if (!q.text.empty() && q.text != "names" && q.text != "program" && q.text != "table") error = "[Value " + q.key + "] text= is names, program or table";
        else if (!q.text.empty()) error = q.typical.empty() ? "" : readKindWords(q, q.typical, words);
        else if (const std::string bad = readKindValue(q, q.typical, v); !bad.empty()) error = "[Value " + q.key + "] typical=" + q.typical + ": " + bad;
    }
    for (const KindExample& x : k.examples)
        for (const auto& [key, t] : x.values) {
            double v = 0;
            std::string words;
            if (const std::string bad = k.value(key)->text.empty() ? readKindValue(*k.value(key), t, v) : readKindWords(*k.value(key), t, words); !bad.empty()) error = "[Example " + x.name + "] " + bad;
        }
    for (const KindRule& r : k.rules)
        if (k.value(r.more) == nullptr || r.less.empty() || std::any_of(r.less.begin(), r.less.end(), [&](const std::string& l) { return k.value(l) == nullptr; })) error = "must= names a value it does not have: " + r.says;
    if (k.name.empty() || k.values.empty() || k.model.find("NAME") == std::string::npos) error = "a kind needs a name, values and a model of a part called NAME";
    return k;
}

std::vector<ComponentKind> readKindFolders(const std::vector<std::string>& folders, std::vector<std::string>& warnings) {
    namespace fs = std::filesystem;
    std::vector<ComponentKind> out;
    for (const std::string& folder : folders) {
        std::vector<fs::path> files;
        std::error_code ec;
        for (fs::directory_iterator it(fs::path(std::u8string(folder.begin(), folder.end())), ec), end; !ec && it != end; it.increment(ec))
            if (spiceLower(it->path().extension().string()) == ".txt") files.push_back(it->path());
        std::sort(files.begin(), files.end());
        for (const fs::path& f : files) {
            std::ifstream file(f, std::ios::binary);
            std::ostringstream all;
            all << file.rdbuf();
            std::string error;
            ComponentKind k = readKind(all.str(), error);
            if (!error.empty()) {
                const std::u8string u = f.filename().u8string();
                warnings.push_back("The kind of component " + std::string(u.begin(), u.end()) + " is not used: " + error);
                continue;
            }
            std::erase_if(out, [&](const ComponentKind& o) { return spiceLower(o.name) == spiceLower(k.name); });
            out.push_back(std::move(k));
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const ComponentKind& a, const ComponentKind& b) { return a.order != b.order ? a.order < b.order : a.name < b.name; });
    return out;
}

}  // namespace ohm
