// src/core/sch_ltspice.cpp - reads LTspice's drawings (.asc) and symbols (.asy), see sch_deck.h.  A drawing's wires,
// flags and symbols become a kicad::Design, its symbols' SPICE lines and its directives go to a deck::Reader.
#include "sch_deck.h"
#include "sim_spice.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>

namespace ohm {

namespace {

using namespace deck;
using kicad::At;

struct Placing {
    std::string name, turn;
    long long x = 0, y = 0;
    std::map<std::string, std::string> attrs;
};

/// A name that SPICE can take: no blank and none of its marks.
std::string nodeName(const std::string& name) {
    std::string s = lower(name);
    for (char& c : s)
        if (static_cast<unsigned char>(c) <= ' ' || std::string("(){}=,;'\"*").find(c) != std::string::npos) c = '_';
    return s == "gnd" ? "0" : s;
}

class Drawing {
public:
    Drawing(Reader& r, std::string folder) : reader_(r), d_(r.d), dir_(std::move(folder)) {}

    void sheet(const std::string& path, const std::string& prefix, const std::map<std::string, std::string>& ports, int depth);
    std::set<std::string> missing;      ///< symbols without a file

private:
    const Shape* shape(const std::string& name) {
        const Shape* s = shapes_.find(dir_, name);
        if (s == nullptr) missing.insert(name);
        return s;
    }
    void symbol(const Placing& p, const Shape& s, const std::vector<At>& at, const std::vector<std::string>& nodes, const std::vector<char>& joined, int scope, const std::string& prefix, int depth);

