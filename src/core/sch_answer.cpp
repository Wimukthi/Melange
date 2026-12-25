// src/core/sch_answer.cpp - answer.h: writes the question for an AI chat from the kinds there are, and reads its answer.
#include "answer.h"

#include <algorithm>
#include <cctype>
#include <sstream>

#include "sim_spice.h"

namespace ohm {

namespace {

const char kHead[] = "melange component";
const char kEnd[] = "(end of the question)";

void replaceAll(std::string& s, const std::string& from, const std::string& to) {
    for (size_t at = 0; (at = s.find(from, at)) != std::string::npos; at += to.size()) s.replace(at, from.size(), to);
}

std::string section(const std::string& file, const std::string& name) {
    std::istringstream in(file);
    std::string out;
    bool on = false;
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("===", 0) == 0) on = spiceTrim(line.substr(3)) == name;
        else if (on) out += line + "\n";
    }
    return out;
}

std::string describe(const ComponentKind& k) {
    std::string s = "kind = " + k.name + "\n  " + k.about + "\n";
    for (const KindValue& q : k.values) {
        s += "  " + q.key + ": " + q.ask;
        if (!q.choices.empty()) {
            s += ", one of these:";
            for (size_t n = 0; n < q.choices.size(); ++n) s += (n == 0 ? " " : " / ") + q.choices[n].label;
            s += ".";
        } else if (q.text == "names") {
            s += ", names with spaces between.";
        } else if (!q.text.empty()) {
            s += ", between begin and end.";
        } else {
            s += (q.unit.empty() ? "" : ", in " + q.unit) + (q.low != q.high ? " (" + kindNumber(q.low) + " to " + kindNumber(q.high) + ")" : "") + ".";
        }
        s += " " + q.look + "\n";
    }
    ComponentDraft d;
    d.name = "PART";
    d.text = kindText(k, d);
    readComponent(d);
    const bool own = std::any_of(k.values.begin(), k.values.end(), [](const KindValue& q) { return q.text == "names"; });
    if (d.type == "X") {
        s += "  pin names:";
        if (own) s += " your own inputs and outputs, VCC, GND";
        else
            for (const PinSpot& p : d.drawing.pins) s += " " + p.label;
        s += "\n";
    }
    if (const auto x = std::max_element(k.examples.begin(), k.examples.end(), [](const KindExample& a, const KindExample& b) {   // the one that shows most
            const auto size = [](const KindExample& e) { size_t n = 0; for (const auto& [key, t] : e.values) n += t.size(); return n; };
            return size(a) < size(b);
        }); x != k.examples.end()) {
        s += "  for example a " + x->name + ":\n";
        for (const KindValue& q : k.values)
            if (const auto it = x->values.find(q.key); it != x->values.end()) s += q.text == "program" || q.text == "table" ? q.key + " = begin\n" + it->second + "\nend\n" : q.key + " = " + it->second + "\n";
    }
    return s + "  Not in this model: " + k.missing + ".\n\n";
}

/// Without a chat's dress: bullets, quote marks, bold and code signs.
std::string bare(std::string s) {
    replaceAll(s, "**", "");
    replaceAll(s, "`", "");
    replaceAll(s, "\r", "");
    replaceAll(s, "\xC2\xA0", " ");
    s = spiceTrim(s);
    while (s.size() > 2 && (s[0] == '>' || s[0] == '-' || s[0] == '*') && s[1] == ' ') s = spiceTrim(s.substr(2));
    return s;
}

/// "p. 5", "page 5 (table)", "guess, from Fig. 3" -> the page as it is kept; "" when it says no such thing.
std::string pageOf(const std::string& tail) {
    std::string t = spiceTrim(tail);
    const std::string low = spiceLower(t);
    for (const char* w : { "guess", "estimat", "assum" })
        if (low.find(w) != std::string::npos) return "guess";
    for (const char* w : { "pages ", "page ", "pg. ", "pp. ", "p. ", "p " })
        if (low.rfind(w, 0) == 0) {
            t = spiceTrim(t.substr(std::string(w).size()));
            break;
        }
    if (t == spiceTrim(tail) && low.rfind("fig", 0) != 0 && low.rfind("table", 0) != 0 && low.rfind("sec", 0) != 0) {
        if (low.size() < 2 || low[0] != 'p' || std::isdigit(static_cast<unsigned char>(low[1])) == 0) return {};
        t = t.substr(1);   // p5
    }
    std::string page;
    for (const char c : t)
        if (c != ';' && static_cast<unsigned char>(c) >= 32 && page.size() < 24) page += c;
    while (!page.empty() && (static_cast<unsigned char>(page.back()) & 0xC0) == 0x80 && t.size() > page.size()) page.pop_back();
    return page;
}

