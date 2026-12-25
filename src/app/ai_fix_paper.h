// src/app/ai_fix_paper.h - one sheet's drawing while a repair of the AI is drawn into it (ai_fix_apply.cpp): what lies
// on which grid point, which pins are joined, and tidy places for a wire, a ground, a net label, a probe or a new part.
#pragma once
#include <functional>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "../core/schematic.h"

namespace ohm {

/// Pin `second` of the part with the id `first`.
using FixPin = std::pair<std::string, int>;
using FixPins = std::set<FixPin>;

class FixPaper {
public:
    FixPaper(std::vector<Part>& parts, std::vector<Wire>& wires);

    int find(const std::string& id) const;                      ///< the part's index, -1 for none
    Pt at(const FixPin& pin) const;
    /// The pins of the parts that are joined, group by group; ground is one group.
    std::vector<FixPins> groups(const FixPins& pins) const;
    bool grounded(const FixPins& pins) const;                   ///< any of them is on ground
    std::string label(const FixPins& pins) const;               ///< a net label on their net, "" for none
    bool onBus(const FixPin& pin) const;

    /// Joins the nets of these pins: a short wire where one goes without touching anything, else net labels of one name.
    void join(const FixPins& a, const FixPins& b, const std::string& name);
    void ground(const FixPins& net);                            ///< a ground symbol on their net
    void tag(const FixPins& net, const std::string& name);      ///< a net label
    std::string probe(const FixPins& net);                      ///< a new probe's id
    /// Takes the pin off its net; what the net loses with it is joined again.  False: another part's pin lies on it.
    bool cut(const FixPin& pin, FixPins rest, const std::string& name);
    void remove(const std::string& id);                         ///< the part, and the wires that then lead nowhere
    /// A two-pin part between two nets, at the best free place near them.  A net is ground, or has pins, or is only a name.
    struct End {
        FixPins pins;
        std::string name;                                       ///< of its label, when one is needed
        bool ground = false;
    };
    void place(Part part, const End& a, const End& b);
    /// The two-pin part into the straight wire at this pin, in its middle.  False: there is no such wire with room.
    bool intoWire(Part part, const FixPin& pin);
    /// Pins i and j of the part change places by turning or mirroring it where it stands.  False: its shape does not allow it.
    bool swapInPlace(const std::string& id, int i, int j);

private:
    struct Spot {
        int body = 0;                                           ///< symbols and tags that cover it
        int net = -1;                                           ///< a pin or wire there: its root
        bool shared = false;                                    ///< wires of two nets cross here, or a bus: nothing may join here
        int text = 0;                                           ///< a part's name or value is likely here
    };
    struct Route {
        double cost = 1e9;
        std::vector<Pt> corners;
        bool there() const { return cost < 1e8; }
    };
    void look();                                                ///< reads the drawing anew: spots_ and roots
    int root(int i) const;
    int rootOf(const FixPin& pin) const;
    const Spot* spot(Pt p) const;
    bool clear(Pt p) const;
    std::vector<Pt> points(const FixPins& pins) const;          ///< where a wire can join their net
    Route route(const std::vector<Pt>& a, const std::vector<Pt>& b, double most) const;
    void draw(const Route& r);
    /// The best place for a one-pin symbol on the net: 0 a ground, 1 a label, 2 a probe.
    Route tagRoute(const std::vector<Pt>& from, int what, double width, int& rot) const;
    void put(const std::vector<Pt>& from, Part tag);
    void trim(std::vector<Pt> ends);
    double endCost(Pt pin, const End& e, const std::vector<Pt>& pts, double most) const;
    std::string freeId(const char* prefix) const;

    std::vector<Part>& parts_;
    std::vector<Wire>& wires_;
    std::vector<std::vector<int>> pinEl_;                       ///< per part and pin its element
    std::vector<int> wireEl_;
    mutable std::vector<int> up_;
    struct Hash { size_t operator()(const Pt& p) const { return std::hash<long long>()((static_cast<long long>(p.x) << 32) ^ static_cast<unsigned>(p.y)); } };
    std::unordered_map<Pt, Spot, Hash> spots_;
};

}  // namespace ohm
