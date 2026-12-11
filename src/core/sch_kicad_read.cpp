// src/core/sch_kicad_read.cpp - reads KiCad schematic files and works out their nets, see sch_kicad.h.
#include "sch_kicad.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <utility>

namespace ohm::kicad {

namespace {

/// An s-expression: a word, or a list whose first item is its name.
struct Sx {
    std::string s;
    std::vector<Sx> k;
    bool list = false;

    bool is(const char* name) const { return list && !k.empty() && k[0].s == name; }
    const Sx* get(const char* name) const {
        for (const Sx& c : k)
            if (c.is(name)) return &c;
        return nullptr;
    }
    std::string str(size_t n) const { return n < k.size() ? k[n].s : std::string(); }
    double num(size_t n) const { return n < k.size() ? std::strtod(k[n].s.c_str(), nullptr) : 0.0; }
    /// (name yes), or the bare word.
    bool yes(const char* name) const {
        if (const Sx* c = get(name)) return c->k.size() < 2 || c->str(1) == "yes";
        for (const Sx& c : k)
            if (!c.list && c.s == name) return true;
        return false;
    }
    std::string of(const char* name) const { const Sx* c = get(name); return c ? c->str(1) : std::string(); }
};

Sx parse(const std::string& t, const std::string& file) {
    Sx root;
    root.list = true;
    std::vector<Sx*> open{ &root };
    for (size_t p = 0; p < t.size();) {
        const char c = t[p];
        if (std::isspace(static_cast<unsigned char>(c))) {
            ++p;
        } else if (c == '(') {
            if (open.size() > 200) throw CircuitError(file + " is nested too deeply");
            open.back()->k.emplace_back();
            open.back()->k.back().list = true;
            open.push_back(&open.back()->k.back());
            ++p;
        } else if (c == ')') {
            if (open.size() == 1) throw CircuitError(file + " is not a KiCad schematic: a bracket too many");
            open.pop_back();
            ++p;
        } else {
            Sx word;
            if (c == '"') {
                for (++p; p < t.size() && t[p] != '"'; ++p) {
                    if (t[p] == '\\' && p + 1 < t.size()) {
                        ++p;
                        word.s += t[p] == 'n' ? '\n' : t[p] == 't' ? ' ' : t[p];
                    } else {
                        word.s += t[p];
                    }
                }
                ++p;
            } else {
                while (p < t.size() && !std::isspace(static_cast<unsigned char>(t[p])) && t[p] != '(' && t[p] != ')') word.s += t[p++];
            }
            open.back()->k.push_back(std::move(word));
        }
    }
    if (open.size() != 1 || root.k.empty() || !root.k[0].is("kicad_sch")) throw CircuitError(file + " is not a KiCad schematic (KiCad 6 or later)");
    return std::move(root.k[0]);
}

std::filesystem::path pathOf(const std::string& utf8) { return std::filesystem::path(std::u8string(utf8.begin(), utf8.end())); }
std::string textOf(const std::filesystem::path& p) { const std::u8string s = p.u8string(); return std::string(s.begin(), s.end()); }

long long units(double mm) { return std::llround(mm * 10000.0); }
At atOf(const Sx* x, size_t from = 1) { return x ? At{ units(x->num(from)), units(x->num(from + 1)) } : At{}; }

/// True when p is on the line from a to b, its ends included.
bool on(const At& p, const At& a, const At& b) {
    if (p.x < std::min(a.x, b.x) || p.x > std::max(a.x, b.x) || p.y < std::min(a.y, b.y) || p.y > std::max(a.y, b.y)) return false;
    const double cross = static_cast<double>(b.x - a.x) * static_cast<double>(p.y - a.y) - static_cast<double>(b.y - a.y) * static_cast<double>(p.x - a.x);
    return std::fabs(cross) < 1e4;
}

/// A symbol's turn and mirror: an offset of its library drawing (y up) on the screen (y down).
struct Turn {
    int angle = 0;
    bool mirrorX = false, mirrorY = false;
    At operator()(double px, double py) const {
        double x = px, y = -py;
        for (int k = 0; k < ((angle / 90) % 4 + 4) % 4; ++k) {   // a quarter turn counterclockwise on the screen
            const double t = y;
            y = -x;
            x = t;
        }
        if (mirrorX) y = -y;
        if (mirrorY) x = -x;
        return { units(x), units(y) };
    }
};

struct SheetPin {
    At at;
    int scope, child;
    std::string name;
};

class Reader {
public:
    Design d;

