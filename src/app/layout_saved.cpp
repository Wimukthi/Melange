// src/app/layout_saved.cpp - the window layout kept between runs, as text:
//   Melange layout 2
//   main X Y W H MAXIMIZED
//   share 0.35
//   palette SIDE HOME WIDTH ORDER X Y W H        (and scope, props, tabs: where it is, and the place of its window, also
//                                               while docked)
//   moved MASK TAB                               the tabs in the second panel (Docks::moved) and the one it shows
//   beside SHARE                                 the second panel beside the scope: its part of their width
//   find-window X Y W H                          the last place of a dialog's window (dialogs.h dialogName)
// Version 1 had "scope FLOATING X Y W H" and "props FLOATING X Y W H"; they are still read.  Lines it does not know
// are skipped, so a later version can add some.  Each line's first word is a key of its own: Melange.ini keeps them
// as the keys of its [window] section.
#include "dialogs.h"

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

int indexOf(Surface p) { return p == Surface::Palette ? 0 : p == Surface::Scope ? 1 : p == Surface::Tabs ? 3 : 2; }

}  // namespace

std::string formatLayout(const SavedLayout& l) {
    std::ostringstream out;
    out << "Melange layout 2\n"
        << "main " << place(l.main) << " " << (l.maximized ? "1" : "0") << "\n"
        << "share " << l.scopeShare << "\n";
    for (const Surface p : kPanels) {
        const PanelPlace& pl = l.docks.of(p);
        out << panelName(p) << " " << dockName(pl.side) << " " << dockName(pl.home) << " " << static_cast<int>(pl.width) << " "
            << pl.order << " " << place(l.places[indexOf(p)]) << "\n";
    }
    out << "moved " << l.docks.moved << " " << static_cast<int>(l.docks.tab2) << "\n";
    out << "beside " << l.docks.besideShare << "\n";
    for (const Surface d : kDialogs)
        if (const SavedLayout::Place& p = l.dialogs[dialogIndex(d)]; p.valid()) out << dialogName(d) << " " << place(p) << "\n";
    return out.str();
}

bool parseLayout(const std::string& text, SavedLayout& out) {
    std::istringstream lines(text);
    std::string line;
    if (!std::getline(lines, line)) return false;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line != "Melange layout 1" && line != "Melange layout 2") return false;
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
        } else if (key == "beside") {
            float v = 0;
            if (!(in >> v) || !(v >= 0.2f && v <= 0.8f)) return false;
            l.docks.besideShare = v;
        } else if (key == "moved") {   // the Scope tab never moves; the shown one is one of them
            unsigned mask = 0;
            int t = 0;
            if (!(in >> mask >> t) || (mask & ~0xEu) != 0 || (mask != 0 && (t < 1 || t > 3 || (mask & tabBit(static_cast<Tab>(t))) == 0))) return false;
            mask &= ~2u;   // the Bode tab of version 0.8 and before: now the AC sweep in Results
            if ((mask & (1u << t)) == 0) t = (mask & 4u) != 0 ? 2 : 3;
            l.docks.moved = mask;
            if (mask != 0) l.docks.tab2 = static_cast<Tab>(t);
        } else if (key == "palette" || key == "scope" || key == "props" || key == "tabs") {
            const Surface p = key == "palette" ? Surface::Palette : key == "scope" ? Surface::Scope : key == "tabs" ? Surface::Tabs : Surface::Props;
            std::string side, home;
            if (!(in >> side)) return false;
            if (Dock d; !dockOf(side, d)) {   // version 1: FLOATING X Y W H
                std::istringstream v1(line.substr(line.find(side, key.size())));
                if (key == "palette" || !(v1 >> flag) || !readPlace(v1, l.places[indexOf(p)])) return false;
                if (flag != 0) l.docks.of(p).side = Dock::Float;
                continue;
            }
            int width = 0, order = 0;
            if (!(in >> home >> width >> order)) return false;
            PanelPlace& pl = l.docks.of(p);
            Dock s = pl.side, h = pl.home;
            if (!dockOf(side, s) || !dockOf(home, h) || !dockAllowed(p, s) || h == Dock::Float || !dockAllowed(p, h)) return false;
            if (width < 0 || width > 10000 || order < 0 || order > 1000 || !readPlace(in, l.places[indexOf(p)])) return false;
            pl.side = s;
            pl.home = h;
            pl.width = std::max(static_cast<float>(width), minWidth(p));
            pl.order = order;
        } else {
            for (const Surface d : kDialogs)
                if (key == dialogName(d) && !readPlace(in, l.dialogs[dialogIndex(d)])) return false;
        }
    }
    out = l;
    return true;
}

}  // namespace ohm
