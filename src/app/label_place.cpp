// src/app/label_place.cpp - placeLabel of label_place.h.
#include "label_place.h"

#include <algorithm>

namespace ohm {

namespace {

float overlap(const Rc& a, const Rc& b, float margin) {
    const float w = std::min(a.x1 + margin, b.x1) - std::max(a.x0 - margin, b.x0);
    const float h = std::min(a.y1 + margin, b.y1) - std::max(a.y0 - margin, b.y0);
    return w > 0 && h > 0 ? w * h : 0.0f;
}

}  // namespace

LabelSpot placeLabel(const Rc& own, float w, float h, bool horizontal, const std::vector<Rc>& obstacles, float margin) {
    const float cx = (own.x0 + own.x1) / 2, cy = (own.y0 + own.y1) / 2;
    std::vector<LabelSpot> spots;
    for (const float out : { 5.0f, 16.0f }) {   // right next to the part, then a little farther out
        const float side = out + 2;
        const LabelSide order[4] = { horizontal ? LabelSide::Above : LabelSide::Right, horizontal ? LabelSide::Below : LabelSide::Left,
                                     horizontal ? LabelSide::Left : LabelSide::Above, horizontal ? LabelSide::Right : LabelSide::Below };
        for (const LabelSide s : order)
            for (int along = 0; along < 3; ++along) {   // centred, flush with the start of the side, with its end
                Rc r;
                if (s == LabelSide::Above || s == LabelSide::Below) {
                    const float x0 = along == 0 ? cx - w / 2 : along == 1 ? own.x0 : own.x1 - w;
                    const float y0 = s == LabelSide::Above ? own.y0 - out - h : own.y1 + out;
                    r = { x0, y0, x0 + w, y0 + h };
                } else {
                    const float y0 = along == 0 ? cy - h / 2 : along == 1 ? own.y0 : own.y1 - h;
                    const float x0 = s == LabelSide::Right ? own.x1 + side : own.x0 - side - w;
                    r = { x0, y0, x0 + w, y0 + h };
                }
                spots.push_back({ r, s });
            }
    }
    size_t best = 0;
    float least = -1;
    for (size_t k = 0; k < spots.size(); ++k) {
        float covered = 0;
        for (const Rc& o : obstacles) {
            covered += overlap(spots[k].r, o, margin);
            if (least >= 0 && covered >= least) break;
        }
        if (covered == 0) return spots[k];
        if (least < 0 || covered < least) {
            least = covered;
            best = k;
        }
    }
    return spots[best];
}

}  // namespace ohm

namespace ohm {

std::string pinTitle(const Part& part, size_t k) {
    if (part.type != Part::Type::Component) return "";
    const std::string& type = part.comp.type;
    const TypeInfo* t = findType(type);
    if (t == nullptr) return "";
    const std::vector<std::string>& names = type == "X" ? part.comp.nodes : t->pins;   // a chip or sheet: its own pins
    if (k < part.drawing.pins.size()) {   // as its drawing names it, and the package's pin
        const PinSpot& p = part.drawing.pins[k];
        return p.label + (p.number.empty() ? "" : " (pin " + p.number + ")");
    }
    if (k >= names.size()) return "";
    const std::string& n = names[k];
    if (n == "vdd") return "vdd (+ supply)";
    if (n == "vss") return "vss (- supply)";
    if (type == "X") return n;
    if (type == "V") return k == 0 ? "+" : "-";
    if (type == "I") return k == 0 ? "+ (current in)" : "- (current out)";
    if (n == "a" || n == "b") return k == 0 ? "pin 1" : "pin 2";
    if (n == "clk") return "clock";
    if (n == "q") return "Q";
    if (n == "qn") return "Q inverted";
    if (n == "d" || n == "j" || n == "k") return std::string(1, static_cast<char>(n[0] - 'a' + 'A'));
    return n;
}

std::string netTitle(const Schematic& sch, const std::string& node) {
    const size_t dot = node.rfind('.');
    if (dot == std::string::npos || dot + 1 >= node.size() || node.find_first_not_of("0123456789", dot + 1) != std::string::npos) return node;
    const std::string id = node.substr(0, dot);
    const size_t pin = static_cast<size_t>(std::stoul(node.substr(dot + 1)));
    for (const Part& p : sch.parts) {
        if (p.comp.id != id) continue;
        const std::string t = pinTitle(p, pin);
        return t.empty() ? node : id + " " + t;
    }
    return node;
}

std::string pinTagText(const std::string& title, const std::string& node, const std::string& volts) {
    std::string out = title;
    if (!node.empty()) out += (out.empty() ? "" : "  \xC2\xB7  ") + (node == "0" ? std::string("ground") : node);
    if (!volts.empty() && !node.empty()) out += "  " + volts;
    return out;
}

}  // namespace ohm
