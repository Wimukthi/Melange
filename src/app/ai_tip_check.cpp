// src/app/ai_tip_check.cpp - ai_tip.h: a drafted rule, read and tried out.  A rule that calls a good circuit wrong does
// more harm than none, so the built-in examples are what it has to leave alone.
#include <algorithm>
#include <sstream>

#include "ai_tip.h"
#include "assist.h"

namespace ohm {

std::string aiTipLanguage(const std::string& lib) { return lib.substr(0, std::min(lib.find("\n# ===="), lib.size())); }

AiTipCheck aiTipCheck(const std::string& text, const std::string& lib, const Library& library, const Schematic& here, const std::string& prefix, const RunControl& control) {
    AiTipCheck c;
    HintBook all, book;
    readHints(all, lib, "Hints.txt");
    book.kinds = all.kinds;
    std::istringstream in(text);
    for (std::string l; std::getline(in, l);)
        if (l.rfind("kind:", 0) == 0) return c.problem = "a tip cannot bring kinds of parts of its own: use the ones of the list", c;
    readHints(book, text, "The tip", true);
    if (!book.warnings.empty()) return c.problem = book.warnings.front(), c;
    if (book.rules.size() != 1) return c.problem = book.rules.empty() ? "it has no rule: the first line must be its name in [square brackets]" : "it has more than one rule: write only one", c;
    const HintRule& r = book.rules.front();
    c.key = r.key;
    c.name = r.name;
    const bool named = !r.key.empty() && r.key.size() <= 40 && std::all_of(r.key.begin(), r.key.end(), [](char k) { return (k >= 'a' && k <= 'z') || (k >= '0' && k <= '9') || k == '-'; }) && r.key[0] != '-';
    if (!named) return c.problem = "the name in the square brackets may only have small letters, digits and hyphens, at most 40", c;
    if (all.rule(r.key) != nullptr) return c.problem = "Melange has a tip called [" + r.key + "] already: choose another name", c;
    if (r.name.empty()) return c.problem = "it has no line \"name:\"", c;
    if (r.why.empty()) return c.problem = "it has no line \"why:\", which explains it", c;
    if (r.mark.empty() && r.about.empty() && r.typing.empty() && r.pull.empty()) return c.problem = "it says nothing: it needs a line mistake:, advice:, about, typing or pull:", c;
    if (!r.pull.empty() && r.fixes.empty()) return c.problem = "it has \"pull:\" but no \"fix:\" to suggest", c;

    size_t fits = 0;
    for (const Example& e : examples()) {
        if (control.cancel != nullptr && control.cancel->load()) return c.problem = "The trial was stopped", c;
        bool here1 = false;
        for (const HintFound& f : findHints(book, library, e.schematic)) {
            const auto known = [&] {   // an example that shows a mistake: Melange's own rules mark that part too
                const std::vector<HintFound> marks = findHints(all, library, e.schematic);
                return std::any_of(marks.begin(), marks.end(), [&](const HintFound& q) { return !q.mark.empty() && q.on == f.on; });
            };
            if (!f.mark.empty() && !known()) return c.problem = "it marks a part of Melange's example \"" + e.name + "\", which is right as it is: \"" + f.mark + "\". It needs a stricter \"when:\" or \"without:\"", c;
            here1 = true;
        }
        fits += here1 ? 1 : 0;
    }
    c.lines.push_back("It marks no good circuit among the " + std::to_string(examples().size()) + " examples" + (fits > 0 ? ", and it fits " + std::to_string(fits) + " of them." : "."));
    if (!r.pull.empty()) {
        c.lines.push_back("It suggests parts for a pulled wire. Keep it, then pull a wire to see it.");
        return c;
    }
    HintBook both = all;   // as it will be: the new rule before Melange's own
    both.rules.insert(both.rules.begin(), r);
    std::vector<HintFound> found = findHints(both, library, here, prefix);
    std::erase_if(found, [&](const HintFound& f) { return f.rule != &both.rules.front(); });
    if (found.empty()) {
        c.lines.push_back("It finds nothing in the circuit on your sheet. Draw the case it is for, and ask again, to see it at work.");
        return c;
    }
    const HintFound& f = found.front();
    c.lines.push_back("In your circuit it says:");
    if (!f.mark.empty()) c.lines.push_back(f.mark);
    for (const auto& [part, words] : f.about) c.lines.push_back(part + ": " + words);
    for (const auto& [part, words] : f.typing) c.lines.push_back("While you type " + part + "'s value: " + words);
    for (size_t k = 0; k < f.fixes.size(); ++k) {
        const AssistTrial t = assistTry(here, both, library, prefix, f, k, control);
        if (!t.error.empty()) return c.problem = "its fix \"" + f.fixes[k].title + "\" cannot be done: " + t.error, c;
        if (!t.good) return c.problem = "its fix \"" + f.fixes[k].title + "\" does not help. " + t.says, c;
        c.lines.push_back("Fix: " + f.fixes[k].title + ", " + t.says);
    }
    return c;
}

}  // namespace ohm
