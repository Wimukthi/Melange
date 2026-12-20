// src/app/app_stress.cpp - Real mode's magic smoke on the app side: a message when a part goes over its rating or burns
// out, and Replace in a burnt part's menu.
#include "app_internal.h"

namespace ohm {

std::string stressText(const PartStress& s) {
    if (s.what == "temperature")
        return std::to_string(static_cast<int>(std::lround(s.value))) + " \xC2\xB0" "C where it survives " + std::to_string(static_cast<int>(std::lround(s.rating))) + " \xC2\xB0" "C";
    const char* unit = s.what == "power" ? "W" : s.what == "voltage" ? "V" : "A";
    return formatValue(s.value, unit) + " where it is rated " + formatValue(s.rating, unit);
}

void stressTick(App& a) {
    for (const PartStress& s : a.eng.takeStressEvents()) {
        if (s.burnt) {
            a.note(LogEntry::Kind::Error, s.id, s.id + " burnt out: " + stressText(s) + " (" + s.what + ")" +
                   ". It is open now; Restart, or Replace in its menu, puts in a new one.");
        } else {
            const std::string why = !s.canBurn ? (s.what == "current" && s.id[0] == 'L' ? "; it saturates" : "; it cannot deliver that")
                                               : s.what == "voltage" ? "; at 1.5 times it breaks down" : "; at twice it burns out";
            a.note(LogEntry::Kind::Warning, s.id, s.id + " is over its rating: " + stressText(s) + " (" + s.what + ")" + why);
        }
    }
}

bool replaceBurnt(App& a, const std::string& id) {
    const PartStress* s = a.eng.stressOf(id);
    if (s == nullptr || !s->burnt) return false;
    a.eng.replace(id);
    a.ui.message = "A new " + id + " is in";
    a.ui.messageIsError = false;
    return true;
}

}  // namespace ohm
