// src/core/sim_library.cpp - readLibrary and the rest of library.h.  A .model becomes a part's parameters by reading
// it with the SPICE reader together with one part that uses it; a .subckt is kept when an instance of it flattens.
#include "library.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <set>
#include <sstream>
#include "sim_spice.h"
#include "sim_system.h"

namespace ohm {
namespace {

std::string lowerOf(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

/// A part line that uses the model, by the model's SPICE type; "" for a type no part has.
std::string partLine(const std::string& type, const std::string& name) {
    if (type == "d") return "d1 a 0 " + name;
    if (type == "npn" || type == "pnp") return "q1 c b 0 " + name;
    if (type == "nmos" || type == "pmos") return "m1 d g 0 0 " + name;
    if (type == "vdmos" || type == "vdmosn" || type == "vdmosp") return "m1 d g 0 " + name;
    if (type == "njf" || type == "pjf") return "j1 d g 0 " + name;
    return "";
}

/// The SPICE type of a .model line: the word before '(' or the third token.
std::string modelType(const std::vector<std::string>& t) {
    if (t.size() < 3) return "";
    const std::string w = t[2];
    const size_t paren = w.find('(');
    return paren == std::string::npos ? w : w.substr(0, paren);
}

/// The definition an X line names: the last word before its parameters.
std::string subcktOf(const std::vector<std::string>& t) {
    size_t k = 1;
    while (k < t.size() && t[k] != "params:" && t[k].find('=') == std::string::npos) ++k;
    if (k < t.size() && t[k][0] == '=') --k;   // "a = 1"
    return k > 1 ? t[k - 1] : std::string();
}

/// What each model and definition is: the comment line right before it ("* NPN transistor, 40 V"; "* ---" and "* ===" are headings).
std::map<std::string, std::string> readNotes(const std::string& text) {
    std::map<std::string, std::string> out;
    std::istringstream in(text);
    std::string note;
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("* ", 0) == 0 && line.rfind("* -", 0) != 0 && line.rfind("* ==", 0) != 0) {
            note = line.substr(2);
            continue;
        }
        if (!note.empty() && !line.empty() && line[0] == '.') {
            std::istringstream words(line);
            std::string dot, name;
            words >> dot >> name;
            dot = lowerOf(dot);
            if (dot == ".model" || dot == ".subckt") out[lowerOf(name)] = note;
        }
        note.clear();
    }
    return out;
}

/// The headings that stand before each model and definition: "* === Op-amps" its group, "* --- Audio: all duals" its section.
/// What is inside a definition is its own.
std::map<std::string, PartPlace> readPlaces(const std::string& text) {
    std::map<std::string, PartPlace> out;
    PartPlace now;
    int depth = 0;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        if (line.size() < 3) continue;
        if (line[0] == '*' && line[1] == ' ' && (line.rfind("* ===", 0) == 0 || line.rfind("* ---", 0) == 0)) {
            const size_t from = line.find_first_not_of(line[2] == '=' ? "= " : "- ", 2);
            std::string name = from == std::string::npos ? std::string() : line.substr(from, line.find(':', from) - from);
            while (!name.empty() && (name.back() == ' ' || name.back() == '\r' || name.back() == '=' || name.back() == '-')) name.pop_back();
            if (line[2] == '=') now.group = name, now.section.clear();
            else now.section = name;
        } else if (line[0] == '.') {
            std::istringstream words(line);
            std::string dot, name;
            words >> dot >> name;
            dot = lowerOf(dot);
            if ((dot == ".model" || dot == ".subckt") && depth == 0) out[lowerOf(name)] = now;
            if (dot == ".subckt") ++depth;
            else if (dot == ".ends") depth = std::max(0, depth - 1);
        }
    }
    return out;
}

Library& theStandard() {
    static Library lib;
    return lib;
}

}  // namespace

const Library& standardLibrary() { return theStandard(); }
void setStandardLibrary(Library lib) { theStandard() = std::move(lib); }

