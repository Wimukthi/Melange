// src/core/sch_sketch.cpp - see sch_sketch.h.
#include "sch_sketch.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

namespace ohm {

namespace {

namespace fs = std::filesystem;
constexpr size_t kMost = 1 << 20;   ///< bytes: more is no sketch

std::string utf8(const fs::path& p) {
    const std::u8string u = p.u8string();
    return { u.begin(), u.end() };
}

std::string low(std::string s) {
    for (char& c : s) c = c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
    return s;
}

std::string endOf(const fs::path& p) { return low(utf8(p.extension())); }
bool isTab(const fs::path& p) { return endOf(p) == ".ino" || endOf(p) == ".pde"; }

class Reader {
public:
    explicit Reader(Sketch& s) : s_(s) {}
    std::string error;

    /// The file's text with the headers of its folder in it.
    std::string read(const fs::path& file) {
        std::ifstream in(file, std::ios::binary);
        std::stringstream all;
        all << in.rdbuf();
        const std::string raw = all.str(), name = utf8(file.filename());
        if (!in) error = "Cannot read " + name;
        else if (raw.size() > kMost || raw.find('\0') != std::string::npos) error = name + " is not the text of a program";
        if (!error.empty()) return {};
        s_.files.push_back(name);
        have_.insert(low(name));
        std::string out, line;
        std::istringstream lines(raw.rfind("\xEF\xBB\xBF", 0) == 0 ? raw.substr(3) : raw);
        while (std::getline(lines, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const std::string h = header(line);
            if (h.empty() || !fs::is_regular_file(file.parent_path() / fs::path(std::u8string(h.begin(), h.end())), ec_)) {
                out += line + "\n";
            } else if (have_.count(low(h)) == 0) {
                const std::string text = read(file.parent_path() / fs::path(std::u8string(h.begin(), h.end())));
                out += part(h) + text + "// ---- " + name + " ----\n";
            }
        }
        return out;
    }
    static std::string part(const std::string& name) { return "// ---- " + name + " ----\n"; }
    bool has(const std::string& name) const { return have_.count(low(name)) != 0; }

private:
    /// "motor.h" of #include "motor.h", "" for any other line.  Only a file right in the folder is meant.
    static std::string header(const std::string& line) {
        const size_t hash = line.find_first_not_of(" \t");
        if (hash == std::string::npos || line[hash] != '#') return {};
        const size_t word = line.find_first_not_of(" \t", hash + 1);
        if (word == std::string::npos || line.compare(word, 7, "include") != 0) return {};
        const size_t from = line.find_first_of("\"<", word), to = from == std::string::npos ? from : line.find_first_of("\">", from + 1);
        if (to == std::string::npos) return {};
        const std::string name = line.substr(from + 1, to - from - 1);
        return name.find_first_of("/\\:") == std::string::npos ? name : std::string();
    }

    Sketch& s_;
    std::set<std::string> have_;
    std::error_code ec_;
};

}  // namespace

bool isSketch(const std::string& path) {
    const std::string end = low(path.substr(std::min(path.find_last_of("./\\"), path.size())));
    return end == ".ino" || end == ".pde" || end == ".c" || end == ".cpp";
}

Sketch readSketch(const std::string& path) {
    Sketch s;
    Reader r(s);
    std::error_code ec;
    fs::path main = fs::path(std::u8string(path.begin(), path.end()));
    const fs::path dir = main.parent_path();
    std::vector<fs::path> tabs, sources;
    for (const auto& e : fs::directory_iterator(dir, ec)) {
        if (!e.is_regular_file(ec)) continue;
        if (isTab(e.path())) tabs.push_back(e.path());
        else if (endOf(e.path()) == ".cpp" || endOf(e.path()) == ".c") sources.push_back(e.path());
    }
    const std::string folder = low(utf8(dir.filename()));
    const auto first = std::find_if(tabs.begin(), tabs.end(), [&](const fs::path& p) { return low(utf8(p.stem())) == folder; });
    const bool whole = isTab(main) && first != tabs.end();
    if (whole) main = *first;
    s.name = utf8(main.stem());
    s.text = r.read(main);
    std::sort(tabs.begin(), tabs.end()), std::sort(sources.begin(), sources.end());
    for (const std::vector<fs::path>* of : { &tabs, &sources })
        for (const fs::path& f : *of) {
            const std::string name = utf8(f.filename());
            if (!r.error.empty() || r.has(name) || !(whole || (of == &sources && r.has(utf8(f.stem()) + ".h")))) continue;
            const std::string text = r.read(f);
            s.text += "\n" + Reader::part(name) + text;
        }
    s.error = r.error;
    if (s.error.empty() && s.text.find_first_not_of(" \n\t") == std::string::npos) s.error = utf8(main.filename()) + " is empty";
    if (!s.error.empty()) s.text.clear();
    return s;
}

}  // namespace ohm
