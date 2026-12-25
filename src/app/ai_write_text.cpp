// src/app/ai_write_text.cpp - ai_write.h: what an AI's answer holds and whether Melange can read it.
#include "ai_write.h"

#include "formula.h"
#include "scope_math.h"
#include "../core/sim_mcu.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace ohm {

namespace {

constexpr size_t kMostText = 4000, kMostSaid = 700, kMostBlocks = 8;

bool wordChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_'; }

std::string trimmed(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

/// No more than n bytes, not ending in half a letter.
std::string cut(std::string s, size_t n) {
    if (s.size() <= n) return s;
    while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;
    s.resize(n);
    return s + "...";
}

/// What follows a word that begins the line, in any case: "WATCH: 2 s" -> "2 s"; false when it does not begin so.
bool begins(const std::string& line, const char* word, std::string& rest) {
    const std::string w = word;
    size_t at = line.find_first_not_of(" *-");
    if (at == std::string::npos || line.size() < at + w.size() || !sameName(line.substr(at, w.size()), w)) return false;
    at += w.size();
    if (at < line.size() && wordChar(line[at])) return false;
    at = line.find_first_not_of(" :=*", at);
    rest = at == std::string::npos ? std::string() : trimmed(line.substr(at));
    return true;
}

double secondsOf(const std::string& s) {   // "2", "20 ms", "50m", "1 min"
    char* end = nullptr;
    const double v = std::strtod(s.c_str(), &end);
    while (*end == ' ') ++end;
    const std::string unit = end;
    const double k = unit.rfind("min", 0) == 0 ? 60 : unit[0] == 'm' ? 1e-3 : unit[0] == 'u' || unit.rfind("\xC2\xB5", 0) == 0 || unit.rfind("\xCE\xBC", 0) == 0 ? 1e-6 : unit[0] == 'n' ? 1e-9 : 1;
    return std::isfinite(v) && v > 0 ? std::clamp(v * k, 1e-6, 10.0) : 0;
}

/// "1M" reads as a thousandth in expressions, as "1m": hardly ever what was meant.
std::string millionProblem(const std::string& t) {
    for (size_t k = 1; k < t.size(); ++k) {
        if (t[k] != 'M' || std::isdigit(static_cast<unsigned char>(t[k - 1])) == 0 || (k + 1 < t.size() && wordChar(t[k + 1]))) continue;
        size_t from = k;
        while (from > 0 && (wordChar(t[from - 1]) || t[from - 1] == '.')) --from;
        if (std::isdigit(static_cast<unsigned char>(t[from])) != 0) return t.substr(from, k + 1 - from) + " means a thousandth here: write 1e6 or meg for a million, m for a thousandth";
    }
    return {};
}

/// On one line, without a name it is set to: "P = V(a) * 2" -> "V(a) * 2".
std::string oneValue(const std::string& text) {
    std::string t;
    for (const char c : text) t += c == '\n' || c == '\r' || c == '\t' ? ' ' : c;
    t = trimmed(t);
    while (!t.empty() && t.back() == ';') t.pop_back();
    size_t k = 0;
    while (k < t.size() && (wordChar(t[k]) || t[k] == '(' || t[k] == ')')) ++k;
    const size_t name = k;
    while (k < t.size() && t[k] == ' ') ++k;
    if (name > 0 && std::isalpha(static_cast<unsigned char>(t[0])) != 0 && k + 1 < t.size() && t[k] == '=' && t[k + 1] != '=') t.erase(0, k + 1);
    return trimmed(t);
}

/// The names in V( ) and I( ) as Melange knows them; wrong: the first it does not know.
std::string known(const std::string& t, const AiNames& names, std::string& wrong) {
    std::string out;
    for (size_t p = 0; p < t.size();) {
        const char c = static_cast<char>(std::tolower(static_cast<unsigned char>(t[p])));
        size_t open = p + 1;
        while (open < t.size() && t[open] == ' ') ++open;
        const size_t close = (c == 'v' || c == 'i') && (p == 0 || !wordChar(t[p - 1])) && open < t.size() && t[open] == '(' ? t.find(')', open) : std::string::npos;
        if (close == std::string::npos) {
            out += t[p++];
            continue;
        }
        out += c == 'v' ? "V(" : "I(";
        std::istringstream in(t.substr(open + 1, close - open - 1));
        bool first = true;
        for (std::string name; std::getline(in, name, ','); first = false) {
            name = trimmed(name);
            const std::string want = (c == 'i' ? "i:" : "") + name;
            const auto it = std::find_if(names.begin(), names.end(), [&](const auto& n) { return sameName(n.first, want); });
            if (it == names.end() && wrong.empty()) wrong = (c == 'v' ? "there is no net " : "there is no part whose current can be read by the name ") + name;
            out += (first ? "" : ",") + (it == names.end() ? name : it->second);
        }
        out += ')';
        p = close + 1;
    }
    return out;
}

}  // namespace

/// A program as its box holds it: one line, the statements apart by ';', no comments.
std::string aiWriteOneLine(const std::string& text) {
    std::string out;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        line = line.substr(0, std::min(line.find('#'), line.find("//")));
        line = trimmed(line);
        while (!line.empty() && (line.back() == ';' || line.back() == ' ')) line.pop_back();
        if (!line.empty()) out += (out.empty() ? "" : "; ") + line;
    }
    return out;
}

