// src/core/sch_kicad_all.cpp - every symbol of a KiCad drawing given to the Mapper, and what is said about it.
#include "sch_kicad_parts.h"

#include <cctype>

namespace ohm::kicad {

Parts partsOf(const Design& d, const std::string& dir, const Library& lib) {
    Mapper m(d, dir, lib);
    std::set<std::string> done, out;
    std::vector<std::pair<std::string, std::pair<int, At>>> leftAt;
    size_t excluded = 0, all = 0;
    for (const Symbol& s : d.symbols)
        if (!s.power && !s.ref.empty() && s.ref[0] != '#') ++all, excluded += s.excluded;
    const bool every = excluded * 2 > all;   // a drawing that was never meant for a simulator
    if (every) m.out.notes.push_back("KiCad excludes most of this drawing from its simulation; everything is taken over all the same");
    for (const Symbol& s : d.symbols) {
        if (s.power || s.ref.empty() || s.ref[0] == '#') continue;
        if (s.skip || (s.excluded && !every)) {
            out.insert(s.ref);
            continue;
        }
        if (s.pins.empty()) continue;
        const size_t before = m.out.placed.size();
        const bool sim = !s.prop("Sim.Device").empty() || !s.prop("Sim.Name").empty() || !s.prop("Sim.Params").empty() || !s.prop("Spice_Primitive").empty();
        const bool took = (sim && m.simPart(s)) || m.plainPart(s);
        if (took) done.insert(s.ref);
        if (!took || m.out.placed.size() == before) {
            if (took) continue;
            m.lefts[s.ref] = s.value;
            leftAt.push_back({ s.ref, { s.scope, s.at } });
        }
    }
    std::vector<std::string> plugs, ignored;
    for (const auto& [ref, value] : m.lefts) {
        if (done.count(ref) != 0) continue;   // the supply unit of a chip that was taken
        const std::string text = ref + (value.empty() || value == ref ? "" : " (" + value + ")");
        const bool plug = ref.size() > 1 && (ref[0] == 'J' || ref[0] == 'P' || ref[0] == 'X' || ref[0] == 'H') && std::isdigit(static_cast<unsigned char>(ref[1]));
        (plug ? plugs : m.out.left).push_back(text);
    }
    m.out.plugs = static_cast<int>(plugs.size());
    for (const auto& [ref, where] : leftAt)
        if (done.count(ref) == 0) m.out.leftAt.push_back({ ref + " " + m.lefts[ref], where });
    for (const std::string& ref : done)
        if (const std::string text = m.ignoredPins(ref); !text.empty()) ignored.push_back(text);
    const auto say = [&](const std::string& head, std::vector<std::string> all) {
        for (size_t k = 1; k < all.size();)   // both diodes of one part
            if (all[k] == all[k - 1]) all.erase(all.begin() + static_cast<std::ptrdiff_t>(k));
            else ++k;
        std::string text;
        for (size_t k = 0; k < all.size(); ++k)
            if (k < 30) text += (k ? ", " : "") + all[k];
        if (all.size() > 30) text += " and " + std::to_string(all.size() - 30) + " more";
        if (!text.empty()) m.out.notes.push_back(head + text);
    };
    say("Not fitted, or not simulated, in KiCad: ", std::vector<std::string>(out.begin(), out.end()));
    say("Taken from the library: ", m.alike);
    say("Nearest in the library by their ratings, check them: ", m.near);
    say("Regulators and references by their output voltage: ", m.outputs);
    say("Switching converters by their description, check them: ", m.converters);
    say("Relays by their coil voltage, check the coil's resistance: ", m.relays);
    say("Pins taken in the order of their numbers, check them: ", m.byOrder);
    say("Not in the models, these pins do nothing: ", ignored);
    say("Connectors, left out: ", plugs);
    say("No model is known for these; a generic part stands for each: ", m.generic);
    say("An ideal op-amp stands for these: ", m.ideal);
    say("Potentiometers, each two resistors at half its way: ", m.pots);
    return std::move(m.out);
}

}  // namespace ohm::kicad
