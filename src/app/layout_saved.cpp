// src/app/layout_saved.cpp - the window layout kept between runs, as text:
//   Melange layout 1
//   main X Y W H MAXIMIZED
//   share 0.35
//   scope FLOATING X Y W H
//   props FLOATING X Y W H
// Lines it does not know are skipped, so a later version can add some.
#include "ui.h"

#include <algorithm>
#include <cstdlib>
#include <sstream>

namespace ohm {

namespace {

std::string place(const SavedLayout::Place& p) {
    return std::to_string(p.x) + " " + std::to_string(p.y) + " " + std::to_string(p.w) + " " + std::to_string(p.h);
}

bool readPlace(std::istringstream& in, SavedLayout::Place& p) {
    SavedLayout::Place q;
    if (!(in >> q.x >> q.y >> q.w >> q.h)) return false;
    if (q.w < 0 || q.h < 0 || q.w > 100000 || q.h > 100000 || std::abs(q.x) > 100000 || std::abs(q.y) > 100000) return false;
    p = q;
    return true;
}

}  // namespace

std::string formatLayout(const SavedLayout& l) {
    std::ostringstream share;
    share << l.scopeShare;
    return "Melange layout 1\n"
           "main " + place(l.main) + " " + (l.maximized ? "1" : "0") + "\n"
           "share " + share.str() + "\n"
           "scope " + (l.scopeFloat ? "1 " : "0 ") + place(l.scope) + "\n"
           "props " + (l.propsFloat ? "1 " : "0 ") + place(l.props) + "\n";
}

bool parseLayout(const std::string& text, SavedLayout& out) {
    std::istringstream lines(text);
    std::string line;
    if (!std::getline(lines, line)) return false;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line != "Melange layout 1") return false;
    SavedLayout l;
    while (std::getline(lines, line)) {
        std::istringstream in(line);
        std::string key;
        if (!(in >> key)) continue;
        int flag = 0;
        if (key == "main") {
            if (!readPlace(in, l.main) || !(in >> flag)) return false;
            l.maximized = flag != 0;
        } else if (key == "share") {
            float v = 0;
            if (!(in >> v) || !(v >= 0.15f && v <= 0.7f)) return false;
            l.scopeShare = v;
        } else if (key == "scope" || key == "props") {
            if (!(in >> flag) || !readPlace(in, key == "scope" ? l.scope : l.props)) return false;
            (key == "scope" ? l.scopeFloat : l.propsFloat) = flag != 0;
        }
    }
    out = l;
    return true;
}

}  // namespace ohm
