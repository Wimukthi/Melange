// src/app/settings_colours.cpp - the colours and the colour schemes.  A scheme is a file of the folder schemes:
//   [scheme]
//   name=Nord
//   [colours]
//   canvas=2E3440
// A colour it does not have is the built-in scheme's.
#include "settings.h"

#include "theme.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace ohm {

const std::vector<ColourDef>& colourDefs() {
    static const std::vector<ColourDef> defs = [] {
        std::vector<ColourDef> d = {
            { "canvas", "Circuit", "Background", &theme::kCanvas, 0 },
            { "grid", "Circuit", "Grid", &theme::kGrid, 0 },
            { "part", "Circuit", "Parts", &theme::kPart, 0 },
            { "label", "Circuit", "Names of parts", &theme::kLabel, 0 },
            { "value", "Circuit", "Values of parts", &theme::kValue, 0 },
            { "wire", "Circuit", "Wires", &theme::kWireIdle, 0 },
            { "wire-zero", "Circuit", "Wires at 0 V", &theme::kWireZero, 0 },
            { "wire-positive", "Circuit", "Wires above 0 V", &theme::kWirePos, 0 },
            { "wire-negative", "Circuit", "Wires below 0 V", &theme::kWireNeg, 0 },
            { "current", "Circuit", "Current dots", &theme::kCurrentDot, 0 },
            { "bus", "Circuit", "Buses", &theme::kBus, 0 },
            { "net", "Circuit", "Net labels", &theme::kNet, 0 },
            { "port", "Circuit", "Ports", &theme::kPort, 0 },
            { "note", "Circuit", "Text notes", &theme::kNote, 0 },
            { "plot", "Graphs", "Background", &theme::kPlot, 0 },
            { "plot-grid", "Graphs", "Grid", &theme::kPlotGrid, 0 },
            { "plot-axis", "Graphs", "Centre lines", &theme::kPlotAxis, 0 },
            { "plot-text", "Graphs", "Text", &theme::kPlotText, 0 },
            { "cursor", "Graphs", "Cursor A", &theme::kCursor, 0 },
            { "trace1", "Graphs", "Trace 1", &theme::kTraces[0], 0 },
            { "trace2", "Graphs", "Trace 2", &theme::kTraces[1], 0 },
            { "trace3", "Graphs", "Trace 3", &theme::kTraces[2], 0 },
            { "trace4", "Graphs", "Trace 4", &theme::kTraces[3], 0 },
            { "trace5", "Graphs", "Trace 5", &theme::kTraces[4], 0 },
            { "trace6", "Graphs", "Trace 6", &theme::kTraces[5], 0 },
            { "trace7", "Graphs", "Trace 7", &theme::kTraces[6], 0 },
            { "trace8", "Graphs", "Trace 8", &theme::kTraces[7], 0 },
            { "window", "Window", "Background", &theme::kBg, 0 },
            { "panel", "Window", "Panels", &theme::kPanel, 0 },
            { "line", "Window", "Lines", &theme::kLine, 0 },
            { "text", "Window", "Text", &theme::kText, 0 },
            { "dim", "Window", "Quiet text", &theme::kDim, 0 },
            { "accent", "Window", "Highlight", &theme::kAccent, 0 },
            { "error", "Window", "Errors", &theme::kError, 0 },
            { "warning", "Window", "Warnings", &theme::kWarning, 0 },
        };
        for (ColourDef& c : d) c.standard = *c.value;   // before any scheme is applied
        return d;
    }();
    return defs;
}

namespace {

std::vector<Scheme>& list() {
    static std::vector<Scheme> all = [] {
        Scheme s;
        s.name = "Midnight";
        for (const ColourDef& c : colourDefs()) s.colours[c.key] = c.standard;
        return std::vector<Scheme>{ s };
    }();
    return all;
}

}  // namespace

const std::vector<Scheme>& schemes() { return list(); }

void addScheme(const Scheme& s) {
    for (Scheme& have : list())
        if (have.name == s.name) {
            have = s;
            return;
        }
    list().push_back(s);
}

void readSchemes(const std::string& folder, std::vector<std::string>& warnings) {
    namespace fs = std::filesystem;
    std::error_code ec;
    std::vector<fs::path> files;
    for (const fs::directory_entry& f : fs::directory_iterator(fs::path(std::u8string(folder.begin(), folder.end())), ec))
        if (f.path().extension() == L".ini") files.push_back(f.path());
    std::sort(files.begin(), files.end());
    for (const fs::path& f : files) {
        const std::u8string u = f.filename().u8string();
        const std::string file(u.begin(), u.end());
        std::ifstream in(f, std::ios::binary);
        std::ostringstream text;
        text << in.rdbuf();
        Ini ini = parseIni(text.str());
        Scheme s;
        s.name = ini["scheme"]["name"];
        if (s.name.empty()) s.name = file.substr(0, file.size() - 4);
        for (const ColourDef& c : colourDefs()) {
            s.colours[c.key] = c.standard;
            const auto it = ini["colours"].find(c.key);
            if (it != ini["colours"].end() && !parseColour(it->second, s.colours[c.key])) warnings.push_back(file + ": " + it->second + " is not a colour");
        }
        addScheme(s);
    }
}

uint32_t schemeColour(const std::string& scheme, const std::string& key) {
    const Scheme* s = &schemes().front();
    for (const Scheme& k : schemes())
        if (k.name == scheme) s = &k;
    const auto it = s->colours.find(key);
    return it == s->colours.end() ? 0xFF000000u : it->second;
}

void applyTheme(const Settings& s) {
    for (const ColourDef& c : colourDefs()) {
        const auto own = s.colours.find(c.key);
        *c.value = own != s.colours.end() ? own->second : schemeColour(s.scheme, c.key);
    }
}

std::string schemeText(const std::string& name) {
    std::string out = "[scheme]\nname=" + name + "\n\n[colours]\n";
    for (const ColourDef& c : colourDefs()) out += std::string(c.key) + "=" + colourText(*c.value) + "\n";
    return out;
}

bool parseColour(const std::string& text, uint32_t& out) {
    std::string t = !text.empty() && text[0] == '#' ? text.substr(1) : text;
    if (t.size() == 3) t = { t[0], t[0], t[1], t[1], t[2], t[2] };
    if (t.size() != 6 || t.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) return false;
    out = 0xFF000000u | static_cast<uint32_t>(std::stoul(t, nullptr, 16));
    return true;
}

std::string colourText(uint32_t c) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (int sh = 20; sh >= 0; sh -= 4) out += hex[(c >> sh) & 15];
    return out;
}

Hsv toHsv(uint32_t c) {
    const float r = static_cast<float>((c >> 16) & 255) / 255, g = static_cast<float>((c >> 8) & 255) / 255, b = static_cast<float>(c & 255) / 255;
    const float hi = std::max({ r, g, b }), lo = std::min({ r, g, b }), d = hi - lo;
    Hsv out{ 0, hi > 0 ? d / hi : 0, hi };
    if (d > 0) out.h = (hi == r ? (g - b) / d + (g < b ? 6.0f : 0.0f) : hi == g ? (b - r) / d + 2 : (r - g) / d + 4) / 6;
    return out;
}

uint32_t fromHsv(Hsv c) {
    const auto f = [&](float n) {
        const float k = std::fmod(n + c.h * 6, 6.0f);
        const float v = c.v - c.v * c.s * std::clamp(std::min(k, 4 - k), 0.0f, 1.0f);
        return static_cast<uint32_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255));
    };
    return 0xFF000000u | (f(5) << 16) | (f(3) << 8) | f(1);
}

}  // namespace ohm