const LibraryModel* Library::model(const std::string& name) const {
    const std::string want = lowerOf(name);
    for (const LibraryModel& m : models)
        if (lowerOf(m.name) == want) return &m;
    return nullptr;
}

const Subcircuit* Library::subckt(const std::string& name) const {
    const std::string want = lowerOf(name);
    for (const Subcircuit& s : subckts)
        if (s.name == want) return &s;
    return nullptr;
}

const std::string& Library::note(const std::string& name) const {
    static const std::string none;
    const auto it = notes.find(lowerOf(name));
    return it == notes.end() ? none : it->second;
}

const PartPlace& Library::place(const std::string& name) const {
    static const PartPlace none;
    const auto it = places.find(lowerOf(name));
    return it == places.end() ? none : it->second;
}

void Library::add(const Library& other) {
    for (const LibraryModel& m : other.models) {
        const LibraryModel* old = model(m.name);
        if (old != nullptr) models[static_cast<size_t>(old - models.data())] = m;
        else models.push_back(m);
    }
    for (const Subcircuit& s : other.subckts) {
        const Subcircuit* old = subckt(s.name);
        if (old != nullptr) subckts[static_cast<size_t>(old - subckts.data())] = s;
        else subckts.push_back(s);
    }
    for (const auto& [name, text] : other.notes) notes[name] = text;
    for (const auto& [name, at] : other.places) places[name] = at;
    importNames.insert(importNames.begin(), other.importNames.begin(), other.importNames.end());
    leds.lines.insert(leds.lines.begin(), other.leds.lines.begin(), other.leds.lines.end());
    if (other.leds.usual > 0) leds.usual = other.leds.usual;
    for (const RealKind& k : other.realKinds) {
        auto it = std::find_if(realKinds.begin(), realKinds.end(), [&](const RealKind& o) { return o.type == k.type && o.name == k.name; });
        if (it != realKinds.end()) *it = k;
        else realKinds.push_back(k);
    }
    warnings.insert(warnings.end(), other.warnings.begin(), other.warnings.end());
}

std::string subcktTitle(const Subcircuit& s) {
    if (spiceLower(s.text.substr(0, 8)) == ".subckt ") {   // as nearly always: no need to read the rest
        const size_t from = s.text.find_first_not_of(" \t", 8);
        if (from != std::string::npos && s.text[from] != '\n' && s.text[from] != '\r') return s.text.substr(from, s.text.find_first_of(" \t\r\n;", from) - from);
    }
    for (const SpiceLogical& l : spiceLogicalLines(s.text, nullptr)) {
        const std::vector<std::string> t = spiceTokens(l.text);
        if (t.size() > 1 && spiceLower(t[0]) == ".subckt") return t[1];
    }
    return s.name;
}

void applyModel(Component& c, const LibraryModel& m) {
    c.params = m.params;
    c.model = m.name;
}

