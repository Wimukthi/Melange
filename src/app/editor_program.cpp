// src/app/editor_program.cpp - the C program of a microcontroller part: what its field shows, and a new one.
#include "editor_internal.h"
#include "../core/sch_code.h"

namespace ohm {

std::string Editor::programOf(int part) const {
    const Part& q = p->doc.parts[static_cast<size_t>(part)];
    if (q.type != Part::Type::Component || microOf(p->doc, q.comp) == nullptr) return "";
    const std::string& t = q.comp.expr;
    if (t.find_first_not_of(" \r\n") == std::string::npos) return "none yet";
    const auto lines = std::count(t.begin(), t.end(), '\n') + (t.back() == '\n' ? 0 : 1);
    return std::to_string(lines) + (lines == 1 ? " line of C" : " lines of C");
}

bool Editor::setProgram(int part, const std::string& text, std::string& error) {
    Impl& I = *p;
    if (part < 0 || part >= static_cast<int>(I.doc.parts.size()) || programOf(part).empty()) {
        error = "This part has no program";
        return false;
    }
    Component& c = I.doc.parts[static_cast<size_t>(part)].comp;
    if (c.expr == text) return true;
    I.preEdit = I.doc;
    c.expr = text;
    ++I.structureRev;   // the chip starts anew
    I.pushUndo();
    return true;
}

}  // namespace ohm