/// The page at the end of a line, "; page 5" or "(page 5)", taken off it.
std::string takePage(std::string& value, bool number) {
    std::string page;
    if (const size_t semi = value.rfind(';'); semi != std::string::npos) {
        page = pageOf(value.substr(semi + 1));
        if (!page.empty() || number) value = spiceTrim(value.substr(0, number ? value.find(';') : semi));
    }
    if (const size_t open = value.rfind('('); page.empty() && number && open != std::string::npos && open > 0) {
        page = pageOf(value.substr(open + 1, value.find(')', open) - open - 1));
        if (!page.empty()) value = spiceTrim(value.substr(0, open));
    }
    return page;
}

/// "≈ −53 MHz typ." -> "-53 MHz"
std::string plainNumber(std::string v) {
    replaceAll(v, "\xE2\x88\x92", "-");
    for (const char* sign : { "\xE2\x89\x88", "\xC2\xB1", "~", "<", ">", "+" })
        if (v.rfind(sign, 0) == 0) v = spiceTrim(v.substr(std::string(sign).size()));
    for (const char* w : { " typical", " typ.", " typ", " max.", " max", " min.", " min" }) {
        const std::string s = w;
        if (v.size() > s.size() && spiceLower(v.substr(v.size() - s.size())) == s) v = spiceTrim(v.substr(0, v.size() - s.size()));
    }
    return v;
}

bool notGiven(const std::string& v) {
    const std::string l = spiceLower(v);
    for (const char* w : { "", "-", "?", "not given", "n/a", "na", "none", "unknown", "not specified", "not in the datasheet", "\xE2\x80\x93", "\xE2\x80\x94" })
        if (l == w || (*w != 0 && l == std::string(w) + ".")) return true;
    return false;
}

/// The part of a pasted text that the answer is in: behind the question, when all of the chat was copied.
std::string answerIn(const std::string& text) {
    const size_t q = text.rfind(kEnd);
    std::string t = q == std::string::npos ? text : text.substr(q + sizeof kEnd - 1);
    const size_t head = spiceLower(t).rfind(kHead);
    return head == std::string::npos ? t : t.substr(head + sizeof kHead - 1);
}

}  // namespace

std::string aiQuestion(const std::string& file, const std::string& part, const std::string& kind) {
    std::string s = section(file, "question"), kinds;
    for (const ComponentKind& k : componentKinds())
        if (kind.empty() || k.name == kind) kinds += describe(k);
    replaceAll(s, "[PART]", part.empty() ? "the part in the datasheet" : "the " + part);
    replaceAll(s, "[KINDS]", kinds);
    return s;
}

std::string aiCorrection(const std::string& file, const std::vector<std::string>& problems) {
    std::string s = section(file, "correction"), list;
    for (const std::string& p : problems) list += "- " + p + "\n";
    replaceAll(s, "[PROBLEMS]\n", list);
    return s;
}

bool looksLikeAnswer(const std::string& text) { return spiceLower(text).find(kHead) != std::string::npos; }