Library readLibrary(const std::string& text, const std::string& dir, const Library* others) {
    Library lib;
    lib.notes = readNotes(text);
    lib.places = readPlaces(text);
    std::vector<SpiceLogical> lines;
    try {   // .include and .lib lines first, by the reader's own rules; then the lines one by one
        SpiceDeckBuilder b;
        std::vector<SpiceLogical> raw = spiceLogicalLines(text, nullptr), plain;
        for (const SpiceLogical& l : raw) {
            const std::string low = spiceLower(l.text);
            if (spiceStartsWith(low, ".include") || spiceStartsWith(low, ".inc ") || (spiceStartsWith(low, ".lib ") && spiceTokens(low).size() == 3)) {
                const std::vector<std::string> t = spiceTokens(l.text);
                const std::string path = spiceResolve(t[1], dir);
                std::vector<SpiceLogical> more = spiceLogicalLines(spiceReadFile(path, l.number), nullptr);
                if (t.size() == 3) more = spiceLibSection(more, spiceLower(t[2]), l.number);
                plain.insert(plain.end(), more.begin(), more.end());
            } else {
                plain.push_back(l);
            }
        }
        lines = std::move(plain);
    } catch (const CircuitError& e) {
        lib.warnings.push_back(e.what());
    }

    for (SpiceLogical& l : lines) {
        if (!spiceStartsWith(spiceLower(l.text), ".model")) continue;
        std::vector<std::string> ignored;
        l.text = spiceTidyModel(l.text, ignored);
        std::string names;
        for (const std::string& n : ignored) names += (names.empty() ? "" : ", ") + n;
        if (!names.empty()) lib.warnings.push_back("line " + std::to_string(l.number) + ": " + spiceTokens(l.text)[1] + " is read without " + names);
    }

    // The top-level .model lines (a definition may use them) and the .subckt blocks.
    std::map<std::string, std::string> topModels;   // lower-case name -> line
    std::vector<std::vector<SpiceLogical>> blocks;
    for (size_t i = 0; i < lines.size(); ++i) {
        const std::vector<std::string> t = spiceTokens(spiceLower(lines[i].text));
        if (t.empty()) continue;
        if (t[0] == ".model" && t.size() > 1) {
            topModels[t[1]] = lines[i].text;
            const std::vector<std::string> orig = spiceTokens(lines[i].text);
            const std::string part = partLine(modelType(t), t[1]);
            if (part.empty()) {
                lib.warnings.push_back("line " + std::to_string(lines[i].number) + ": .model " + orig[1] + ": no part takes a model of type " + modelType(t));
                continue;
            }
            try {
                const SpiceDeck d = readSpice("model\n" + lines[i].text + "\n" + part + "\n.end\n");
                const Component& c = d.circuit.components.at(0);
                if (c.type != "B") lib.models.push_back({ orig[1], c.type, c.params });
            } catch (const CircuitError& e) {
                lib.warnings.push_back(".model " + orig[1] + ": " + e.what());
            }
        } else if (t[0] == ".subckt") {
            std::vector<SpiceLogical> block;
            int depth = 0;
            for (; i < lines.size(); ++i) {
                const std::vector<std::string> u = spiceTokens(spiceLower(lines[i].text));
                if (!u.empty() && u[0] == ".subckt") ++depth;
                if (!u.empty() && u[0] == ".ends") --depth;
                block.push_back(lines[i]);
                if (depth == 0) break;
            }
            blocks.push_back(std::move(block));
        }
    }
    std::map<std::string, size_t> blockOf;   // lower-case name -> its place in blocks
    for (size_t i = 0; i < blocks.size(); ++i)
        if (const std::vector<std::string> t = spiceTokens(spiceLower(blocks[i][0].text)); t.size() > 1) blockOf.emplace(t[1], i);
    for (std::vector<SpiceLogical> block : blocks) {
        std::string body;
        std::vector<SpiceLogical> whole;   // those read before: they have what they use inside already
        std::set<std::string> inside;   // the definitions of this library that it uses come along inside it, for the same reason
        for (const SpiceLogical& l : block)
            if (const std::vector<std::string> t = spiceTokens(spiceLower(l.text)); t.size() > 1 && t[0] == ".subckt") inside.insert(t[1]);
        for (size_t i = 0; i < block.size(); ++i) {
            const std::vector<std::string> t = spiceTokens(spiceLower(block[i].text));
            const std::string used = t.empty() || t[0][0] != 'x' ? std::string() : subcktOf(t);
            if (used.empty() || !inside.insert(used).second) continue;
            const Subcircuit* read = others != nullptr ? others->subckt(used) : nullptr;
            if (read == nullptr) read = theStandard().subckt(used);
            if (const auto it = blockOf.find(used); it != blockOf.end()) {
                block.insert(block.end() - 1, blocks[it->second].begin(), blocks[it->second].end());
            } else if (read != nullptr) {
                const std::vector<SpiceLogical> l = spiceLogicalLines(read->text, nullptr);
                whole.insert(whole.end(), l.begin(), l.end());
            }
        }
        block.insert(block.end() - 1, whole.begin(), whole.end());
        for (const SpiceLogical& l : block) body += l.text + "\n";
        std::string models;   // the top-level models it names come along, so that it stands alone
        for (const SpiceLogical& l : block)
            for (const std::string& w : spiceTokens(spiceLower(l.text)))
                if (topModels.count(w) != 0 && models.find(topModels[w]) == std::string::npos) models += topModels[w] + "\n";
        try {
            Subcircuit s = makeSubcircuit(body);
            if (!models.empty()) {   // inside the definition, so that a schematic carries them with it
                const size_t nl = s.text.find('\n');
                s.text = s.text.substr(0, nl + 1) + models + s.text.substr(nl + 1);
            }
            Circuit test;   // it must flatten: an instance of it on nodes of its own
            test.subckts = { s };
            Component x;
            x.id = "X1";
            x.type = "X";
            x.subckt = s.name;
            for (size_t k = 0; k < s.pins.size(); ++k) x.nodes.push_back("n" + std::to_string(k));
            test.components = { x };
            sim::flatten(test);
            if (lib.subckt(s.name) != nullptr) lib.warnings.push_back(".subckt " + s.name + " is defined twice; the first is kept");
            else lib.subckts.push_back(std::move(s));
        } catch (const CircuitError& e) {
            lib.warnings.push_back(".subckt at line " + std::to_string(block[0].number) + ": " + e.what());
        }
    }
    return lib;
}

