// src/core/sch_hints_find.cpp - sch_hints.h: finds the circuits of the rules in a drawing, part by part and net by net.
#include "sch_hints.h"
#include "sch_hints_circuit.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>
#include <set>
#include <unordered_map>

namespace ohm {

namespace {

using hints::Circuit;
using hints::Placed;
using hints::ownValue;

constexpr double kNone = std::numeric_limits<double>::quiet_NaN();
constexpr int kMostSteps = 300000;              ///< of one rule, in a drawing of any size
constexpr size_t kMostFound = 400;              ///< by one rule

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

/// Does the name fit a pattern with * for anything?  Whatever the case.
bool fits(const std::string& pattern, const std::string& name) {
    size_t p = 0, n = 0, star = std::string::npos, from = 0;
    while (n < name.size()) {
        if (p < pattern.size() && pattern[p] == '*') star = p++, from = n;
        else if (p < pattern.size() && pattern[p] == name[n]) ++p, ++n;
        else if (star != std::string::npos) p = star + 1, n = ++from;
        else return false;
    }
    while (p < pattern.size() && pattern[p] == '*') ++p;
    return p == pattern.size();
}

class Finder {
public:
    Finder(const HintBook& book, const Library& lib, const Schematic& whole, const std::string& prefix) : book_(book), prefix_(prefix), c_(lib, whole, prefix) {}

    std::string nodeOf(const HintPin& p) const { return c_.nodeOf(p.part, p.pin); }

    void rule(const HintRule& r, const std::string& pulled, std::vector<HintFound>& out) {
        rule_ = &r;
        out_ = &out;
        seen_.clear();
        for (const std::vector<HintNeed>& n : r.find) {
            needs_ = &n;
            nets_.clear();
            taken_.assign(n.size(), -1);
            nets_["0"] = "0";
            const bool usesGround = std::any_of(n.begin(), n.end(), [](const HintNeed& q) { return std::find(q.nets.begin(), q.nets.end(), "0") != q.nets.end(); });
            if (!usesGround) nets_.erase("0");
            if (!pulled.empty()) {
                if (r.pull == "0") {
                    if (pulled != "0") continue;
                } else {
                    if (usesGround && pulled == "0") continue;
                    nets_[r.pull] = pulled;
                }
            }
            steps_ = kMostSteps;
            search(0);
        }
    }

private:
    bool isKind(const HintKind& k, const Placed& p) const {
        const Component& c = p.part->comp;
        if (c.type != k.type) return false;
        if (!k.model.empty() && !fits(lower(k.model), lower(c.model)) && !fits(lower(k.model), lower(c.subckt))) return false;
        if (!k.note.empty()) {   // a whole word of the note
            const std::string note = lower(p.note), want = lower(k.note);
            const size_t at = note.find(want);
            const auto edge = [&](size_t i) { return i >= note.size() || !std::isalnum(static_cast<unsigned char>(note[i])); };
            if (at == std::string::npos || (at > 0 && !edge(at - 1)) || !edge(at + want.size())) return false;
        }
        return k.where.empty() || hintValue(k.where, [&](const std::string& n) { return ownValue(c, n); }) > 0;
    }

    /// Calls take for every way the part's pins can be on the need's nets.
    template <class F> void ways(const HintNeed& need, const Placed& p, const F& take) {
        for (const HintKind& k : book_.kinds) {
            if (k.name != need.kind || !isKind(k, p)) continue;
            std::vector<std::string> on;
            if (k.pins.empty()) on = p.nodes;
            for (const int i : k.pins) on.push_back(i < static_cast<int>(p.nodes.size()) ? p.nodes[static_cast<size_t>(i)] : "");
            if (on.size() < need.nets.size()) continue;
            take(on);
            if (k.either && on.size() == 2) {
                std::swap(on[0], on[1]);
                take(on);
            }
            return;   // the first kind that it is
        }
    }

    /// Puts the nets under their names; false: another net has that name, or that net another name.
    bool bind(const std::vector<std::string>& names, const std::vector<std::string>& on, std::vector<std::string>& fresh) {
        for (size_t i = 0; i < names.size(); ++i) {
            if (names[i] == "_") continue;
            if (names[i] == "0" && on[i] != "0") return false;
            const auto it = nets_.find(names[i]);
            if (it != nets_.end()) {
                if (it->second != on[i]) return false;
                continue;
            }
            for (const auto& [name, node] : nets_)
                if (node == on[i]) return false;
            nets_[names[i]] = on[i];
            fresh.push_back(names[i]);
        }
        return true;
    }

    void unbind(const std::vector<std::string>& fresh) {
        for (const std::string& n : fresh) nets_.erase(n);
    }