AiAnswer readAnswer(const std::string& text) {
    AiAnswer r;
    if (spiceTrim(text).empty()) return r.error = "There is no text to paste: copy the chat's answer first", r;
    std::vector<std::pair<std::string, std::string>> lines;   // key, value
    std::istringstream in(answerIn(text));
    for (std::string raw; std::getline(in, raw);) {
        const std::string line = bare(raw);
        if (spiceLower(line) == "end") break;
        const size_t at = line.find_first_of("=:");
        if (at == std::string::npos || at == 0) continue;
        std::string key = spiceLower(spiceTrim(line.substr(0, at))), value = spiceTrim(line.substr(at + 1));
        const std::string low = spiceLower(value);
        if (low == "begin" || low.rfind("begin ;", 0) == 0 || low.rfind("begin;", 0) == 0) {
            const std::string page = value.size() > 5 ? value.substr(value.find(';')) : "";
            value.clear();
            bool closed = false;
            while (std::getline(in, raw)) {
                if (!raw.empty() && raw.back() == '\r') raw.pop_back();
                if (closed = spiceLower(spiceTrim(raw)) == "end"; closed) break;
                if (spiceTrim(raw).rfind("```", 0) != 0) value += raw + "\n";
            }
            if (!closed) r.problems.push_back(key + " has a begin and no end: the answer was cut off");
            value += page;
        }
        lines.push_back({ key, value });
    }
    const auto kindLine = std::find_if(lines.begin(), lines.end(), [](const auto& l) { return l.first == "kind"; });
    if (kindLine == lines.end()) {
        r.error = text.find(kEnd) != std::string::npos ? "That is the question. Paste it into the chat, then copy the answer it gives" : "There is no filled-in form in this text: copy the chat's whole answer, from MELANGE COMPONENT to END";
        return r;
    }
    const ComponentKind* k = nullptr;
    for (const ComponentKind& c : componentKinds())
        if (spiceLower(c.name) == spiceLower(kindLine->second)) k = &c;
    if (k == nullptr && std::none_of(lines.begin(), lines.end(), [](const auto& l) { return l.first == "model" && !l.second.empty(); })) {
        r.error = "The answer says it is a \"" + kindLine->second.substr(0, 40) + "\", which is no kind Melange knows, and it has no SPICE model";
        return r;
    }
    if (k != nullptr) r.kind = k->name;
    for (auto& [key, value] : lines) {
        if (key == "kind") continue;
        if (const KindValue* q = k == nullptr ? nullptr : k->value(key); q != nullptr) {
            GivenValue g;
            g.page = takePage(value, q->text.empty());
            if (notGiven(value)) {
                r.left.push_back(key);
                continue;
            }
            double v = 0;
            std::string words;
            if (q->text.empty() && q->choices.empty()) value = plainNumber(value);
            else if (!q->text.empty() && value.find('\n') == std::string::npos) value = manyLines(value);
            const std::string wrong = q->text.empty() ? readKindValue(*q, value, v) : readKindWords(*q, value, words);
            if (!wrong.empty()) {
                r.problems.push_back(key + " = " + oneLine(value).substr(0, 60) + ": " + wrong);
                continue;
            }
            if (!q->choices.empty()) {
                for (const KindChoice& c : q->choices)
                    if (spiceLower(c.label) == spiceLower(value)) g.text = c.label;
            } else {
                g.text = q->text.empty() ? keptNumber(v) : words;
            }
            r.given[key] = g;
        } else if (key == "name") {
            for (const char c : value.substr(0, 32)) r.name += std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '+' || c == '-' ? c : '_';
            if (!componentNameError(r.name).empty()) r.name.clear();
        } else if (key == "note" || key == "remark") {
            std::string& to = key == "note" ? r.note : r.remark;
            const size_t most = key == "note" ? 120 : 400;
            for (const char c : value) to += static_cast<unsigned char>(c) < 32 ? ' ' : c;
            if (to.size() > most) {
                to.resize(most);
                while (!to.empty() && (static_cast<unsigned char>(to.back()) & 0x80) != 0) to.pop_back();
            }
        } else if (key == "model" && k == nullptr) {
            r.model = value;
        } else if (key.rfind("pin ", 0) == 0 && !notGiven(value)) {
            std::string number = spiceTrim(key.substr(4));
            if (std::isdigit(static_cast<unsigned char>(number[0])) == 0 && std::isdigit(static_cast<unsigned char>(value[0])) != 0) std::swap(number, value);   // the other way round
            for (char& c : number) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            std::string label = value.substr(0, value.find(';'));
            r.pins.push_back({ spiceTrim(label), number });
        } else if (k != nullptr && key.find(' ') == std::string::npos && key != "pin") {
            r.problems.push_back(key + ": " + k->name + " has no such value");
        }
    }
    if (k != nullptr && r.given.empty()) r.error = "The answer has no value in it that can be used" + (r.problems.empty() ? std::string() : ". " + r.problems[0]);
    return r;
}

void numberPins(ComponentDraft& d, const std::vector<std::pair<std::string, std::string>>& pins) {
    for (size_t k = 0; k < d.drawing.pins.size() && k < d.pins.size(); ++k) {
        std::string all;
        for (const auto& [name, number] : pins) {
            const std::string n = spiceLower(name);
            if (n != spiceLower(d.drawing.pins[k].label) && n != spiceLower(d.pins[k])) continue;
            if (!pinTextError(number).empty() || all.size() + number.size() > 14) continue;
            all += (all.empty() ? "" : "/") + number;
        }
        if (!all.empty()) d.drawing.pins[k].number = all;
    }
}

std::string aiSection(const std::string& file, const std::string& name) { return section(file, name); }

}  // namespace ohm