    Reader& reader_;
    kicad::Design& d_;
    std::string dir_, path_;
    Shapes shapes_;
    int autos_ = 0;
};

/// LTspice's turns: a quarter turn clockwise each 90, then M mirrors left to right.
At turned(long long x, long long y, const std::string& turn) {
    const long long quarters = turn.size() > 1 ? num(turn.substr(1)) / 90 : 0;
    for (long long k = 0; k < (quarters & 3); ++k) {
        const long long t = x;
        x = -y;
        y = t;
    }
    if (!turn.empty() && turn[0] == 'M') x = -x;
    return { x, y };
}

At scaled(const At& a) { return { a.x * 6350 / 8, a.y * 6350 / 8 }; }   // 16 of LTspice's units are a grid step

bool onWire(const At& p, const At& a, const At& b) {
    if (p.x < std::min(a.x, b.x) || p.x > std::max(a.x, b.x) || p.y < std::min(a.y, b.y) || p.y > std::max(a.y, b.y)) return false;
    return (b.x - a.x) * (p.y - a.y) == (b.y - a.y) * (p.x - a.x);
}

void Drawing::sheet(const std::string& path, const std::string& prefix, const std::map<std::string, std::string>& ports, int depth) {
    path_ = path;
    std::string text;
    if (!readText(path, text)) throw CircuitError("the drawing " + path + " cannot be read");
    const std::vector<std::string> lines = linesOf(text);
    if (lines.empty() || lines[0].rfind("Version", 0) != 0) throw CircuitError("this is not a drawing of LTspice");
    const int scope = static_cast<int>(d_.scopes.size());
    d_.scopes.push_back(prefix);

    std::vector<std::pair<At, At>> wires;
    std::vector<std::pair<At, std::string>> flags;
    std::vector<Placing> placed;
    bool buses = false;
    for (const std::string& l : lines) {
        const std::vector<std::string> w = wordsOf(l, 6);
        if (w.empty()) continue;
        if (w[0] == "WIRE" && w.size() >= 5) wires.push_back({ { num(w[1]), num(w[2]) }, { num(w[3]), num(w[4]) } });
        else if (w[0] == "FLAG" && w.size() >= 4) flags.push_back({ { num(w[1]), num(w[2]) }, wordsOf(l, 4)[3] });
        else if (w[0] == "BUSTAP") buses = true;
        else if (w[0] == "SYMBOL" && l.size() > 7) {
            std::vector<std::string> all = wordsOf(l, 100);
            if (all.size() < 5) continue;
            Placing p;
            p.turn = all.back();
            p.y = num(all[all.size() - 2]);
            p.x = num(all[all.size() - 3]);
            for (size_t k = 1; k + 3 < all.size(); ++k) p.name += (k > 1 ? " " : "") + all[k];
            placed.push_back(std::move(p));
        } else if (w[0] == "SYMATTR" && w.size() >= 2 && !placed.empty()) {
            const std::vector<std::string> a = wordsOf(l, 3);
            placed.back().attrs[a[1]] = a.size() > 2 ? a[2] : std::string();
        } else if (w[0] == "TEXT" && w.size() >= 6) {
            std::string t = w[5], body;
            for (size_t k = 1; k < t.size(); ++k) {
                if (t[k] == '\\' && k + 1 < t.size() && t[k + 1] == 'n') body += '\n', ++k;
                else body += t[k];
            }
            const At at{ num(w[1]), num(w[2]) };
            if (t[0] == '!') reader_.directive(body, scope, scaled(at));
            else if (t[0] == ';') d_.texts.push_back({ scope, body, scaled(at) });
        }
    }
    if (buses) reader_.notes.push_back("The drawing has buses, whose nets are not taken apart");

    // The nets: points joined by wires, then by names.
    std::map<At, int> point;
    std::vector<int> up;
    const auto add = [&](const At& a) {
        const auto [it, fresh] = point.try_emplace(a, static_cast<int>(up.size()));
        if (fresh) up.push_back(it->second);
        return it->second;
    };
    const auto root = [&](int k) {
        while (up[static_cast<size_t>(k)] != k) k = up[static_cast<size_t>(k)] = up[static_cast<size_t>(up[static_cast<size_t>(k)])];
        return k;
    };
    const auto join = [&](int a, int b) { up[static_cast<size_t>(root(a))] = root(b); };
    struct Put { const Shape* shape; std::vector<At> at; };
    std::vector<Put> puts;
    std::map<At, int> ends;   // how many things meet at a point
    for (const Placing& p : placed) {
        Put q{ shape(p.name), {} };
        if (q.shape != nullptr) {
            for (const Shape::Pin& pin : q.shape->pins) {
                const At off = turned(pin.x, pin.y, p.turn);
                q.at.push_back({ p.x + off.x, p.y + off.y });
                add(q.at.back());
                ++ends[q.at.back()];
            }
            if (lower(stemOf(p.name)).find("jumper") != std::string::npos && q.at.size() == 2) {   // a wire, drawn so
                wires.push_back({ q.at[0], q.at[1] });
                q.shape = nullptr;
            }
        }
        puts.push_back(std::move(q));
    }
    for (const auto& [a, b] : wires) add(a), add(b);
    for (const auto& [a, name] : flags) add(a);
    for (const auto& [a, b] : wires) {
        const int k = add(a);
        for (const auto& [p, n] : point)
            if (onWire(p, a, b)) join(n, k), ends[p] += 2;
    }
    std::map<std::string, int> named;   // a name -> a point
    const auto keyOf = [&](const std::string& name) { const std::string n = nodeName(name); return n == "0" || n.rfind("$g_", 0) == 0 ? n : nodeName(prefix) + n; };
    for (const auto& [a, name] : flags) {
        const auto [it, fresh] = named.try_emplace(keyOf(name), point[a]);
        if (!fresh) join(point[a], it->second);
    }
    std::map<int, std::string> nodeOf;   // root -> the deck's node
    const auto give = [&](const std::string& key, const std::string& shown, int at) {
        std::string node = key;
        const auto port = ports.find(nodeName(shown));
        if (port != ports.end()) node = port->second;
        const auto [it, fresh] = nodeOf.try_emplace(root(at), node);
        if (!fresh && it->second != node && node == "0") it->second = node;
        if (port == ports.end() && it->second == node && node != "0") {
            kicad::Net& n = d_.nets[static_cast<size_t>(reader_.net(node))];
            if (n.names.empty()) n.names.push_back(prefix + (shown.rfind("$G_", 0) == 0 ? shown.substr(3) : shown));
        }
    };
    if (const auto zero = named.find("0"); zero != named.end()) give("0", "0", zero->second);
    for (const auto& [a, name] : flags) give(keyOf(name), name, point[a]);
    const auto node = [&](const At& a) {
        std::string& n = nodeOf[root(point[a])];
        if (n.empty()) n = "nx_" + std::to_string(++autos_);
        return n;
    };

    for (const auto& [a, b] : wires)
        if (!(a == b)) d_.wires.push_back({ scope, scaled(a), scaled(b), reader_.net(node(a)) });
    for (const auto& [a, name] : flags) {
        kicad::Tag t;
        t.scope = scope;
        t.name = name;
        t.at = scaled(a);
        t.net = reader_.net(node(a));
        t.rot = d_.nets[static_cast<size_t>(t.net)].ground ? 1 : 3;
        for (const auto& [p, q] : wires) {   // away from the wire that ends there
            if (!(p == a) && !(q == a)) continue;
            const At o = p == a ? q : p;
            t.rot = o.x < a.x ? 0 : o.x > a.x ? 2 : o.y < a.y ? 1 : 3;
            break;
        }
        d_.tags.push_back(std::move(t));
    }
    for (size_t k = 0; k < placed.size(); ++k) {
        if (puts[k].shape == nullptr) continue;
        std::vector<std::string> nodes;
        std::vector<char> joined;
        std::vector<At> at;
        for (const At& a : puts[k].at) {
            nodes.push_back(node(a));
            joined.push_back(ends[a] > 1 || std::any_of(flags.begin(), flags.end(), [&](const auto& f) { return f.first == a; }));
            at.push_back(scaled(a));
        }
        symbol(placed[k], *puts[k].shape, at, nodes, joined, scope, prefix, depth);
    }
    for (size_t k = 0; k < placed.size(); ++k)
        if (puts[k].shape == nullptr && missing.count(placed[k].name) != 0) d_.texts.push_back({ scope, placed[k].attrs["InstName"] + " " + placed[k].name, scaled({ placed[k].x, placed[k].y }) });
}

void Drawing::symbol(const Placing& p, const Shape& s, const std::vector<At>& at, const std::vector<std::string>& nodes, const std::vector<char>& joined, int scope, const std::string& prefix, int depth) {
    const auto attr = [&](const char* name) {
        const auto a = p.attrs.find(name);
        if (a != p.attrs.end()) return a->second == "\"\"" ? std::string() : a->second;
        const auto b = s.attrs.find(name);
        return b != s.attrs.end() ? b->second : std::string();
    };
    const std::string inst = attr("InstName"), letters = attr("Prefix");
    std::string base = p.name;
    std::replace(base.begin(), base.end(), '\\', '/');
    if (inst.empty() && letters.empty()) return;   // a frame, a logo

    const std::string sub = joinPath(dir_, base + ".asc");
    if ((s.block || letters.empty()) && attr("SpiceModel").empty() && attr("ModelFile").empty() && lower(stemOf(sub)) != lower(stemOf(path_)) && fileThere(sub)) {   // a drawing in the drawing
        if (depth > 8) throw CircuitError("the drawings hold each other");
        std::map<std::string, std::string> ports;
        for (size_t k = 0; k < s.pins.size(); ++k) ports[nodeName(s.pins[k].name)] = nodes[k];
        const std::string back = path_;
        sheet(sub, prefix + inst + "_", ports, depth + 1);
        path_ = back;
        return;
    }
    if (letters.empty()) return;

    Item item;
    item.ref = prefix + inst;
    const char letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letters[0])));
    const std::string value = attr("Value"), value2 = attr("Value2"), model = attr("SpiceModel"), more = attr("SpiceLine") + " " + attr("SpiceLine2");
    std::string name = item.ref;
    if (std::tolower(static_cast<unsigned char>(name.empty() ? 'x' : name[0])) != letter) name = std::string(1, letter) + "_" + name;
    for (char& c : name) c = c == '+' ? 'p' : c == '-' ? 'n' : c;   // +VS and -VS stay two
    for (char& c : name)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_') c = '_';
    item.line = name;
    item.symbol.scope = scope;
    item.symbol.ref = item.ref;
    item.symbol.lib = base;
    item.symbol.at = at.empty() ? scaled({ p.x, p.y }) : at[0];

    std::vector<std::string> order = nodes;
    if (letter == 'a') {   // eight pins, what is not drawn or not connected on the common one
        std::string com = "0";
        for (size_t k = 0; k < s.pins.size(); ++k)
            if (s.pins[k].order == 8 && joined[k]) com = nodes[k];
        item.pins.assign(8, { com, {} });
        for (size_t k = 0; k < s.pins.size(); ++k)
            if (s.pins[k].order >= 1 && s.pins[k].order <= 8 && joined[k])
                item.pins[static_cast<size_t>(s.pins[k].order) - 1] = { nodes[k], { reader_.net(nodes[k]), true, at[k] } };
    } else {
        for (size_t k = 0; k < s.pins.size(); ++k) item.pins.push_back({ nodes[k], { reader_.net(nodes[k]), true, at[k] } });
    }
    for (size_t k = 0; k < s.pins.size(); ++k) {
        kicad::Pin pin;
        pin.number = std::to_string(s.pins[k].order);
        pin.name = s.pins[k].name;
        const std::string n = lower(pin.name);
        pin.kind = n == "out" || n == "vout" || n == "output" || n == "q" ? "output" : "passive";
        pin.at = at[k];
        pin.net = reader_.net(nodes[k]);
        item.symbol.pins.push_back(std::move(pin));
    }
    for (const Item::Pin& q : item.pins) item.line += " " + q.node;

    const auto isFile = [](const std::string& t) { const size_t dot = t.rfind('.'); return dot != std::string::npos && dot + 4 == t.size(); };
    if (letter == 'x') {
        for (const Shape::Pin& q : s.pins) item.shape.push_back({ q.x, q.y });
        item.file = attr("ModelFile");
        std::string called, rest;
        if (!model.empty() && isFile(model)) item.file = model;
        else called = model;
        const auto words = [&](const std::string& t, bool mayName) {
            for (const std::string& q : spiceTokens(spiceTightEquals(t))) {
                if (q.find('=') != std::string::npos) rest += " " + q;
                else if (mayName && called.empty()) called = q;
            }
        };
        const bool valueOnDrawing = !attr("Value").empty() && p.attrs.count("Value") != 0;
        if (valueOnDrawing && p.attrs.count("Value2") == 0 && value.find('=') == std::string::npos) words(value, true), words(value2, false);
        else words(value2, true), words(value, true);
        words(more, false);
        if (called.empty()) called = stemOf(base + ".asy");
        item.symbol.value = called;
        item.line += " " + called + rest;
    } else {
        item.symbol.value = value;
        std::string text = letter == 'a' ? model + " " + value + " " + value2 + " " + more : value + " " + value2 + " " + more;
        if (letter == 'a') std::replace(text.begin(), text.end(), ',', ' ');
        text = spiceTrim(text);
        if ((letter == 'v' || letter == 'i') && text.empty()) text = "0";
        item.line += " " + text;
    }
    d_.symbols.push_back(item.symbol);
    reader_.add(std::move(item));
}

}  // namespace

KicadImport importLtspice(const std::string& path, const Library& lib) {
    kicad::Design d;
    Reader reader(d, folderOf(path), lib);
    Drawing drawing(reader, folderOf(path));
    drawing.sheet(path, "", {}, 0);
    std::vector<Analysis> analyses;
    kicad::Parts parts = reader.parts(analyses);
    if (!drawing.missing.empty()) {
        std::vector<std::string> all(drawing.missing.begin(), drawing.missing.end());
        parts.notes.push_back("These symbols are neither beside the drawing nor in an LTspice on this computer: " + kicad::listed(all, 20));
        if (parts.placed.empty()) throw CircuitError("none of its symbols is known: " + kicad::listed(all, 10));
    }
    KicadImport r = drawDesign(std::move(d), parts, stemOf(path), "LTspice");
    r.schematic.analyses = std::move(analyses);
    kicad::timeBase(r.schematic, parts);
    return r;
}

}  // namespace ohm
