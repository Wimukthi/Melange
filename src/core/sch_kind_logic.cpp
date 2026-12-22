// src/core/sch_kind_logic.cpp - kinds with texts (kind.h): pin names, a program and a function table.  The texts in the
// template, what is wrong with them, and the rows of the table run on the model.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <set>
#include <sstream>

#include "kind.h"
#include "sim_mcu.h"
#include "sim_spice.h"

namespace ohm {

namespace {

std::vector<std::string> wordsIn(const std::string& s) {
    std::istringstream in(s);
    std::vector<std::string> out;
    for (std::string w; in >> w;) out.push_back(w);
    return out;
}

void replaceAll(std::string& s, const std::string& from, const std::string& to) {
    for (size_t at = 0; (at = s.find(from, at)) != std::string::npos; at += to.size()) s.replace(at, from.size(), to);
}

/// The names lists of a kind in its order: the inputs, then the outputs.
std::vector<std::vector<std::string>> namesOf(const ComponentKind& k, const std::map<std::string, GivenValue>& given) {
    std::vector<std::vector<std::string>> out;
    for (const KindValue& q : k.values)
        if (q.text == "names") out.push_back(wordsIn(kindTextOf(q, given)));
    out.resize(2);
    return out;
}

/// A row: a sign for each input, 0 1 x ^ v, and for each output, 0 1 x.
using Row = std::string;

std::vector<Row> rowsOf(const std::string& table, size_t ins, size_t outs, std::string& error) {
    std::vector<Row> rows;
    std::istringstream in(table);
    for (std::string line; std::getline(in, line);) {
        Row r;
        for (const char c : line)
            if (c != ' ' && c != '=') r += c;
        if (r.empty()) continue;
        if (r.size() < ins || r.size() > ins + outs) {
            error = "\"" + spiceTrim(line) + "\" has " + std::to_string(r.size()) + " signs: " + std::to_string(ins) + " inputs and " + std::to_string(outs) + " outputs make " + std::to_string(ins + outs);
            return {};
        }
        r.resize(ins + outs, 'x');
        if (r.find_first_of("^v", ins) != std::string::npos) {
            error = "\"" + spiceTrim(line) + "\": an output is 0, 1 or X, not an edge";
            return {};
        }
        rows.push_back(r);
    }
    if (rows.size() > 200) error = "At most 200 rows are tested", rows.clear();
    return rows;
}

std::string shown(const Row& r, size_t ins) {
    std::string s;
    for (size_t k = 0; k < r.size(); ++k) s += (k == ins ? " = " : k == 0 ? "" : " ") + std::string(1, r[k] == 'x' ? 'X' : r[k]);
    return s;
}

struct TableRun {
    std::vector<std::string> got;           ///< per row: its outputs
    double delay = -1;                      ///< the longest, s
    double drop = 0;                        ///< of the first output after the last row, with the load
};

/// The rows one after another; an X at an input is `either`.
TableRun runRows(const std::vector<Row>& rows, size_t ins, size_t outs, char either, const std::string& text, const std::string& name, double vs, double tpd, double load, const RunControl& control) {
    const double T = 40 * tpd, edge = tpd / 50;
    std::string deck = "t\n" + text + "\nVP p 0 " + spiceFmt(vs) + "\nX1", nodes;
    for (size_t k = 0; k < ins; ++k) {
        nodes += " i" + std::to_string(k);
        std::string wave = "VI" + std::to_string(k) + " i" + std::to_string(k) + " 0 PWL(";
        double level = -1;
        const auto go = [&](double t, double to) {
            if (level < 0) wave += "0 " + spiceFmt(to);
            else if (to != level) wave += " " + spiceFmt(t) + " " + spiceFmt(level) + " " + spiceFmt(t + edge) + " " + spiceFmt(to);
            level = to;
        };
        for (size_t r = 0; r < rows.size(); ++r) {
            const char c = rows[r][k] == 'x' ? either : rows[r][k];
            const double t = T * static_cast<double>(r);
            go(t, c == '1' || c == 'v' ? vs : 0);
            if (c == '^' || c == 'v') go(t + T / 2, c == '^' ? vs : 0);
        }
        deck.insert(deck.rfind("\nX1"), "\n" + wave + ")");
    }
    for (size_t k = 0; k < outs; ++k) nodes += " o" + std::to_string(k);
    deck += nodes + " p 0 " + name + "\n";
    for (size_t k = 0; k < outs; ++k) deck += "RO" + std::to_string(k) + " o" + std::to_string(k) + " 0 100meg\n";
    if (load > 0) deck += "IL o0 0 " + spiceFmt(load) + "\n";
    const SpiceDeck d = readSpice(deck + ".tran " + spiceFmt(T / 400) + " " + spiceFmt(T * static_cast<double>(rows.size())) + "\n.end\n");
    const Dataset set = run(d.circuit, d.analyses.at(0), control);
    TableRun out;
    out.got.assign(rows.size(), std::string(outs, '0'));
    for (size_t k = 0; k < outs; ++k) {
        const Signal* s = set.find("V(o" + std::to_string(k) + ")");
        if (s == nullptr) throw CircuitError("the output cannot be read");
        size_t at = 0;
        for (size_t r = 0; r < rows.size(); ++r) {
            const double t = T * static_cast<double>(r), end = t + 0.95 * T;
            const bool edged = rows[r].find_first_of("^v") < ins;
            const double from = (edged ? t + T / 2 : t) + edge / 2;
            double crossed = -1;
            while (at + 1 < set.x.size() && set.x[at + 1] <= end) {
                const double a = s->re[at] - vs / 2, b = s->re[at + 1] - vs / 2;
                if (set.x[at + 1] > from && (a < 0) != (b < 0)) crossed = set.x[at] + (set.x[at + 1] - set.x[at]) * a / (a - b);
                ++at;
            }
            out.got[r][k] = s->re[at] > vs / 2 ? '1' : '0';
            if (r > 0 && crossed > from) out.delay = std::max(out.delay, crossed - from);
        }
        if (k == 0) out.drop = s->re[at] > vs / 2 ? vs - s->re[at] : -s->re[at];
    }
    return out;
}

}  // namespace

std::string oneLine(const std::string& text) {
    std::string s = text;
    replaceAll(s, "\n", " \\ ");
    return s;
}

std::string manyLines(const std::string& text) {
    std::string out;
    std::istringstream in(text);
    for (std::string part; std::getline(in, part, '\\');) out += (out.empty() ? "" : "\n") + spiceTrim(part);
    return out;
}

std::string readKindWords(const KindValue& q, const std::string& given, std::string& out) {
    std::string text;   // one blank between words, no empty lines, no backslash (it parts the lines in the file)
    std::istringstream in(given);
    for (std::string line; std::getline(in, line);) {
        for (const auto& [from, to] : { std::pair{ "\xE2\x86\x91", "^" }, { "\xE2\x86\x93", "v" }, { "\\", " " }, { "\t", " " }, { "\r", " " }, { "\xC2\xA0", " " } }) replaceAll(line, from, to);
        std::string l;
        for (const std::string& w : wordsIn(line)) l += (l.empty() ? "" : " ") + w;
        if (!l.empty()) text += (text.empty() ? "" : "\n") + l;
    }
    out = text;
    if (text.size() > 8000) return q.ask + " is too long";
    if (q.text == "names") {
        for (char& c : text)
            if (c == ',' || c == ';' || c == '\n') c = ' ';
        const std::vector<std::string> names = wordsIn(text);
        if (names.empty()) return q.ask + ": enter the names of the pins, such as " + q.typical;
        if (names.size() > 32) return "At most 32 " + spiceLower(q.ask);
        out.clear();
        for (const std::string& w : names) {
            if (w.size() > 16 || std::isalpha(static_cast<unsigned char>(w[0])) == 0 ||
                !std::all_of(w.begin(), w.end(), [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }))
                return "\"" + w + "\" cannot be the name of a pin here: a letter, then letters, digits and _, at most 16";
            out += (out.empty() ? "" : " ") + w;
        }
    } else if (q.text == "table") {
        out.clear();
        std::istringstream lines(text);
        for (std::string line; std::getline(lines, line);) {
            std::string r;
            for (const char c : line) {
                const char s = c == 'H' || c == 'h' ? '1' : c == 'L' || c == 'l' ? '0' : c == 'x' || c == '-' ? 'X' : c == '|' || c == ':' ? '=' : c == ',' ? ' ' : c;
                if (std::string("01X^v= ").find(s) == std::string::npos) return "The function table has only 0 1 (or L H), X, ^ and v, not " + std::string(1, c);
                r += s;
            }
            std::string tidy;   // "00=1" and "0 0 = 1" alike
            for (const char c : r)
                if (c != ' ') tidy += (tidy.empty() ? "" : " ") + std::string(1, c);
            out += (out.empty() ? "" : "\n") + tidy;
        }
    }
    return {};
}

std::string kindTextOf(const KindValue& q, const std::map<std::string, GivenValue>& given) {
    const auto it = given.find(q.key);
    return it == given.end() || it->second.text.empty() ? q.typical : it->second.text;
}

std::string withTexts(const ComponentKind& k, std::string text, const std::map<std::string, GivenValue>& given) {
    for (const KindValue& q : k.values) {
        if (q.text.empty()) continue;
        const std::string is = kindTextOf(q, given);
        if (q.text == "names") {
            const std::vector<std::string> names = wordsIn(is);
            const std::string each = "[each " + q.key + "]";
            std::istringstream in(text);
            std::string out;
            for (std::string line; std::getline(in, line);) {
                if (line.compare(0, each.size(), each) != 0) {
                    out += line + "\n";
                    continue;
                }
                for (const std::string& n : names) {
                    std::string one = line.substr(each.size());
                    replaceAll(one, "[*]", spiceLower(n));
                    out += one + "\n";
                }
            }
            text = out;
            std::string commas;
            for (const std::string& n : names) commas += (commas.empty() ? "" : ",") + n;
            replaceAll(text, "[" + q.key + ",]", commas);
            replaceAll(text, "[" + q.key + "#]", std::to_string(names.size()));
            for (const char side : std::string("LRTB")) {
                std::string places;
                for (size_t n = 0; n < names.size(); ++n) places += (n == 0 ? "" : ",") + std::string(1, side) + std::to_string(n);
                replaceAll(text, "[" + q.key + "@" + side + "]", places);
            }
        }
        replaceAll(text, "[" + q.key + "]", q.text == "program" ? spiceProgram(is) : spiceLower(is));
    }
    return text;
}

std::string textsWrong(const ComponentKind& k, const std::map<std::string, GivenValue>& given) {
    if (std::none_of(k.values.begin(), k.values.end(), [](const KindValue& q) { return !q.text.empty(); })) return {};
    const std::vector<std::vector<std::string>> names = namesOf(k, given);
    std::set<std::string> seen{ "vdd", "vss" };
    for (const std::vector<std::string>& list : names)
        for (const std::string& n : list) {
            if (n.size() == 1 && (spiceLower(n) == "v" || spiceLower(n) == "i")) return "A pin cannot be called " + n + " here: the program knows it as a voltage or a current. Call it " + n + "1";
            for (const char* own : { "time", "temp", "temper", "pi" })
                if (spiceLower(n) == own) return "A pin cannot be called " + n + " here: the program knows that word already";
            if (spiceLower(n) == "vdd" || spiceLower(n) == "vss") return "Leave the supply pins out: it has VCC and GND already";
            if (!seen.insert(spiceLower(n)).second) return "There are two pins " + n;
        }
    sim::McuProgram::Pins pins;
    for (const std::string& n : names[0]) pins.ins.push_back(spiceLower(n)), pins.volts.push_back(spiceLower(n) + "@v");
    for (const std::string& n : names[1]) pins.outs.push_back(spiceLower(n));
    for (const KindValue& q : k.values) {
        std::string tidy;
        if (const std::string wrong = q.text.empty() || kindTextOf(q, given).empty() ? "" : readKindWords(q, kindTextOf(q, given), tidy); !wrong.empty()) return wrong;
        if (q.text == "program") {
            const std::string code = spiceProgram(kindTextOf(q, given));
            try {
                (void) sim::McuProgram(code, pins);
            } catch (const std::exception& e) {
                std::string why = e.what();
                if (why.rfind("the program's", 0) == 0) why = "The program's" + why.substr(13);
                return why;
            }
            std::string bare;   // an output that no line sets is a mistake, mostly in its name
            for (const char c : spiceLower(code)) bare += c == ' ' ? "" : std::string(1, c);
            for (const std::string& o : pins.outs) {
                const bool set = [&] {
                    for (size_t at = 0; (at = bare.find(o + "=", at)) != std::string::npos; ++at)
                        if ((at == 0 || (std::isalnum(static_cast<unsigned char>(bare[at - 1])) == 0 && bare[at - 1] != '_')) && bare.compare(at + o.size(), 2, "==") != 0) return true;
                    return false;
                }();
                if (!set) return "\"" + q.ask + "\" does not say yet what " + *std::find_if(names[1].begin(), names[1].end(), [&](const std::string& n) { return spiceLower(n) == o; }) + " is";
            }
        }
        if (q.text == "table") {
            std::string error;
            (void) rowsOf(kindTextOf(q, given), names[0].size(), names[1].size(), error);
            if (!error.empty()) return q.ask + ": " + error;
        }
    }
    return {};
}

KindResult runTableCheck(const ComponentKind& k, const KindCheck& c, const std::string& text, const std::string& name, const std::map<std::string, GivenValue>& given, const std::map<std::string, double>& p, const RunControl& control) {
    KindResult r;
    r.key = c.key;
    try {
        const std::vector<std::vector<std::string>> names = namesOf(k, given);
        const size_t ins = names[0].size(), outs = names[1].size();
        std::string table, program, error;
        for (const KindValue& q : k.values) (q.text == "table" ? table : q.text == "program" ? program : error) = q.text == "table" || q.text == "program" ? kindTextOf(q, given) : "";
        std::vector<Row> rows = rowsOf(table, ins, outs, error);
        if (!error.empty()) throw CircuitError(error);
        const bool own = rows.empty();
        if (own) {   // every combination, when that says it all
            const std::string low = spiceLower(program);
            if (ins > 4 || low.find("rise(") != std::string::npos || low.find("fall(") != std::string::npos) throw CircuitError("enter some rows of the function table to test it with");
            for (size_t n = 0; n < (static_cast<size_t>(1) << ins); ++n) {
                Row row;
                for (size_t b = ins; b-- > 0;) row += (n >> b & 1) != 0 ? '1' : '0';
                rows.push_back(row + std::string(outs, 'x'));
            }
        }
        for (Row& row : rows)
            for (char& s : row)
                if (s == 'X') s = 'x';
        const auto number = [&](const char* key, double otherwise) { return p.count(key) != 0 ? p.at(key) : otherwise; };
        const double vs = number("vs", 5), tpd = number("tpd", 1e-8);
        const double unit = unitFactor(k.value(c.key)->unit);
        const auto all = [&](char either) { return runRows(rows, ins, outs, either, text, name, vs, tpd, c.take == "drop" ? number("io", 0) : 0, control); };
        const TableRun low = all('0');
        if (c.take != "table") {
            r.wanted = p.at(c.key) / unit;
            r.value = (c.take == "drop" ? low.drop : low.delay) / unit;
            if (c.take == "delay" && low.delay < 0) throw CircuitError("no output changes in the rows of the function table");
            r.ok = std::fabs(r.value - r.wanted) <= std::max(r.wanted * c.percent / 100, c.within);
            return r;
        }
        bool either = false;
        for (const Row& row : rows) either = either || row.substr(0, ins).find('x') != std::string::npos;
        const TableRun high = either ? all('1') : low;
        r.wanted = static_cast<double>(rows.size());
        for (size_t n = 0; n < rows.size(); ++n) {
            bool fits = true;
            for (const TableRun* t : { &low, &high })
                for (size_t o = 0; o < outs; ++o) {
                    const char want = rows[n][ins + o];
                    if (want == 'x' || t->got[n][o] == want) continue;
                    if (fits && r.detail.empty()) r.detail = "row " + std::to_string(n + 1) + ", " + shown(rows[n], ins) + ": " + names[1][o] + " is " + t->got[n][o] + " in the model";
                    fits = false;
                }
            r.value += fits ? 1 : 0;
        }
        r.ok = r.value == r.wanted;
        if (own)
            for (size_t n = 0; n < rows.size(); ++n) r.detail += (n == 0 ? "" : "\n") + shown(rows[n].substr(0, ins) + low.got[n], ins);
    } catch (const Cancelled&) {
        throw;
    } catch (const std::exception& e) {
        r.error = e.what();
    }
    return r;
}

}  // namespace ohm