    void file(const std::string& path, const std::string& prefix, const std::string& ids, int depth) {
        if (depth > 20 || d.scopes.size() >= 200) throw CircuitError("The KiCad sheets are nested too deeply");
        std::ifstream in(pathOf(path), std::ios::binary);
        if (!in) throw CircuitError("Cannot read " + path);
        std::ostringstream ss;
        ss << in.rdbuf();
        const std::string name = textOf(pathOf(path).filename());
        const Sx x = parse(ss.str(), name);
        const int scope = static_cast<int>(d.scopes.size());
        d.scopes.push_back(prefix);
        const std::string here = depth == 0 ? "/" + x.of("uuid") : ids;
        if (const Sx* old = depth == 0 ? x.get("symbol_instances") : nullptr)   // KiCad 6
            for (const Sx& p : old->k)
                if (p.is("path")) refs_[p.str(1)] = { p.of("reference"), std::atoi(p.of("unit").c_str()) };
        const Sx* libs = x.get("lib_symbols");
        bool bus = false;
        for (const Sx& c : x.k) {
            if (c.is("symbol")) symbol(c, libs, scope, here);
            else if (c.is("wire")) wire(c, scope);
            else if (c.is("junction")) junctions_.push_back({ scope, atOf(c.get("at")) });
            else if (c.is("label") || c.is("global_label") || c.is("hierarchical_label")) tag(c, scope);
            else if (c.is("text")) d.texts.push_back({ scope, c.str(1), atOf(c.get("at")) });
            else if (c.is("bus")) bus = true;
        }
        if (bus && !busNoted_) {
            d.notes.push_back("The buses are not drawn; their nets are joined by their labels");
            busNoted_ = true;
        }
        for (const Sx& c : x.k) {
            if (!c.is("sheet")) continue;
            std::string title, target;
            for (const Sx& p : c.k)
                if (p.is("property")) {
                    if (p.str(1) == "Sheetname" || p.str(1) == "Sheet name") title = p.str(2);
                    if (p.str(1) == "Sheetfile" || p.str(1) == "Sheet file") target = p.str(2);
                }
            const std::string child = textOf(pathOf(path).parent_path() / pathOf(target));
            const int index = static_cast<int>(d.scopes.size());
            for (const Sx& p : c.k)
                if (p.is("pin")) sheetPins_.push_back({ atOf(p.get("at")), scope, index, p.str(1) });
            file(child, prefix + title + "/", here + "/" + c.of("uuid"), depth + 1);
        }
    }

    void nets();

private:
    struct Point {
        int scope;
        At at;
    };

    void wire(const Sx& c, int scope) {
        const Sx* pts = c.get("pts");
        if (!pts) return;
        std::vector<At> at;
        for (const Sx& p : pts->k)
            if (p.is("xy")) at.push_back(atOf(&p));
        for (size_t k = 0; k + 1 < at.size(); ++k)
            if (!(at[k] == at[k + 1])) d.wires.push_back({ scope, at[k], at[k + 1] });
    }

    void tag(const Sx& c, int scope) {
        Tag t;
        t.scope = scope;
        t.kind = c.is("label") ? Tag::Kind::Local : c.is("global_label") ? Tag::Kind::Global : Tag::Kind::Sheet;
        t.name = c.str(1);
        t.at = atOf(c.get("at"));
        const Sx* at = c.get("at");
        t.rot = (4 - static_cast<int>(std::lround((at ? at->num(3) : 0.0) / 90.0)) % 4) & 3;
        d.tags.push_back(std::move(t));
    }

