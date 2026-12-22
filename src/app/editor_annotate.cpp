// src/app/editor_annotate.cpp - net labels, text notes and renumbering of part ids (annotation).
#include "editor_internal.h"
#include "../core/sch_analysis.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace ohm {

namespace {

size_t characters(const std::string& s) {   // UTF-8 code points
    size_t n = 0;
    for (unsigned char c : s) n += (c & 0xC0u) != 0x80u;
    return n;
}

Field field(const std::string& key, const std::string& label, const std::string& text) {
    Field f;
    f.key = key;
    f.label = label;
    f.text = text;
    return f;
}

/// The number after the prefix when the id is exactly prefix and digits, else -1.
int numberOf(const std::string& id, const std::string& prefix) {
    if (id.size() <= prefix.size() || id.compare(0, prefix.size(), prefix) != 0) return -1;
    for (size_t k = prefix.size(); k < id.size(); ++k)
        if (!std::isdigit(static_cast<unsigned char>(id[k]))) return -1;
    return id.size() - prefix.size() > 6 ? -1 : std::stoi(id.substr(prefix.size()));
}

}  // namespace

double annotationWidth(const Part& p) {
    const double n = static_cast<double>(std::max<size_t>(1, characters(p.comp.expr)));
    return p.type == Part::Type::Label ? 0.36 * n + 0.9 : 0.42 * n + 0.2;
}

namespace ed {

std::vector<Field> annotationFields(const Part& p) {
    if (p.type == Part::Type::Label) return { field("net", isPort(p) ? "Pin" : "Net", p.comp.expr) };
    if (p.type == Part::Type::Note) return { field("text", "Text", p.comp.expr) };
    return {};
}

bool setAnnotationField(Part& p, const std::string& key, const std::string& text, std::string& error, bool& changed) {
    changed = false;
    if (p.type == Part::Type::Label && key == "net") {
        error = checkLabelName(text);
        if (!error.empty()) return false;
    } else if (p.type == Part::Type::Note && key == "text") {
        if (text.empty()) {
            error = "A note needs some text (Delete removes it)";
            return false;
        }
        if (text.size() > 500) {
            error = "A note has at most 500 characters";
            return false;
        }
    } else {
        error = "This part has no field named " + key;
        return false;
    }
    changed = p.comp.expr != text;
    p.comp.expr = text;
    return true;
}

int labelDirection(const Schematic& s, Pt at, int rot) {
    for (const Part& q : s.parts) {
        if (q.type != Part::Type::Component) continue;
        for (const Pt& pin : pinPositions(q))
            if (pin == at) {
                const int dx = at.x - q.pos.x, dy = at.y - q.pos.y;
                if (dx == 0 && dy == 0) return rot;
                return std::abs(dx) >= std::abs(dy) ? (dx > 0 ? 0 : 2) : (dy > 0 ? 1 : 3);
            }
    }
    return rot;
}

std::string freeNetName(const Schematic& s, const char* prefix) {
    for (int n = 1;; ++n) {
        const std::string name = prefix + std::to_string(n);
        bool used = false;
        for (const Part& p : s.parts) used = used || (p.type == Part::Type::Label && p.comp.expr == name);
        if (!used) return name;
    }
}

}  // namespace ed

bool Editor::canPaste() const { return !p->clip.parts.empty() || !p->clip.wires.empty(); }

int Editor::renumber() {
    Impl& I = *p;
    Schematic& d = I.doc;
    // The parts to renumber, by prefix, in reading order; the names that stay are kept out of the new ones.
    std::map<std::string, std::vector<int>> byPrefix;
    std::set<std::string> kept;
    for (size_t i = 0; i < d.parts.size(); ++i) {
        const Part& q = d.parts[i];
        const std::string prefix = ed::idPrefix(q.type, q.comp.type);
        if (numberOf(q.comp.id, prefix) >= 0) byPrefix[prefix].push_back(static_cast<int>(i));
        else kept.insert(q.comp.id);
    }
    std::map<std::string, std::string> renamed;   // old id -> new id
    for (auto& [prefix, list] : byPrefix) {
        std::stable_sort(list.begin(), list.end(), [&](int a, int b) {
            const Pt pa = d.parts[static_cast<size_t>(a)].pos, pb = d.parts[static_cast<size_t>(b)].pos;
            return pa.y != pb.y ? pa.y < pb.y : pa.x < pb.x;
        });
        int n = 0;
        for (const int i : list) {
            std::string id;
            do id = prefix + std::to_string(++n);
            while (kept.count(id) != 0);
            if (id != d.parts[static_cast<size_t>(i)].comp.id) renamed[d.parts[static_cast<size_t>(i)].comp.id] = id;
        }
    }
    if (renamed.empty()) return 0;
    auto follow = [&](std::string& name) {   // an id, or a node name "R1.1" made from one
        if (const auto it = renamed.find(name); it != renamed.end()) {
            name = it->second;
            return;
        }
        const size_t dot = name.find('.');
        if (dot == std::string::npos) return;
        if (const auto it = renamed.find(name.substr(0, dot)); it != renamed.end()) name = it->second + name.substr(dot);
    };
    I.preEdit = d;
    for (Part& q : d.parts) {
        follow(q.comp.id);
        for (std::string& r : q.comp.refs) follow(r);
    }
    for (Analysis& a : d.analyses) {   // they name parts of the main drawing
        if (!I.path.empty()) break;
        follow(a.part);
        follow(a.source);
        follow(a.step.part);
        std::vector<OwnTolerance> own = ownTolerances(a.step.own);
        for (OwnTolerance& o : own) follow(o.part);
        a.step.own = ownText(own);
        follow(a.output);
        follow(a.outputRef);
    }
    ++I.structureRev;
    I.pushUndo();
    return static_cast<int>(renamed.size());
}

void Editor::selectThese(std::vector<int> parts, std::vector<int> wires) {
    p->selParts = std::move(parts);
    p->selWires = std::move(wires);
}

void Editor::selectPart(int index) {
    clearSelection();
    if (index >= 0 && index < static_cast<int>(p->doc.parts.size())) p->selParts.push_back(index);
}

}  // namespace ohm