    /// The parts that can be this one: those on a net it shares, when one is known.
    std::vector<int> candidates(const HintNeed& need) const {
        const std::vector<int>* best = nullptr;
        static const std::vector<int> none;
        for (const std::string& n : need.nets) {
            const auto it = nets_.find(n);
            if (it == nets_.end()) continue;
            const auto on = c_.onNet.find(it->second);
            const std::vector<int>* these = on == c_.onNet.end() ? &none : &on->second;
            if (best == nullptr || these->size() < best->size()) best = these;
        }
        if (best != nullptr) return *best;
        std::vector<int> all(c_.placed.size());
        for (size_t i = 0; i < all.size(); ++i) all[i] = static_cast<int>(i);
        return all;
    }

    void search(size_t k) {
        if (steps_ <= 0 || out_->size() >= kMostFound * book_.rules.size()) return;
        if (k == needs_->size()) {
            found();
            return;
        }
        const HintNeed& need = (*needs_)[k];
        for (const int i : candidates(need)) {
            if (--steps_ <= 0) return;
            if (std::find(taken_.begin(), taken_.end(), i) != taken_.end()) continue;
            ways(need, c_.placed[static_cast<size_t>(i)], [&](const std::vector<std::string>& on) {
                std::vector<std::string> fresh;
                if (bind(need.nets, on, fresh)) {
                    taken_[k] = i;
                    search(k + 1);
                    taken_[k] = -1;
                }
                unbind(fresh);
            });
        }
    }

    bool isThere(const HintNeed& need) {
        if (const Placed* self = need.nets.empty() ? placed(need.var) : nullptr)
            return std::any_of(book_.kinds.begin(), book_.kinds.end(), [&](const HintKind& k) { return k.name == need.kind && isKind(k, *self); });
        bool there = false;
        for (const int i : candidates(need)) {
            if (std::find(taken_.begin(), taken_.end(), i) != taken_.end()) continue;
            ways(need, c_.placed[static_cast<size_t>(i)], [&](const std::vector<std::string>& on) {
                std::vector<std::string> fresh;
                there = there || bind(need.nets, on, fresh);
                unbind(fresh);
            });
            if (there) return true;
        }
        return false;
    }

    const Placed* placed(const std::string& var) const {
        for (size_t k = 0; k < needs_->size(); ++k)
            if ((*needs_)[k].var == var && !var.empty()) return &c_.placed[static_cast<size_t>(taken_[k])];
        return nullptr;
    }

    double value(const std::string& name) const {
        if (const auto it = lets_.find(name); it != lets_.end()) return it->second;
        const size_t dot = name.find('.');
        if (dot == std::string::npos) return kNone;
        const std::string head = name.substr(0, dot), rest = name.substr(dot + 1);
        if (head == "circuit") return rest == "grounds" ? c_.grounds : rest == "parts" ? static_cast<double>(c_.placed.size()) : rest == "supply" ? c_.supply : rest == "dt" ? c_.s.dt : kNone;
        if (head == "pins" || head == "dc" || head == "ground" || head == "signal") {
            const auto net = nets_.find(rest);
            if (net == nets_.end()) return kNone;
            if (head == "ground") return net->second == "0" ? 1 : 0;
            if (head == "signal") return c_.signals.count(net->second) != 0 ? 1 : 0;
            if (head == "pins") {
                const auto it = c_.pins.find(net->second);
                return it == c_.pins.end() ? 0 : it->second;
            }
            const auto it = c_.volts.find(net->second);
            return it == c_.volts.end() ? kNone : it->second;
        }
        const Placed* p = placed(head);
        return p == nullptr ? kNone : ownValue(p->part->comp, rest);
    }

    /// A pin on that net, as a repair names it: one of the rule's own parts when there is one.
    HintPin pinOn(const std::string& node) const {
        for (const int i : taken_) {
            if (i < 0) continue;
            const Placed& p = c_.placed[static_cast<size_t>(i)];
            for (size_t k = 0; k < p.nodes.size(); ++k)
                if (p.nodes[k] == node) return { p.part->comp.id, static_cast<int>(k) };
        }
        for (const Placed& p : c_.placed)
            for (size_t k = 0; k < p.nodes.size(); ++k)
                if (p.nodes[k] == node) return { p.part->comp.id, static_cast<int>(k) };
        return {};
    }

    /// {r}: a part's name; {net a}: a pin of that net.
    std::string word(const std::string& in, bool repair) const {
        if (const Placed* p = placed(in)) return (repair ? prefix_ : "") + p->part->comp.id;
        if (in.rfind("net ", 0) != 0) return {};
        const auto it = nets_.find(in.substr(4));
        if (it == nets_.end()) return {};
        if (it->second == "0") return "GROUND";
        const HintPin at = pinOn(it->second);
        for (const Placed& p : c_.placed)
            if (p.part->comp.id == at.part) {
                const std::vector<std::string>& names = p.part->comp.type == "X" ? p.part->comp.nodes : findType(p.part->comp.type)->pins;
                if (at.pin < static_cast<int>(names.size())) return (repair ? prefix_ : "") + at.part + "." + names[static_cast<size_t>(at.pin)];
            }
        return {};
    }