AiWritten aiWritten(const std::string& answer) {
    AiWritten w;
    std::istringstream in(answer.substr(0, 40000));
    bool inside = false;
    std::string block, rest;
    const auto keep = [&] {
        while (!block.empty() && std::isspace(static_cast<unsigned char>(block.back())) != 0) block.pop_back();
        while (!block.empty() && block[0] == '\n') block.erase(0, 1);
        if (begins(trimmed(block), "CANNOT", rest)) w.cannot = cut(rest, kMostSaid);   // some models fence that too
        else if (!trimmed(block).empty() && w.texts.size() < kMostBlocks) w.texts.push_back(block);
        block.clear();
    };
    for (std::string raw; std::getline(in, raw);) {
        std::string line;
        for (const char c : raw)
            if (c == '\t') line += "    ";
            else if (static_cast<unsigned char>(c) >= 32 && c != 127) line += c;
        if (trimmed(line).rfind("```", 0) == 0) {
            if (inside) keep();
            inside = !inside;
        } else if (inside) {
            block += line + "\n";
        } else if (begins(line, "CANNOT", rest)) {
            w.cannot = cut(rest, kMostSaid);
        } else if (begins(line, "WATCH", rest) && secondsOf(rest) > 0) {
            w.watch = secondsOf(rest);
        } else if (begins(line, "REPEAT", rest) && rest.size() < 8) {
            w.repeat = !sameName(rest, "no");
        } else {
            w.says += line + "\n";
        }
    }
    keep();   // the last fence may be missing
    if (w.texts.empty()) {   // `V(in) * 2` in a sentence, the longest; or nothing but the text itself
        std::string best;
        for (size_t at = w.says.find('`'); at != std::string::npos;) {
            const size_t end = w.says.find('`', at + 1);
            if (end == std::string::npos) break;
            if (end - at - 1 > best.size()) best = w.says.substr(at + 1, end - at - 1);
            at = w.says.find('`', end + 1);
        }
        if (best.empty() && w.cannot.empty() && trimmed(w.says).find('\n') == std::string::npos) best = trimmed(w.says), w.says.clear();
        if (!best.empty()) w.texts.push_back(best);
    }
    w.says = cut(trimmed(w.says), kMostSaid);
    return w;
}

std::string aiWriteProblem(AiWriteKind k, std::string& text, const AiNames& names) {
    if (text.size() > kMostText) return "it is longer than " + std::to_string(kMostText) + " letters";
    try {
        if (k == AiWriteKind::Waveform) {
            const std::vector<std::pair<double, double>> p = parsePwl(text);
            if (p.size() < 2 || !(p.back().first > 0)) return "PWL needs at least two points, and time that passes between them";
            for (const auto& [t, v] : p)
                if (!std::isfinite(t) || !std::isfinite(v)) return "PWL: a number is too large";
            for (char& c : text)
                if (c == '\n' || c == ',' || c == '(' || c == ')') c = ' ';
            text = trimmed(text);
            return {};
        }
        if (k == AiWriteKind::Program) {
            const sim::McuProgram program(text), kept(aiWriteOneLine(text));   // the second as its box holds it
            if (const std::string wrong = millionProblem(aiWriteOneLine(text)); !wrong.empty()) return wrong;
            for (int n = 1; n <= 4; ++n)
                for (const char* pin : { "out", "pwm" }) {
                    const std::string name = pin + std::to_string(n), all = "; " + aiWriteOneLine(text);
                    for (size_t at = all.find(name); at != std::string::npos; at = all.find(name, at + 1)) {
                        const size_t eq = all.find_first_not_of(' ', at + name.size());
                        if (!wordChar(all[at - 1]) && eq != std::string::npos && all[eq] == '=' && all.compare(eq, 2, "==") != 0) return {};
                    }
                }
            return "the program sets no output: out1 to out4, or pwm1 to pwm4";
        }
        text = oneValue(text);
        if (text.size() > 1000) return "it is longer than 1000 letters";
        std::string wrong;
        if (k == AiWriteKind::Formula) {
            std::vector<std::string> traces;
            for (const auto& n : names) traces.push_back(n.first);
            wrong = formulaProblem(text, traces);
        } else {
            (void)sim::Expression(text);
            const std::string with = known(text, names, wrong);
            if (wrong.empty()) text = with;
        }
        return wrong.empty() ? millionProblem(text) : wrong;
    } catch (const CircuitError& e) {
        return e.what();
    }
}

}  // namespace ohm