    void symbol(const Sx& c, const Sx* libs, int scope, const std::string& ids) {
        Symbol s;
        s.scope = scope;
        s.lib = c.of("lib_id");
        s.at = atOf(c.get("at"));
        s.unit = c.get("unit") ? std::atoi(c.of("unit").c_str()) : 1;
        int style = c.get("convert") ? std::atoi(c.of("convert").c_str()) : c.get("body_style") ? std::atoi(c.of("body_style").c_str()) : 1;
        for (const Sx& p : c.k)
            if (p.is("property")) s.props[p.str(1)] = p.str(2);
        s.ref = s.prop("Reference");
        s.value = s.prop("Value");
        const std::string uuid = c.of("uuid");
        if (const Sx* inst = c.get("instances")) {
            for (const Sx& pr : inst->k)
                for (const Sx& pa : pr.k)
                    if (pa.is("path") && pa.str(1) == ids) {
                        s.ref = pa.of("reference");
                        if (pa.get("unit")) s.unit = std::atoi(pa.of("unit").c_str());
                    }
        } else {
            const size_t second = ids.find('/', 1);
            const auto it = refs_.find((second == std::string::npos ? std::string() : ids.substr(second)) + "/" + uuid);
            if (it != refs_.end()) {
                s.ref = it->second.first;
                if (it->second.second > 0) s.unit = it->second.second;
            }
        }
        s.skip = c.of("dnp") == "yes";
        s.excluded = c.of("exclude_from_sim") == "yes" || s.prop("Sim.Enable") == "0";
        Turn turn;
        if (const Sx* at = c.get("at")) turn.angle = static_cast<int>(std::lround(at->num(3)));
        if (const Sx* m = c.get("mirror")) {
            turn.mirrorX = m->str(1) == "x" || m->str(1) == "xy";
            turn.mirrorY = m->str(1) == "y" || m->str(1) == "xy" || m->str(2) == "y";
        }
        const At down = turn(0, -1);
        s.down = down.y > 0 ? 0 : down.x < 0 ? 1 : down.y < 0 ? 2 : 3;
        const std::string want = c.get("lib_name") ? c.of("lib_name") : s.lib;
        const Sx* lib = nullptr;
        if (libs)
            for (const Sx& l : libs->k)
                if (l.is("symbol") && l.str(1) == want) lib = &l;
        if (lib == nullptr) {
            d.notes.push_back(s.ref + ": the file does not hold its symbol " + want);
            return;
        }
        if (const Sx* pw = lib->get("power")) {
            s.power = true;
            s.localPower = pw->str(1) == "local";
        }
        for (const Sx& u : lib->k) {
            if (!u.is("symbol")) continue;
            const std::string& n = u.k.size() > 1 ? u.k[1].s : want;
            const size_t b = n.rfind('_'), a = b == std::string::npos || b == 0 ? std::string::npos : n.rfind('_', b - 1);
            if (a == std::string::npos) continue;
            const int unit = std::atoi(n.c_str() + a + 1), st = std::atoi(n.c_str() + b + 1);
            if ((unit != 0 && unit != s.unit) || (st != 0 && st != style)) continue;
            for (const Sx& p : u.k) {
                if (!p.is("pin")) continue;
                Pin pin;
                pin.kind = p.str(1);
                pin.hidden = p.yes("hide");
                pin.name = p.of("name");
                pin.number = p.of("number");
                const Sx* at = p.get("at");
                const At o = turn(at ? at->num(1) : 0.0, at ? at->num(2) : 0.0);
                pin.at = { s.at.x + o.x, s.at.y + o.y };
                s.pins.push_back(std::move(pin));
            }
        }
        d.symbols.push_back(std::move(s));
    }