namespace {
std::vector<std::string> importLines(const std::string& text) {
    std::vector<std::string> out;
    std::string line;
    for (const char c : text + "\n") {
        if (c != '\n') {
            if (c != '\r') line += c;
            continue;
        }
        if (!line.empty() && line[0] != '*') out.push_back(line);
        line.clear();
    }
    return out;
}
/// Whether the file has this name, whatever its case.
bool isText(const std::filesystem::path& p, const char* name) {
    const std::u8string u = p.filename().u8string();   // any letters: string() throws on what the code page lacks
    return lowerOf(std::string(u.begin(), u.end())) == name;
}
}  // namespace

Library readLibraryFolders(const std::vector<std::string>& folders) {
    Library all;
    for (const std::string& folder : folders) {
        const std::filesystem::path dir(std::u8string(folder.begin(), folder.end()));
        std::error_code ec;
        if (!std::filesystem::is_directory(dir, ec)) continue;
        std::vector<std::filesystem::path> files;
        for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
            const std::string ext = lowerOf(e.path().extension().string());
            if (e.is_regular_file(ec) && (ext == ".lib" || ext == ".mod" || ext == ".sub" || ext == ".ini" || isText(e.path(), "import names.txt") || isText(e.path(), "led light.txt"))) files.push_back(e.path());
        }
        std::sort(files.begin(), files.end());
        for (const std::filesystem::path& f : files) {
            const std::u8string u = f.u8string(), name = f.filename().u8string();
            const std::string path(u.begin(), u.end()), shown(name.begin(), name.end());
            Library one;
            try {
                if (lowerOf(f.extension().string()) == ".ini") one.realKinds = readRealKinds(spiceReadFile(path, 0), one.warnings);
                else if (isText(f, "led light.txt")) one.leds = readLedColours(spiceReadFile(path, 0), one.warnings);
                else if (lowerOf(f.extension().string()) == ".txt") one.importNames = importLines(spiceReadFile(path, 0));
                else one = readLibrary(spiceReadFile(path, 0), folder, &all);
            } catch (const CircuitError& e) {
                one.warnings.push_back(e.what());
            }
            const std::u8string stem = f.stem().u8string();
            for (auto& [part, at] : one.places) {
                if (at.group.empty()) at.group = std::string(stem.begin(), stem.end());
                at.own = &folder != &folders.front();
            }
            for (std::string& w : one.warnings) w = shown + ": " + w;
            all.add(one);
        }
    }
    return all;
}

}  // namespace ohm