    void found() {
        const HintRule& r = *rule_;
        std::set<int> ids(taken_.begin(), taken_.end());   // the same parts another way round say nothing new
        std::string key;
        for (const int i : ids) key += std::to_string(i) + ",";
        if (!r.on.empty() && placed(r.on) != nullptr) key += placed(r.on)->part->comp.id;
        if (seen_.count(key) != 0) return;

        lets_.clear();
        const HintLookup values = [&](const std::string& n) { return value(n); };
        for (const auto& [name, e] : r.let) lets_[name] = hintValue(e, values);
        for (const std::string& w : r.when)
            if (!(hintValue(w, values) > 0)) return;
        for (const HintNeed& n : r.without)
            if (isThere(n)) return;
        const auto says = [&](const std::string& t) { return hintText(t, values, [&](const std::string& in) { return word(in, false); }); };

        HintFound f;
        f.rule = &r;
        for (size_t k = 0; k < needs_->size(); ++k) {
            const std::string& id = c_.placed[static_cast<size_t>(taken_[k])].part->comp.id;
            f.parts.emplace_back((*needs_)[k].var, id);
            if (f.on.empty() || (*needs_)[k].var == r.on) f.on = id;
        }
        const auto mark = says(r.mark);
        if (!mark) return;
        f.mark = *mark;
        f.why = says(r.why).value_or("");
        f.formula = says(r.formula).value_or("");
        for (const HintFix& fix : r.fixes) {
            HintFix done;
            const auto title = says(fix.title);
            if (!title) continue;
            done.title = *title;
            for (const std::string& l : fix.lines)
                if (const auto t = hintText(l, values, [&](const std::string& in) { return word(in, true); })) done.lines.push_back(*t);
            if (done.lines.size() == fix.lines.size()) f.fixes.push_back(std::move(done));
        }
        if (!r.pull.empty() && f.fixes.empty()) return;
        for (const auto& [from, to] : { std::pair{ &r.about, &f.about }, std::pair{ &r.typing, &f.typing } })
            for (const auto& [var, text] : *from)
                if (const auto t = says(text)) to->emplace_back(placed(var)->part->comp.id, *t);
        if (const size_t open = r.measure.find('('), close = r.measure.find(')'); open != std::string::npos && close != std::string::npos) {
            const std::string what = r.measure.substr(open + 1, close - open - 1);
            f.measure.current = r.measure[0] == 'i';
            HintPin at;
            if (const Placed* p = placed(what)) at.part = p->part->comp.id;
            else if (const auto it = nets_.find(what); it != nets_.end()) at = pinOn(it->second);
            const auto label = says(r.measure.substr(close + 1));
            if (!at.part.empty() && label) f.measure.part = prefix_ + at.part, f.measure.pin = at.pin, f.measure.label = label->substr(std::min(label->find_first_not_of(' '), label->size()));
        }
        seen_.insert(key);
        out_->push_back(std::move(f));
    }

    const HintBook& book_;
    std::string prefix_;
    Circuit c_;

    const HintRule* rule_ = nullptr;
    const std::vector<HintNeed>* needs_ = nullptr;
    std::vector<HintFound>* out_ = nullptr;
    std::map<std::string, std::string> nets_;   ///< the rule's names -> nodes
    std::vector<int> taken_;                    ///< per need its part
    std::map<std::string, double> lets_;
    std::set<std::string> seen_;
    int steps_ = 0;
};

const std::string* textFor(const std::vector<std::pair<std::string, std::string>>& in, const std::string& id) {
    for (const auto& [part, text] : in)
        if (part == id) return &text;
    return nullptr;
}

}  // namespace

std::string HintFound::id() const {
    std::string s = rule == nullptr ? "" : rule->key;
    for (const auto& [var, part] : parts) s += "|" + part;
    return s;
}
const std::string* HintFound::aboutPart(const std::string& part) const { return textFor(about, part); }
const std::string* HintFound::typingPart(const std::string& part) const { return textFor(typing, part); }

std::vector<HintFound> findHints(const HintBook& book, const Library& library, const Schematic& whole, const std::string& prefix, const HintPin* pull) {
    std::vector<HintFound> out;
    try {
        Finder f(book, library, whole, prefix);
        const std::string pulled = pull == nullptr ? "" : f.nodeOf(*pull);
        if (pull != nullptr && pulled.empty()) return out;
        for (const HintRule& r : book.rules)
            if (r.pull.empty() == (pull == nullptr)) f.rule(r, pulled, out);
    } catch (const std::exception&) {
        out.clear();   // two parts of one name, or worse: the checks of the circuit say so
    }
    return out;
}

}  // namespace ohm
