// src/core/sch_deck_files.cpp - the files an imported deck uses: their text, the models and the subcircuit definitions in
// them.  See sch_deck.h.
#include "sch_deck.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "sim_spice.h"

namespace ohm {

namespace {
LtspiceFiles theFiles;
std::filesystem::path pathOf(const std::string& utf8) { return std::filesystem::path(std::u8string(utf8.begin(), utf8.end())); }
std::string utf8Of(const std::filesystem::path& p) {
    const std::u8string u = p.u8string();
    return std::string(u.begin(), u.end());
}
}  // namespace

const LtspiceFiles& ltspiceFiles() { return theFiles; }
void setLtspiceFiles(LtspiceFiles f) { theFiles = std::move(f); }

namespace deck {

std::string lower(const std::string& s) {
    std::string r = s;
    for (char& c : r) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
    return r;
}

std::string joinPath(const std::string& dir, const std::string& name) {
    std::string n = name;
    std::replace(n.begin(), n.end(), '\\', '/');
    const std::filesystem::path p = pathOf(n);
    return p.is_absolute() || dir.empty() ? utf8Of(p) : utf8Of(pathOf(dir) / p);
}

std::string stemOf(const std::string& path) { return utf8Of(pathOf(path).stem()); }

const std::map<std::string, std::string>& symbolIndex() {
    static std::map<std::string, std::string> all;
    static bool read = false;
    if (read) return all;
    read = true;
    for (const std::string& f : theFiles.folders) {
        std::error_code ec;
        for (std::filesystem::recursive_directory_iterator it(pathOf(joinPath(f, "sym")), std::filesystem::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
            if (lower(utf8Of(it->path().extension())) == ".asy") all.emplace(lower(utf8Of(it->path().stem())), utf8Of(it->path()));
        }
    }
    return all;
}

std::string folderOf(const std::string& path) { return utf8Of(pathOf(path).parent_path()); }

bool fileThere(const std::string& path) {
    std::error_code ec;
    return std::filesystem::is_regular_file(pathOf(path), ec);
}

bool readText(const std::string& path, std::string& out) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(pathOf(path), ec);
    if (ec || size > 32u * 1024 * 1024) return false;
    std::ifstream in(pathOf(path), std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    const std::string raw = ss.str();
    out.clear();
    const auto put = [&out](unsigned c) {   // the micro signs become the letter SPICE takes
        if (c == 0xB5 || c == 0x3BC) out += 'u';
        else if (c < 0x80) out += static_cast<char>(c);
        else if (c < 0x800) out += static_cast<char>(0xC0 | (c >> 6)), out += static_cast<char>(0x80 | (c & 63));
        else out += static_cast<char>(0xE0 | (c >> 12)), out += static_cast<char>(0x80 | ((c >> 6) & 63)), out += static_cast<char>(0x80 | (c & 63));
    };
    const auto byte = [&raw](size_t k) { return static_cast<unsigned>(static_cast<unsigned char>(raw[k])); };
    const bool mark = raw.size() >= 2 && byte(0) == 0xFF && byte(1) == 0xFE;
    if (mark || (raw.size() >= 4 && raw[1] == 0 && raw[3] == 0)) {   // UTF-16
        for (size_t k = mark ? 2 : 0; k + 1 < raw.size(); k += 2) put(byte(k) | byte(k + 1) << 8);
        return true;
    }
    if (raw.find('\0') != std::string::npos) return false;   // not a text
    bool wide = true;   // UTF-8?
    for (size_t k = 0; k < raw.size() && wide; ++k) {
        const unsigned c = byte(k);
        const size_t more = c < 0x80 ? 0 : (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : (c >> 3) == 30 ? 3 : 9;
        if (more == 9 || k + more >= raw.size()) wide = c < 0x80;
        for (size_t j = 1; wide && j <= more; ++j) wide = (byte(k + j) >> 6) == 2;
        if (wide) k += more;
    }
    if (!wide) {
        for (size_t k = 0; k < raw.size(); ++k) put(byte(k));
        return true;
    }
    for (size_t k = raw.rfind("\xEF\xBB\xBF", 0) == 0 ? 3 : 0; k < raw.size(); ++k) {
        if (raw.compare(k, 2, "\xC2\xB5") == 0 || raw.compare(k, 2, "\xCE\xBC") == 0) out += 'u', ++k;
        else out += raw[k];
    }
    return true;
}

// ---------------------------------------------------------------------------------------------- definitions

namespace {

/// The .subckt block of that name in a text, and the .model lines outside every block.  "" when it is not there.
struct Found { std::string block, models, params; };
Found blockOf(const std::string& text, const std::string& name) {
    Found f;
    if (lower(text).find(name) == std::string::npos) return f;
    std::istringstream in(text);
    int depth = 0;
    bool mine = false;
    bool model = false;   // a .model line goes on with +
    for (std::string l; std::getline(in, l);) {
        if (!l.empty() && l.back() == '\r') l.pop_back();
        const std::string low = lower(spiceTrim(l));
        if (low.empty() || low[0] == '*') continue;
        if (low.rfind(".subckt", 0) == 0) {
            if (depth == 0) {
                const std::vector<std::string> t = spiceTokens(low);
                mine = f.block.empty() && t.size() > 1 && t[1] == name;
            }
            ++depth;
        }
        if (depth > 0) {
            if (mine) f.block += l + "\n";
            if (low.rfind(".ends", 0) == 0) --depth;
            model = false;
        } else if (low.rfind(".model", 0) == 0 || (model && low[0] == '+')) {
            f.models += l + "\n";
            model = true;
        } else {
            model = false;
            if (low.rfind(".param", 0) == 0) f.params += l + "\n";
        }
    }
    return f;
}

/// The .model line of that name in a text, what follows with + in it; "" for none.
std::string modelIn(const std::string& text, const std::string& name) {
    const std::string low = lower(name);
    for (size_t p = 0; p < text.size();) {
        size_t end = text.find('\n', p);
        if (end == std::string::npos) end = text.size();
        size_t s = p;
        while (s < end && std::isspace(static_cast<unsigned char>(text[s]))) ++s;
        if (end - s > low.size() + 8 && (text[s] == '.') && lower(text.substr(s, 6)) == ".model") {
            size_t n = s + 6;
            while (n < end && std::isspace(static_cast<unsigned char>(text[n]))) ++n;
            if (lower(text.substr(n, low.size())) == low && n + low.size() < end && std::isspace(static_cast<unsigned char>(text[n + low.size()]))) {
                std::string line = text.substr(s, end - s);
                while (end + 1 < text.size() && text[end + 1] == '+') {   // it goes on
                    const size_t next = std::min(text.find('\n', end + 1), text.size());
                    line += " " + text.substr(end + 2, next - end - 2);
                    end = next;
                }
                std::erase(line, '\r');
                return line;
            }
        }
        p = end + 1;
    }
    return {};
}

}  // namespace

const std::string* Definitions::text_of(const std::string& path) {
    const auto it = texts_.find(path);
    if (it != texts_.end()) return it->second.empty() ? nullptr : &it->second;
    std::string& t = texts_[path];
    if (!fileThere(path)) return nullptr;
    if (!readText(path, t)) {
        t.clear();
        why_ = "its file " + stemOf(path) + " is encrypted";
    }
    return t.empty() ? nullptr : &t;
}

std::string Definitions::model(const std::string& name) {
    std::vector<std::string> places{ dir };
    for (const std::string& f : ltspiceFiles().folders) places.push_back(joinPath(f, "sub")), places.push_back(joinPath(f, "cmp"));
    for (const std::string& n : files)
        for (const std::string& place : places)
            if (const std::string* t = text_of(joinPath(place, n))) {
                const std::string line = modelIn(*t, name);
                if (!line.empty()) return line;
                break;
            }
    return {};
}

const Subcircuit* Definitions::find(const std::string& rawName, const std::string& file, const std::map<std::string, std::string>& params) {
    const std::string name = lower(rawName);
    std::string key = name;
    for (const auto& [k, v] : params) key += " " + k + "=" + v;
    const auto known = known_.find(key);
    if (known != known_.end()) return known->second.name.empty() ? nullptr : &known->second;
    Subcircuit& slot = known_[key];
    why_.clear();

    std::vector<std::pair<const std::string*, std::string>> all;   // the texts and their folders
    if (!text.empty()) all.push_back({ &text, dir });
    std::vector<std::string> places{ dir };
    for (const std::string& f : ltspiceFiles().folders) places.push_back(joinPath(f, "sub")), places.push_back(joinPath(f, "cmp"));
    std::vector<std::string> names = files;
    if (!file.empty()) names.push_back(file);
    for (const char* end : { ".sub", ".lib", ".cir", ".mod" }) names.push_back(rawName + end);
    std::set<std::string> seen;
    for (const std::string& n : names)
        for (const std::string& place : places) {
            const std::string path = joinPath(place, n);
            if (!fileThere(path)) continue;
            if (seen.insert(lower(path)).second)
                if (const std::string* t = text_of(path)) all.push_back({ t, folderOf(path) });
            break;
        }
    for (const auto& [from, folder] : all) {
        Found f = blockOf(*from, name);
        if (f.block.empty()) continue;
        // its .subckt line, with the instance's parameters as the defaults of those it does not give
        const size_t nl = f.block.find('\n');
        std::string head = f.block.substr(0, nl), rest = f.block.substr(nl);
        while (rest.size() > 1 && rest[1] == '+') {   // the line goes on
            const size_t next = rest.find('\n', 1);
            head += " " + rest.substr(2, next == std::string::npos ? std::string::npos : next - 2);
            rest = next == std::string::npos ? std::string() : rest.substr(next);
        }
        const std::string low = " " + spiceTightEquals(lower(head));
        for (const auto& [k, v] : params)
            if (low.find(" " + k + "=") == std::string::npos) {
                head += " " + k + "=" + v;
                std::string body;   // its own .param of that name would replace it
                std::istringstream in(rest);
                for (std::string l; std::getline(in, l);) {
                    const std::string t = spiceTightEquals(lower(spiceTrim(l)));
                    if (t.rfind(".param", 0) == 0 && spiceTokens(t).size() == 2 && spiceTokens(t)[1].rfind(k + "=", 0) == 0) continue;
                    body += l + "\n";
                }
                rest = "\n" + body;
            }
        const size_t ends = lower(rest).rfind(".ends");
        if (ends == std::string::npos) continue;
        std::string others;   // the definitions it names, inside it so that it stands alone
        std::set<std::string> have{ name };
        for (bool more = true; more;) {
            more = false;
            std::istringstream in(rest + others);
            for (std::string l; std::getline(in, l);) {
                const std::vector<std::string> w = spiceTokens(spiceTightEquals(lower(spiceTrim(l))));
                if (w.size() < 3 || w[0][0] != 'x') continue;
                size_t k = w.size() - 1;
                while (k > 1 && (w[k].find('=') != std::string::npos || w[k] == "params:")) --k;
                if (!have.insert(w[k]).second) continue;
                Found other = blockOf(*from, w[k]);
                for (size_t a = 0; a < all.size() && other.block.empty(); ++a)   // in another file
                    if (all[a].first != from) {
                        other = blockOf(*all[a].first, w[k]);
                        if (!other.block.empty()) f.models += other.models;
                    }
                if (!other.block.empty()) others += other.block, more = true;
            }
        }
        std::set<std::string> words;   // of the models outside, those that it uses
        std::istringstream used(lower(rest + others));
        for (std::string w; used >> w;) words.insert(w);
        std::string models;
        std::set<std::string> had;
        std::istringstream in(f.models);
        bool take = false;
        for (std::string l; std::getline(in, l);) {
            const std::vector<std::string> w = spiceTokens(lower(spiceTrim(l)));
            if (!w.empty() && w[0] == ".model") take = w.size() > 1 && words.count(w[1]) != 0 && had.insert(w[1]).second;
            if (take) models += l + "\n";
        }
        for (const std::string& w : words)   // and those of other files
            for (size_t a = 0; a < all.size() && had.count(w) == 0; ++a)
                if (const std::string line = all[a].first == from ? "" : modelIn(*all[a].first, w); !line.empty()) models += line + "\n", had.insert(w);
        const Library l = readLibrary(models + head + (f.params.empty() ? "" : "\n" + f.params) + rest.substr(0, ends) + others + rest.substr(ends), folder);
        const Subcircuit* def = l.subckt(name);
        if (def == nullptr) {
            why_ = "its subcircuit cannot be read";
            for (const std::string& w : l.warnings)
                if (const size_t at = w.rfind("cannot be read: "); at != std::string::npos) why_ = "its subcircuit cannot be read: " + w.substr(at + 16);
            continue;
        }
        slot = *def;
        int twin = 1;   // two parts of one definition with different fixed values need two definitions
        for (const auto& [k, other] : known_) twin += k != key && !other.name.empty() && k.substr(0, k.find(' ')) == name && other.text != slot.text;
        if (twin > 1) {
            const size_t at = lower(slot.text).find(slot.name);
            const std::string renamed = slot.name + "_" + std::to_string(twin);
            if (at != std::string::npos) slot.text.replace(at, slot.name.size(), renamed), slot.name = renamed;
        }
        why_.clear();
        return &slot;
    }
    return nullptr;
}

/// A model in a library file of LTspice, as a .model line; "" when none has it.
std::string ltspiceModel(const std::string& name) {
    static std::map<std::string, std::string> texts;   // the files, read once
    for (const std::string& f : ltspiceFiles().folders)
        for (const char* file : { "cmp/standard.dio", "cmp/standard.bjt", "cmp/standard.mos", "cmp/standard.jft" }) {
            const std::string path = joinPath(f, file);
            auto it = texts.find(path);
            if (it == texts.end()) {
                std::string text;
                (void) readText(path, text);
                it = texts.emplace(path, std::move(text)).first;
            }
            const std::string& text = it->second;
            const std::string line = modelIn(text, name);
            if (!line.empty()) return line;
        }
    return {};
}

}  // namespace deck
}  // namespace ohm