    std::vector<Point> junctions_;
    std::vector<SheetPin> sheetPins_;
    std::map<std::string, std::pair<std::string, int>> refs_;
    bool busNoted_ = false;
};

bool groundName(const std::string& name) {
    std::string s;
    for (char c : name) s += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s == "0" || s == "VSS" || s.find("GND") != std::string::npos || s.find("EARTH") != std::string::npos;
}

void Reader::nets() {
    std::vector<int> up;
    const auto find = [&](int i) {
        while (up[static_cast<size_t>(i)] != i) i = up[static_cast<size_t>(i)] = up[static_cast<size_t>(up[static_cast<size_t>(i)])];
        return i;
    };
    const auto unite = [&](int a, int b) { up[static_cast<size_t>(find(a))] = find(b); };
    std::map<std::pair<int, At>, int> at;
    const auto el = [&](int scope, const At& p) {
        const auto [it, fresh] = at.try_emplace({ scope, p }, static_cast<int>(up.size()));
        if (fresh) up.push_back(it->second);
        return it->second;
    };
    std::map<std::string, int> named;
    const auto name = [&](const std::string& key, int e) {
        const auto [it, fresh] = named.try_emplace(key, e);
        if (!fresh) unite(it->second, e);
    };
    const auto global = [](const std::string& n) { return n == "0" ? std::string("G/GND") : "G/" + n; };
    const auto local = [](int scope, const std::string& n) { return std::to_string(scope) + "/" + n; };

    // Split the wires where something joins them: junctions, labels and the pins of sheets.
    std::vector<Point> joins = junctions_;
    for (const Tag& t : d.tags) joins.push_back({ t.scope, t.at });
    for (const SheetPin& p : sheetPins_) joins.push_back({ p.scope, p.at });
    for (const Point& j : joins) {
        const size_t count = d.wires.size();
        for (size_t k = 0; k < count; ++k) {
            const Segment w = d.wires[k];
            if (w.scope != j.scope || w.a == j.at || w.b == j.at || !on(j.at, w.a, w.b)) continue;
            d.wires[k].b = j.at;
            d.wires.push_back({ w.scope, j.at, w.b });
        }
    }
    for (const Segment& w : d.wires) unite(el(w.scope, w.a), el(w.scope, w.b));
    for (const Tag& t : d.tags) name(t.kind == Tag::Kind::Global ? global(t.name) : local(t.scope, t.name), el(t.scope, t.at));
    for (const SheetPin& p : sheetPins_) name(local(p.child, p.name), el(p.scope, p.at));
    for (const Symbol& s : d.symbols)
        for (const Pin& p : s.pins) {
            const int e = el(s.scope, p.at);
            if (s.power && s.lib.find("PWR_FLAG") == std::string::npos) name(s.localPower ? local(s.scope, s.value) : global(s.value), e);
            else if (!s.power && p.hidden && p.kind == "power_in") name(global(p.name), e);   // an old logic symbol's supply
        }

    std::map<int, int> index;   // element -> net
    const auto net = [&](int e) {
        const auto [it, fresh] = index.try_emplace(find(e), static_cast<int>(d.nets.size()));
        if (fresh) d.nets.emplace_back();
        return it->second;
    };
    for (Symbol& s : d.symbols)
        for (Pin& p : s.pins) p.net = net(el(s.scope, p.at));
    for (Segment& w : d.wires) w.net = net(el(w.scope, w.a));
    for (Tag& t : d.tags) t.net = net(el(t.scope, t.at));
    for (const int pass : { 0, 1 })   // global names first
        for (const auto& [key, e] : named) {
            const bool isGlobal = key.rfind("G/", 0) == 0;
            if (isGlobal != (pass == 0)) continue;
            const std::string n = key.substr(key.find('/') + 1);
            std::vector<std::string>& names = d.nets[static_cast<size_t>(net(e))].names;
            if (std::find(names.begin(), names.end(), n) == names.end()) names.push_back(n);
        }
    // Ground: the net called GND, else the ground-like one with the most pins.
    std::vector<int> pins(d.nets.size(), 0);
    for (const Symbol& s : d.symbols)
        for (const Pin& p : s.pins) ++pins[static_cast<size_t>(p.net)];
    int best = -1, score = -1;
    std::vector<std::string> other;
    for (size_t k = 0; k < d.nets.size(); ++k)
        for (const std::string& n : d.nets[k].names) {
            if (!groundName(n)) continue;
            const int value = pins[k] + (n == "GND" ? 1000000 : 0) - (n == "VSS" ? 1000 : 0);
            if (value > score) score = value, best = static_cast<int>(k);
            if (n != "VSS") other.push_back(n);
        }
    if (best >= 0) {
        d.nets[static_cast<size_t>(best)].ground = true;
        std::string rest;
        std::set<std::string> seen;
        for (const std::string& n : other)
            if (std::find(d.nets[static_cast<size_t>(best)].names.begin(), d.nets[static_cast<size_t>(best)].names.end(), n) == d.nets[static_cast<size_t>(best)].names.end() && seen.insert(n).second)
                rest += (rest.empty() ? "" : ", ") + n;
        if (!rest.empty()) d.notes.push_back("Kept apart from ground, as in KiCad: " + rest + " (join them with a wire or a small resistor if they should be ground)");
    }
}

}  // namespace

Design read(const std::string& path) {
    Reader r;
    r.file(path, "", "", 0);
    r.nets();
    return std::move(r.d);
}

}  // namespace ohm::kicad
