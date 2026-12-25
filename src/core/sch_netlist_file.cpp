// src/core/sch_netlist_file.cpp - opens a SPICE netlist (.cir .net .sp) as a drawing, see sch_deck.h.
#include "sch_deck.h"
#include "sim_spice.h"

#include <algorithm>

namespace ohm {

using namespace deck;

KicadImport importNetlist(const std::string& path, const Library& lib) {
    std::string text;
    if (!readText(path, text)) throw CircuitError("the netlist cannot be read");
    return importNetlistText(text, folderOf(path), stemOf(path), lib);
}

KicadImport importNetlistText(std::string text, const std::string& folder, const std::string& name, const Library& lib) {
    if (const size_t at = text.find_first_not_of(" \t\r\n"); at == std::string::npos || text[at] == '(' || text[at] == '<') throw CircuitError("it is not a SPICE netlist");
    std::string title;   // the first line, unless it is a directive already
    const size_t first = text.find_first_not_of(" \t\r\n");
    if (first != std::string::npos && text[first] != '.') {
        const size_t end = std::min(text.find('\n', first), text.size());
        title = spiceTrim(text.substr(first, end - first));
        std::erase(title, '\r');
        text.erase(0, end);
        title.erase(0, title.find_first_not_of("* \t"));
    }
    kicad::Design d;
    d.scopes.push_back("");
    Reader reader(d, folder, lib);
    reader.named = true;
    bool control = false;
    std::string all;
    for (const SpiceLogical& l : spiceLogicalLines(text, nullptr)) {
        const std::vector<std::string> t = spiceTokens(lower(l.text));
        if (t.empty()) continue;
        if (t[0] == ".control") control = true;
        const bool other = t[0] == ".include" || t[0] == ".inc" || t[0] == ".lib";
        if (!control && !(folder.empty() && other)) all += l.text + "\n";
        if (t[0] == ".endc") control = false;
        if (t[0] == ".end") break;
    }
    reader.directive(all);
    std::vector<Analysis> analyses;
    kicad::Parts parts = reader.parts(analyses);
    deck::arrange(d, parts);
    const std::string heading = title.empty() ? name : title;
    KicadImport r = drawDesign(std::move(d), parts, heading.substr(0, 120), "the netlist");
    r.schematic.analyses = std::move(analyses);
    kicad::timeBase(r.schematic, parts);
    return r;
}

}  // namespace ohm
