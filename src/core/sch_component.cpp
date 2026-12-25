// src/core/sch_component.cpp - component.h: finds the part in a SPICE text, makes one definition of it with everything
// it uses inside, tries it in the simulator, and writes the library file.
#include "component.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>
#include <sstream>
#include "sim_spice.h"

namespace ohm {

namespace {

const char kMade[] = "* Made with Melange's component editor";

std::string firstWords(const std::string& line, std::string& second) {
    std::istringstream in(line);
    std::string first;
    in >> first >> second;
    return spiceLower(first);
}

/// One .subckt block or .model line at the top of a text, as its lines.
struct Block {
    bool subckt = false;
    std::string name;                   ///< as written
    std::vector<std::string> lines;
    std::string note;                   ///< the comment line right before it
};
struct Parts {
    std::vector<Block> blocks;
    std::vector<std::string> loose;     ///< .param and the like, outside every block
    std::vector<std::string> comments;  ///< outside every block, without those that are notes
};

bool isComment(const std::string& l) { return !l.empty() && l[0] == '*' && spiceLower(l).rfind("*.drawing", 0) != 0; }

Parts partsOf(const std::string& text) {
    Parts p;
    std::istringstream in(text);
    int depth = 0;
    bool more = false;      // a + line belongs to the last .model ...
    bool moreLoose = false; // ... or to the last loose line
    bool notes = false;     // the line before was a comment
    for (std::string line; std::getline(in, line);) {
        const size_t at = line.find_first_not_of(" \t");
        const std::string l = at == std::string::npos ? std::string() : line.substr(at);
        std::string name;
        const std::string word = firstWords(l, name);
        if (depth > 0) {
            p.blocks.back().lines.push_back(line);
            if (word == ".subckt") ++depth;
            if (word == ".ends" && --depth == 0) more = moreLoose = false;
            notes = false;
            continue;
        }
        if (word == ".subckt" || word == ".model") {
            Block b;
            b.subckt = word == ".subckt";
            b.name = name.substr(0, name.find('('));
            b.lines.push_back(line);
            if (notes && p.comments.back().rfind("* ", 0) == 0 && p.comments.back().rfind("* -", 0) != 0) {
                b.note = p.comments.back().substr(2);
                p.comments.pop_back();
            }
            p.blocks.push_back(std::move(b));
            depth = word == ".subckt" ? 1 : 0;
            more = word == ".model";
            moreLoose = false;
        } else if (!l.empty() && l[0] == '+') {
            if (more) p.blocks.back().lines.push_back(line);
            else if (moreLoose) p.loose.push_back(line);
        } else if (isComment(l)) {
            if (l.rfind(kMade, 0) != 0) p.comments.push_back(l);
            notes = l.rfind(kMade, 0) != 0;
            continue;
        } else if (word == ".param" || word == ".params" || word == ".func") {
            p.loose.push_back(line);
            moreLoose = true;
            more = false;
        } else {
            more = moreLoose = false;   // a title, .end, a test circuit: not the part's
        }
        notes = false;
    }
    while (!p.comments.empty() && p.comments.front().find_first_not_of("* \t") == std::string::npos) p.comments.erase(p.comments.begin());
    while (!p.comments.empty() && p.comments.back().find_first_not_of("* \t") == std::string::npos) p.comments.pop_back();
    return p;
}

std::set<std::string> wordsOf(const Block& b) {
    std::set<std::string> out;
    for (size_t k = 1; k < b.lines.size(); ++k)
        for (const std::string& t : spiceTokens(spiceLower(b.lines[k]))) out.insert(t);
    return out;
}

/// The blocks a definition uses, directly or through another one, in the text's order.
std::vector<const Block*> usedBy(const Parts& p, const Block& main) {
    std::set<const Block*> in{ &main };
    std::vector<const Block*> todo{ &main };
    while (!todo.empty()) {
        const std::set<std::string> words = wordsOf(*todo.back());
        todo.pop_back();
        for (const Block& b : p.blocks)
            if (words.count(spiceLower(b.name)) != 0 && in.insert(&b).second) todo.push_back(&b);
    }
    std::vector<const Block*> out;
    for (const Block& b : p.blocks)
        if (&b != &main && in.count(&b) != 0) out.push_back(&b);
    return out;
}

std::string renamed(const std::string& line, const std::string& from, const std::string& to) {
    const size_t dot = line.find('.'), at = line.find(from, line.find_first_of(" \t", dot));
    return at == std::string::npos ? line : line.substr(0, at) + to + line.substr(at + from.size());
}

/// The one self-contained definition or model line, without its drawing; "" for a block that never ends.
std::string bodyOf(const Parts& p, const Block& main, const std::string& name, const std::string& drawing) {
    std::string out;
    if (!main.subckt) {
        for (size_t k = 0; k < main.lines.size(); ++k) out += (k == 0 ? renamed(main.lines[k], main.name, name) : main.lines[k]) + "\n";
        return out;
    }
    size_t body = 1;   // after the first line's + lines
    while (body < main.lines.size() && main.lines[body].find_first_not_of(" \t") != std::string::npos && main.lines[body][main.lines[body].find_first_not_of(" \t")] == '+') ++body;
    for (size_t k = 0; k < body; ++k) out += (k == 0 ? renamed(main.lines[k], main.name, name) : main.lines[k]) + "\n";
    if (!drawing.empty()) out += drawing + "\n";
    for (const std::string& l : p.loose) out += l + "\n";
    for (const Block* b : usedBy(p, main))
        for (const std::string& l : b->lines) out += l + "\n";
    for (size_t k = body; k < main.lines.size(); ++k) {
        const std::string low = spiceLower(main.lines[k]);
        if (low.rfind(".drawing", 0) == 0 || low.rfind("*.drawing", 0) == 0) continue;
        out += (k + 1 == main.lines.size() && low.find(".ends") != std::string::npos ? ".ends " + name : main.lines[k]) + "\n";
    }
    return out;
}

const Block* blockOf(const Parts& p, const ComponentDraft& d) {
    if (d.chosen < 0 || d.chosen >= static_cast<int>(d.choices.size())) return nullptr;
    for (const Block& b : p.blocks)
        if (b.name == d.choices[static_cast<size_t>(d.chosen)]) return &b;
    return nullptr;
}

/// The message of a warning without the "line 12: " and ".subckt at line 3: " that count lines nobody sees.
std::string plainly(std::string w) {
    const std::string head = ".subckt at line ";
    if (w.rfind(head, 0) == 0) {
        const size_t c = w.find(": ");
        if (c != std::string::npos) w = w.substr(c + 2);
    }
    return w;
}

}  // namespace

std::string tidySpiceText(const std::string& text) {
    static const std::pair<const char*, const char*> k[] = { { "\r\n", "\n" }, { "\r", "\n" }, { "\xC2\xB5", "u" }, { "\xCE\xBC", "u" }, { "\xE2\x88\x92", "-" }, { "\xE2\x80\x93", "-" },
                                                              { "\xC2\xA0", " " }, { "\xEF\xBB\xBF", "" }, { "\xE2\x84\xA6", "" }, { "\xCE\xA9", "" } };
    std::string s = text;
    for (const auto& [from, to] : k)
        for (size_t at = 0; (at = s.find(from, at)) != std::string::npos; at += std::string(to).size()) s.replace(at, std::string(from).size(), to);
    return s;
}

std::string componentNameError(const std::string& name) {
    if (name.empty()) return "Give the component a name";
    if (name.size() > 40) return "A component's name has at most 40 characters";
    for (const char c : name)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-' && c != '+') return "A component's name has only letters, digits, _ + and -, no spaces";
    if (!std::isalnum(static_cast<unsigned char>(name[0]))) return "A component's name starts with a letter or a digit";
    static const char* taken[] = { "con", "prn", "aux", "nul" };   // Windows allows no file of these names
    const std::string low = spiceLower(name);
    for (const char* t : taken)
        if (low == t) return "Windows keeps the name " + name + " for itself; choose another";
    if (low.size() == 4 && (low.rfind("com", 0) == 0 || low.rfind("lpt", 0) == 0) && std::isdigit(static_cast<unsigned char>(low[3]))) return "Windows keeps the name " + name + " for itself; choose another";
    return {};
}

void readComponent(ComponentDraft& d) {
    const std::vector<std::string> before = d.pins;
    d.pins.clear();
    d.choices.clear();
    d.warnings.clear();
    d.type.clear();
    d.error.clear();
    if (d.text.find_first_not_of(" \t\r\n") == std::string::npos) {
        d.error = "It needs a SPICE model";
        return;
    }
    if (d.text.find("LTspice Encrypted") != std::string::npos || spiceLower(d.text).find("$cdnencstart") != std::string::npos) {
        d.error = "This model is encrypted: only its maker's own program can read it";
        return;
    }
    const Parts p = partsOf(d.text);
    bool anySubckt = false;
    std::set<std::string> inner;
    for (const Block& b : p.blocks) {
        anySubckt = anySubckt || b.subckt;
        if (!b.subckt) continue;
        for (const std::string& w : wordsOf(b))
            if (w != spiceLower(b.name)) inner.insert(w);
    }
    for (int all = 0; all < 2 && d.choices.empty(); ++all)   // those no other one uses; if every one is used, all
        for (const Block& b : p.blocks)
            if (b.subckt == anySubckt && !b.name.empty() && (all != 0 || inner.count(spiceLower(b.name)) == 0) &&
                std::find(d.choices.begin(), d.choices.end(), b.name) == d.choices.end())
                d.choices.push_back(b.name);
    if (d.choices.empty()) {
        d.error = "There is no .SUBCKT and no .MODEL line in this text, so it is not a SPICE model";
        return;
    }
    d.chosen = std::clamp(d.chosen, 0, static_cast<int>(d.choices.size()) - 1);
    const Block& main = *blockOf(p, d);
    if (main.subckt && (main.lines.size() < 2 || spiceLower(main.lines.back()).find(".ends") == std::string::npos)) {
        d.error = main.name + " has no .ENDS line: the end of the model is missing";
        return;
    }
    const Library lib = readLibrary(bodyOf(p, main, "mine", "") );
    for (const std::string& w : lib.warnings) d.warnings.push_back(plainly(w));
    if (main.subckt ? lib.subckts.empty() : lib.models.empty()) {
        d.error = d.warnings.empty() ? "Melange cannot read " + main.name : d.warnings.back();
        if (!d.warnings.empty()) d.warnings.pop_back();
        for (size_t at; (at = d.error.find("mine")) != std::string::npos;) d.error.replace(at, 4, main.name);
        return;
    }
    if (d.name.empty()) d.name = main.name;
    if (d.note.empty() && main.note.find('|') == std::string::npos && spiceLower(main.note).rfind("connections", 0) != 0) d.note = main.note;
    if (!main.subckt) {
        d.type = lib.models[0].type;
        d.drawing = {};
        return;
    }
    d.type = "X";
    d.pins = lib.subckts[0].pins;
    int depth = 0;   // what the text uses without having it came from Melange's library
    for (const SpiceLogical& l : spiceLogicalLines(lib.subckts[0].text, nullptr)) {
        const std::vector<std::string> t = spiceTokens(l.text);
        if (t.empty()) continue;
        const std::string word = spiceLower(t[0]);
        if (word == ".ends") --depth;
        if (word != ".subckt" || t.size() < 2 || ++depth != 2) continue;
        if (spiceLower(d.text).find(".subckt " + spiceLower(t[1])) == std::string::npos) d.warnings.push_back(t[1] + " is taken from Melange's library");
    }
    if (d.pins == before && d.drawing.pins.size() == d.pins.size()) return;   // the person's drawing still fits
    std::string all;
    for (const std::string& l : main.lines) all += l + "\n";
    Subcircuit asWritten = lib.subckts[0];
    asWritten.text = all;
    d.drawing = drawingOf(asWritten);
    const int left = drawnLeft(asWritten);
    if (!d.drawing.has()) {
        d.drawing = guessDrawing(d.pins);
        for (PinSpot& spot : d.drawing.pins)   // as the text writes them, capitals and all
            for (const std::string& t : spiceTokens(spiceLogicalLines(all, nullptr).at(0).text))
                if (spiceLower(t) == spot.label) spot.label = t;
    }
    if (left >= 0)
        for (size_t k = 0; k < d.pins.size(); ++k) {
            const int n = static_cast<int>(k);
            d.drawing.pins[k].side = n < left ? 'L' : 'R';
            d.drawing.pins[k].slot = n < left ? n : n - left;
        }
}

std::string writeComponent(const ComponentDraft& d) {
    const Parts p = partsOf(d.text);
    const Block* main = blockOf(p, d);
    if (main == nullptr) return {};
    std::string out = std::string(kMade) + ".  Right-click the part and choose Edit as my own component, or change it here.\n";
    for (const std::string& c : p.comments) out += c + "\n";
    out += "\n";
    std::string note = d.note;
    std::replace(note.begin(), note.end(), '\n', ' ');
    if (!note.empty()) out += "* " + note + "\n";
    return out + bodyOf(p, *main, d.name, main->subckt ? drawingLine(d.drawing) : std::string());
}

ChipDrawing guessDrawing(const std::vector<std::string>& pins) {
    ChipDrawing d;
    int count[4] = {};
    const std::string sides = "LRTB";
    const auto one = [](const std::string& s, std::initializer_list<const char*> names) { return std::any_of(names.begin(), names.end(), [&](const char* n) { return s == n; }); };
    for (const std::string& pin : pins) {
        PinSpot p;
        p.label = pin;
        std::string s;
        for (const char c : spiceLower(pin))
            if (c != '_') s += c;
        while (s.size() > 1 && std::isdigit(static_cast<unsigned char>(s.back())) != 0) s.pop_back();   // vcc2, out1
        if (one(s, { "vcc", "vdd", "vs+", "v+", "vp", "vpos", "vbat", "avdd", "dvdd", "vccp" })) p.side = 'T';
        else if (one(s, { "vee", "vss", "vs-", "v-", "vn", "vneg", "gnd", "agnd", "dgnd", "pgnd", "com", "0" })) p.side = 'B';
        else if (s.rfind("out", 0) == 0 || one(s, { "vo", "vout", "q", "qn", "qb", "sw", "o" })) p.side = 'R';
        d.pins.push_back(p);
    }
    size_t left = 0, right = 0;
    for (const PinSpot& p : d.pins) left += p.side == 'L', right += p.side == 'R';
    if (right == 0 && left > 1) {   // no name says what comes out: the second half of them on the right
        size_t seen = 0;
        for (PinSpot& p : d.pins)
            if (p.side == 'L' && seen++ >= (left + 1) / 2) p.side = 'R';
    }
    for (PinSpot& p : d.pins) p.slot = count[sides.find(p.side)]++;
    if (isOpAmp(pins)) ampDrawing(pins, d);
    return d;
}

std::string ampDrawing(const std::vector<std::string>& pins, ChipDrawing& d) {
    if (pins.size() != 5 && pins.size() != 3) return "An op-amp's triangle has 3 pins, or 5 with its supplies; this has " + std::to_string(pins.size());
    // The usual order of a maker's model: in+ in- V+ V- out; names that say more come first.
    static const std::pair<char, int> usual5[] = { { 'L', 1 }, { 'L', 0 }, { 'T', 0 }, { 'B', 0 }, { 'R', 0 } };
    static const std::pair<char, int> usual3[] = { { 'L', 1 }, { 'L', 0 }, { 'R', 0 } };
    std::vector<std::pair<char, int>> free(pins.size() == 5 ? usual5 : usual3, (pins.size() == 5 ? usual5 + 5 : usual3 + 3));
    std::vector<std::pair<char, int>> at(pins.size(), { '?', 0 });
    for (size_t k = 0; k < pins.size(); ++k) {
        const std::string s = spiceLower(pins[k]);
        std::pair<char, int> want{ '?', 0 };
        const char end = s.empty() ? ' ' : s.back();
        const ChipDrawing g = guessDrawing({ pins[k] });
        if (s.find("in") != std::string::npos && (end == '+' || end == 'p')) want = { 'L', 1 };
        else if (s.find("in") != std::string::npos && (end == '-' || end == 'n' || end == 'm') && s != "in") want = { 'L', 0 };
        else if (g.pins[0].side != 'L') want = { g.pins[0].side, 0 };
        const auto it = std::find(free.begin(), free.end(), want);
        if (it != free.end()) at[k] = want, free.erase(it);
    }
    for (auto& a : at)
        if (a.first == '?') a = free.front(), free.erase(free.begin());
    d.shape = ChipDrawing::Shape::Amp;
    d.pins.resize(pins.size());
    for (size_t k = 0; k < pins.size(); ++k) {
        d.pins[k].side = at[k].first;
        d.pins[k].slot = at[k].second;
        if (d.pins[k].label.empty()) d.pins[k].label = pins[k];
    }
    return {};
}

void movePin(ChipDrawing& d, size_t k, char side, int slot) {
    if (k >= d.pins.size() || std::string("LRTB").find(side) == std::string::npos) return;
    PinSpot& p = d.pins[k];
    if (d.shape == ChipDrawing::Shape::Amp) {
        slot = side == 'L' ? std::clamp(slot, 0, 1) : 0;
        for (PinSpot& o : d.pins)
            if (o.side == side && o.slot == slot) {
                std::swap(o.side, p.side);
                std::swap(o.slot, p.slot);
                return;
            }
        return;   // a triangle without supplies has no place there
    }
    const auto order = [&](char s) {
        std::vector<PinSpot*> on;
        for (PinSpot& o : d.pins)
            if (&o != &p && o.side == s) on.push_back(&o);
        std::sort(on.begin(), on.end(), [](const PinSpot* a, const PinSpot* b) { return a->slot < b->slot; });
        return on;
    };
    const char from = p.side;
    std::vector<PinSpot*> to = order(side);
    p.side = side;
    to.insert(to.begin() + std::clamp(slot, 0, static_cast<int>(to.size())), &p);
    for (size_t i = 0; i < to.size(); ++i) to[i]->slot = static_cast<int>(i);
    if (from == side) return;
    const std::vector<PinSpot*> rest = order(from);
    for (size_t i = 0; i < rest.size(); ++i) rest[i]->slot = static_cast<int>(i);
}

}  // namespace ohm
