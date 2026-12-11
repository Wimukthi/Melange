// src/core/sch_deck_place.h - the drawing of a netlist: its parts in columns from the signal's source on
// (sch_deck_place.cpp), the wires between them (sch_deck_route.cpp).  Internal to deck::arrange.
#pragma once
#include <unordered_map>
#include "sch_deck.h"

namespace ohm::deck {

/// Wires on Melange's grid that cross others only straight, and touch no part and no pin that is not theirs.
class Router {
public:
    Router(Pt least, Pt most);          ///< the corners of the sheet
    void block(Pt least, Pt most);      ///< a part's body
    void pin(Pt p, int net);            ///< after the bodies
    void keep(Pt p);                    ///< a place better left free: a label's, a text's
    /// Joins the pins of a net; false, and nothing drawn, when there is no short way.
    bool connect(int net, const std::vector<Pt>& pins, std::vector<std::pair<Pt, Pt>>& wires);
    bool room(Pt p, int net, int way) const;   ///< a label can stand on the net's wire here; way 1: below it, -1: above

private:
    struct Cell {
        int across = -1, down = -1;     ///< the net whose wire runs through
        int pin = -2, owner = -2;       ///< node: the net of its pin, of the wire that ends or bends here
        bool blocked = false, node = false, soft = false;
    };
    size_t at(Pt p) const;
    bool inside(Pt p) const;
    bool foreign(const Cell& c, int net) const;
    bool reach(int net, Pt from, const std::set<size_t>& tree, int x0, int y0, int x1, int y1, std::vector<Pt>& path) const;
    void draw(int net, const std::vector<Pt>& path, std::vector<std::pair<Pt, Pt>>& out);

    int x0_, y0_, w_, h_;
    std::vector<Cell> cells_;
};

}  // namespace ohm::deck
