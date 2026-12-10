// src/core/sch_examples.cpp - the examples: .ohm files.  The ones in the examples folder of the source are built into
// the program (sch_examples.h); the program also reads the examples folder beside it and the person's own folder
// (readExampleFolder), and a file there takes the place of a built-in one with the same key.
#include "sch_examples.h"

#include "schematic.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace ohm {

namespace {

/// "01-rc-charge" -> "rc-charge": a leading number and its dash only order the files.
std::string withoutNumber(const std::string& s) {
    size_t i = 0;
    while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i]))) ++i;
    if (i > 0 && i < s.size() && (s[i] == '-' || s[i] == ' ' || s[i] == '_')) return s.substr(i + 1);
    return s;
}

std::vector<Example>& current() {
    static std::vector<Example> list = [] {
        std::vector<Example> out;
        for (std::size_t k = 0; k < detail::kExampleFileCount; ++k) {
            const detail::EmbeddedFile& f = detail::kExampleFiles[k];
            out.push_back(exampleFromText(f.path, std::string(reinterpret_cast<const char*>(f.data), f.size), ""));
        }
        return out;
    }();
    return list;
}

}  // namespace

Example exampleFromText(const std::string& relPath, const std::string& text, const std::string& defaultGroup) {
    const size_t slash = relPath.find_last_of('/');
    std::string file = slash == std::string::npos ? relPath : relPath.substr(slash + 1);
    const std::string dir = slash == std::string::npos ? std::string() : relPath.substr(0, slash);
    if (file.size() > 4 && file.compare(file.size() - 4, 4, ".ohm") == 0) file.resize(file.size() - 4);
    Example e;
    e.schematic = loadSchematic(text);
    e.key = withoutNumber(file);
    const size_t inner = dir.find_last_of('/');
    e.group = dir.empty() ? defaultGroup : withoutNumber(inner == std::string::npos ? dir : dir.substr(inner + 1));
    e.name = e.schematic.title.empty() ? e.key : e.schematic.title;
    e.description = e.schematic.description;
    return e;
}

const std::vector<Example>& examples() { return current(); }

void addExamples(const std::vector<Example>& more) {
    std::vector<Example>& list = current();
    for (const Example& e : more) {
        const auto same = std::find_if(list.begin(), list.end(), [&](const Example& x) { return x.key == e.key; });
        if (same != list.end()) *same = e;
        else list.push_back(e);
    }
}

std::vector<Example> readExampleFolder(const std::string& folder, const std::string& defaultGroup, std::vector<std::string>& warnings) {
    namespace fs = std::filesystem;
    std::vector<Example> out;
    const fs::path dir(std::u8string(folder.begin(), folder.end()));
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return out;
    std::vector<fs::path> files;
    for (fs::recursive_directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code fe;
        if (it->is_regular_file(fe) && it->path().extension() == ".ohm") files.push_back(it->path());
    }
    std::sort(files.begin(), files.end());
    for (const fs::path& f : files) {
        const std::u8string rel = f.lexically_relative(dir).generic_u8string();
        const std::string relPath(rel.begin(), rel.end());
        std::ifstream in(f, std::ios::binary);
        std::ostringstream text;
        text << in.rdbuf();
        if (!in) {
            warnings.push_back("Cannot read the example " + relPath);
            continue;
        }
        try {
            out.push_back(exampleFromText(relPath, text.str(), defaultGroup));
        } catch (const CircuitError& e) {
            warnings.push_back("The example " + relPath + " does not load: " + e.what());
        }
    }
    return out;
}

}  // namespace ohm
