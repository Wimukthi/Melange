// src/app/ai_fix_paper.cpp - FixPaper of ai_fix_paper.h: reading a drawing into grid points, and joining, cutting and
// removing.  ai_fix_place.cpp finds the places.
#include "ai_fix_paper.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <map>

#include "editor.h"
#include "editor_internal.h"

namespace ohm {

using ed::onWire;

namespace {

constexpr int kLongest = 3000;                  ///< of a wire's points that are looked at

Pt step(Pt from, Pt to) {                       ///< one grid unit from `from` towards `to`
    const auto sign = [](int v) { return v > 0 ? 1 : v < 0 ? -1 : 0; };
    return { from.x + sign(to.x - from.x), from.y + sign(to.y - from.y) };
}

int apart(Pt a, Pt b) { return std::abs(a.x - b.x) + std::abs(a.y - b.y); }

bool isTag(const Part& p) { return p.type == Part::Type::Ground || (p.type == Part::Type::Label && !isPort(p)); }

}  // namespace

FixPaper::FixPaper(std::vector<Part>& parts, std::vector<Wire>& wires) : parts_(parts), wires_(wires) { look(); }

int FixPaper::root(int i) const {
    while (up_[static_cast<size_t>(i)] != i) {
        int& u = up_[static_cast<size_t>(i)];
        u = up_[static_cast<size_t>(u)];
        i = u;
    }
    return i;
}

void FixPaper::look() {
    up_.assign(1, 0);   // element 0: ground
    wireEl_.clear();
    pinEl_.assign(parts_.size(), {});
    spots_.clear();
    const auto add = [&] { up_.push_back(static_cast<int>(up_.size())); return up_.back(); };
    const auto unite = [&](int a, int b) { a = root(a), b = root(b); if (a != b) up_[static_cast<size_t>(std::max(a, b))] = std::min(a, b); };
    for (size_t w = 0; w < wires_.size(); ++w) wireEl_.push_back(add());
    for (size_t w = 0; w < wires_.size(); ++w)
        for (size_t j = 0; j < wires_.size(); ++j)
            if (w != j && wires_[w].bus == wires_[j].bus && (onWire(wires_[w].a, wires_[j]) || onWire(wires_[w].b, wires_[j]))) unite(wireEl_[w], wireEl_[j]);
    std::map<Pt, int> there;
    std::map<std::string, int> names;
    std::vector<Pt> buses;
    for (size_t i = 0; i < parts_.size(); ++i) {
        const Part& p = parts_[i];
        const std::vector<Pt> pins = pinPositions(p);
        for (size_t k = 0; k < pins.size(); ++k) {
            const int el = add();
            pinEl_[i].push_back(el);
            const bool bus = onBus({ p.comp.id, static_cast<int>(k) }) || (p.type == Part::Type::Label && !busNets(p.comp.expr).empty());
            if (bus) buses.push_back(pins[k]);
            for (size_t w = 0; w < wires_.size(); ++w)
                if (wires_[w].bus == bus && onWire(pins[k], wires_[w])) unite(el, wireEl_[w]);
            if (bus) continue;
            if (const auto at = there.emplace(pins[k], el); !at.second) unite(el, at.first->second);
            if (p.type == Part::Type::Ground || (p.type == Part::Type::Label && p.comp.expr == "0")) unite(el, 0);
            else if (p.type == Part::Type::Label)
                if (const auto at = names.emplace(p.comp.expr, el); !at.second) unite(el, at.first->second);
        }
    }
    const auto net = [&](Pt q, int el) {
        Spot& s = spots_[q];
        if (s.net >= 0 && s.net != root(el)) s.shared = true;
        s.net = root(el);
    };
    for (size_t w = 0; w < wires_.size(); ++w) {
        Pt q = wires_[w].a;
        for (int n = 0; n < kLongest; ++n) {
            net(q, wireEl_[w]);
            if (wires_[w].bus) spots_[q].shared = true;
            if (q == wires_[w].b) break;
            q = step(q, wires_[w].b);
        }
    }
    for (size_t i = 0; i < parts_.size(); ++i) {
        const Part& p = parts_[i];
        const std::vector<Pt> pins = pinPositions(p);
        for (size_t k = 0; k < pins.size(); ++k) net(pins[k], pinEl_[i][k]);
        Box b = partBox(p);
        if (b.x1 - b.x0 > 400 || b.y1 - b.y0 > 400) continue;
        const bool lying = b.x1 - b.x0 > b.y1 - b.y0;
        if (p.type == Part::Type::Component && pins.size() == 2) (lying ? b.x0 : b.y0) += 1, (lying ? b.x1 : b.y1) -= 1;   // its leads are thin
        const int x0 = static_cast<int>(std::ceil(b.x0)), x1 = static_cast<int>(std::floor(b.x1)), y0 = static_cast<int>(std::ceil(b.y0)), y1 = static_cast<int>(std::floor(b.y1));
        for (int x = x0; x <= x1; ++x)
            for (int y = y0; y <= y1; ++y) ++spots_[{ x, y }].body;
        if (p.type != Part::Type::Component) continue;
        if (lying)
            for (int x = x0; x <= x1; ++x) ++spots_[{ x, y0 - 1 }].text, ++spots_[{ x, y1 + 1 }].text;
        else
            for (int y = y0; y <= y1; ++y) ++spots_[{ x1 + 1, y }].text, ++spots_[{ x1 + 2, y }].text;
    }
    for (const Pt q : buses) spots_[q].shared = true;
}

int FixPaper::find(const std::string& id) const {
    for (size_t i = 0; i < parts_.size(); ++i)
        if (parts_[i].comp.id == id) return static_cast<int>(i);
    return -1;
}

Pt FixPaper::at(const FixPin& pin) const { return pinPositions(parts_[static_cast<size_t>(find(pin.first))])[static_cast<size_t>(pin.second)]; }

int FixPaper::rootOf(const FixPin& pin) const { return root(pinEl_[static_cast<size_t>(find(pin.first))][static_cast<size_t>(pin.second)]); }

bool FixPaper::onBus(const FixPin& pin) const {
    const int i = find(pin.first);
    if (i < 0 || !isBlock(parts_[static_cast<size_t>(i)])) return false;
    const std::vector<std::string>& n = parts_[static_cast<size_t>(i)].comp.nodes;
    return static_cast<size_t>(pin.second) < n.size() && !busNets(n[static_cast<size_t>(pin.second)]).empty();
}

const FixPaper::Spot* FixPaper::spot(Pt p) const {
    const auto it = spots_.find(p);
    return it == spots_.end() ? nullptr : &it->second;
}

bool FixPaper::clear(Pt p) const {
    const Spot* s = spot(p);
    return s == nullptr || (s->body == 0 && s->net < 0);
}

std::vector<FixPins> FixPaper::groups(const FixPins& pins) const {
    std::map<int, FixPins> by;
    for (const FixPin& p : pins) by[rootOf(p)].insert(p);
    std::vector<FixPins> out;
    for (auto& [r, g] : by) out.push_back(std::move(g));
    return out;
}

bool FixPaper::grounded(const FixPins& pins) const {
    return std::any_of(pins.begin(), pins.end(), [&](const FixPin& p) { return rootOf(p) == root(0); });
}

std::string FixPaper::label(const FixPins& pins) const {
    std::set<int> roots;
    for (const FixPin& p : pins) roots.insert(rootOf(p));
    for (size_t i = 0; i < parts_.size(); ++i)
        if (parts_[i].type == Part::Type::Label && busNets(parts_[i].comp.expr).empty() && roots.count(root(pinEl_[i][0])) != 0) return parts_[i].comp.expr;
    return {};
}

std::vector<Pt> FixPaper::points(const FixPins& pins) const {
    std::set<int> roots;
    std::vector<Pt> first, more;
    for (const FixPin& p : pins) {
        if (onBus(p)) continue;
        roots.insert(rootOf(p));
        if (const Spot* s = spot(at(p)); s != nullptr && !s->shared) first.push_back(at(p));
    }
    for (const auto& [q, s] : spots_)
        if (s.net >= 0 && !s.shared && s.body == 0 && roots.count(s.net) != 0) more.push_back(q);
    std::sort(more.begin(), more.end());
    const size_t each = more.size() / 200 + 1;   // of a very long net some
    for (size_t k = 0; k < more.size(); k += each) first.push_back(more[k]);
    return first;
}

void FixPaper::draw(const Route& r) {
    for (size_t k = 1; k < r.corners.size(); ++k)
        if (!(r.corners[k - 1] == r.corners[k])) wires_.push_back({ r.corners[k - 1], r.corners[k], false });
    look();
}

void FixPaper::join(const FixPins& a, const FixPins& b, const std::string& name) {
    if (a.empty() || b.empty() || rootOf(*a.begin()) == rootOf(*b.begin())) return;
    if (const Route r = route(points(a), points(b), 18); r.there()) return draw(r);
    const std::string la = label(a), lb = label(b);
    const std::string n = !la.empty() ? la : !lb.empty() ? lb : !name.empty() ? name : freeId("NET");
    if (la != n) tag(a, n);
    tag(b, n);   // also when it has a name: then the net has two
}

bool FixPaper::cut(const FixPin& pin, FixPins rest, const std::string& name) {
    const Pt p = at(pin);
    for (const Part& q : parts_) {
        if (q.comp.id == pin.first || q.type == Part::Type::Probe || isTag(q)) continue;
        for (const Pt o : pinPositions(q))
            if (o == p) return false;
    }
    const bool ground = rootOf(pin) == root(0);
    std::erase_if(parts_, [&](const Part& q) { return isTag(q) && q.pos == p; });
    std::vector<Part> probes;   // on the pin itself: they go on showing the net
    for (const Part& q : parts_)
        if (q.type == Part::Type::Probe && q.pos == p && rest.erase({ q.comp.id, 0 }) != 0) probes.push_back(q);
    if (rest.empty()) probes.clear();
    std::erase_if(parts_, [&](const Part& q) { return std::any_of(probes.begin(), probes.end(), [&](const Part& o) { return o.comp.id == q.comp.id; }); });
    std::vector<Wire> left;
    std::vector<Pt> ends, joints;   // joints: what can be joined to a wire's middle
    for (const Wire& w : wires_) joints.push_back(w.a), joints.push_back(w.b);
    for (const Part& q : parts_)
        for (const Pt o : pinPositions(q)) joints.push_back(o);
    for (const Wire& w : wires_) {
        if (w.bus || !onWire(p, w)) {
            left.push_back(w);
            continue;
        }
        for (const Pt far : { w.a, w.b }) {
            if (far == p) continue;
            Pt near = far;   // back to the first thing joined: an end in between could touch a wire that only crosses
            for (const Pt o : joints)
                if (!(o == p) && onWire(o, { p, far, false }) && apart(p, o) < apart(p, near)) near = o;
            if (!(near == far)) left.push_back({ far, near, false });
            ends.push_back(near);
        }
    }
    wires_ = std::move(left);
    trim(std::move(ends));
    FixPins done;
    for (const FixPins& g : groups(rest)) {
        if (ground) {
            if (!grounded(g)) this->ground(g);
        } else if (done.empty()) {
            if (!name.empty() && label(rest).empty()) tag(g, name);   // its label stood on the pin
        } else {
            join(done, g, name);
        }
        done.insert(g.begin(), g.end());
    }
    for (Part& q : probes) put(points(rest), std::move(q));
    return true;
}

/// Wire ends where something was taken away: what leads nowhere goes, back to the next thing that is joined.
void FixPaper::trim(std::vector<Pt> ends) {
    std::deque<Pt> todo(ends.begin(), ends.end());
    for (int guard = 0; !todo.empty() && guard < 2000; ++guard) {
        const Pt q = todo.front();
        todo.pop_front();
        // Everything that hangs together with q, by touch alone.
        std::vector<char> in(wires_.size(), 0);
        std::set<size_t> tags;
        bool held = false, more = true;
        const auto touches = [&](Pt o) {
            if (o == q) return true;
            for (size_t w = 0; w < wires_.size(); ++w)
                if (in[w] != 0 && onWire(o, wires_[w])) return true;
            return false;
        };
        while (more) {
            more = false;
            for (size_t w = 0; w < wires_.size(); ++w) {
                if (in[w] != 0 || wires_[w].bus) continue;
                bool t = onWire(q, wires_[w]) || touches(wires_[w].a) || touches(wires_[w].b);
                for (size_t v = 0; v < wires_.size() && !t; ++v) t = in[v] != 0 && (onWire(wires_[v].a, wires_[w]) || onWire(wires_[v].b, wires_[w]));
                if (t) in[w] = 1, more = true;
            }
        }
        for (size_t i = 0; i < parts_.size(); ++i)
            for (const Pt o : pinPositions(parts_[i]))
                if (touches(o)) isTag(parts_[i]) ? (void)tags.insert(i) : (void)(held = true);
        if (!held) {   // no part is left on it
            std::vector<Wire> left;
            for (size_t w = 0; w < wires_.size(); ++w)
                if (in[w] == 0) left.push_back(wires_[w]);
            wires_ = std::move(left);
            for (auto it = tags.rbegin(); it != tags.rend(); ++it) parts_.erase(parts_.begin() + static_cast<long long>(*it));
            continue;
        }
        std::vector<Pt> pins;
        for (const Part& p : parts_)
            for (const Pt o : pinPositions(p)) pins.push_back(o);
        int only = -1, count = 0;
        for (size_t w = 0; w < wires_.size(); ++w)
            if (onWire(q, wires_[w])) only = static_cast<int>(w), ++count;
        if (count != 1 || std::find(pins.begin(), pins.end(), q) != pins.end()) continue;
        const Wire w = wires_[static_cast<size_t>(only)];
        if (!(w.a == q) && !(w.b == q)) continue;
        const Pt far = w.a == q ? w.b : w.a;
        Pt stop = far;
        for (size_t v = 0; v < wires_.size(); ++v)
            for (const Pt o : { wires_[v].a, wires_[v].b })
                if (static_cast<int>(v) != only && onWire(o, w) && apart(q, o) < apart(q, stop)) stop = o;
        for (const Pt o : pins)
            if (onWire(o, w) && apart(q, o) < apart(q, stop)) stop = o;
        wires_.erase(wires_.begin() + only);
        if (stop == far) todo.push_back(far);
        else wires_.push_back({ stop, far, false });
    }
    look();
}

void FixPaper::remove(const std::string& id) {
    const int i = find(id);
    if (i < 0) return;
    std::vector<Pt> ends = pinPositions(parts_[static_cast<size_t>(i)]);
    parts_.erase(parts_.begin() + i);
    for (const Part& p : parts_)   // a probe of its current has nothing to measure
        if (p.type == Part::Type::Probe && p.comp.model == id) ends.push_back(p.pos);
    std::erase_if(parts_, [&](const Part& p) { return p.type == Part::Type::Probe && p.comp.model == id; });
    trim(std::move(ends));
}

bool FixPaper::swapInPlace(const std::string& id, int i, int j) {
    Part& p = parts_[static_cast<size_t>(find(id))];
    const std::vector<Pt> was = pinPositions(p);
    const int before = p.rot;
    std::vector<Pt> want = was;
    std::swap(want[static_cast<size_t>(i)], want[static_cast<size_t>(j)]);
    for (int r = 0; r < 8; ++r) {
        p.rot = r;
        if (pinPositions(p) == want) return look(), true;
    }
    p.rot = before;
    return false;
}

std::string FixPaper::freeId(const char* prefix) const {
    for (int n = 1;; ++n) {
        const std::string name = prefix + std::to_string(n);
        if (std::none_of(parts_.begin(), parts_.end(), [&](const Part& p) { return p.comp.id == name || p.comp.expr == name; })) return name;
    }
}

}  // namespace ohm
