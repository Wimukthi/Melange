// src/app/ai_ask_talk.cpp - ai_ask.h: what is sent for a question, and what is made of the answer's text.
#include "ai_ask.h"

#include "app.h"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace ohm {

namespace {

std::string trimmed(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

/// How long the character at `at` is; 0: not UTF-8.
size_t runeAt(const std::string& s, size_t at, unsigned& code) {
    const auto byte = [&](size_t k) { return k < s.size() ? static_cast<unsigned char>(s[k]) : 0u; };
    const unsigned c = byte(at);
    const size_t n = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;
    if (n == 0) return 0;
    code = n == 1 ? c : c & (0x7Fu >> n);
    for (size_t k = 1; k < n; ++k) {
        if ((byte(at + k) & 0xC0) != 0x80) return 0;
        code = code << 6 | (byte(at + k) & 0x3F);
    }
    if ((n == 3 && (code < 0x800 || (code >= 0xD800 && code < 0xE000))) || (n == 4 && (code < 0x10000 || code > 0x10FFFF))) return 0;
    return n;
}

std::string turnOf(App& a, const AiAskRound& r, const std::string* before) {
    const char* section = before == nullptr ? "first" : *before != r.circuit ? "changed" : "next";
    const std::string selected = r.selected.empty() ? std::string() : trimmed(aiWords(a, "ask", "selected", { { "PARTS", r.selected } }));
    return aiWords(a, "ask", section, { { "CIRCUIT", r.circuit }, { "NOW", r.now }, { "SELECTED", selected }, { "QUESTION", r.question } });
}

}  // namespace

void askCircuit(App& a, std::string& circuit, std::string& now) {
    circuit = aiCircuit(a);
    now.clear();
    size_t cut = std::string::npos;
    for (const char* head : { "\nLive run: ", "\nIt cannot run: " })   // where the readings begin (ai_words.cpp)
        if (const size_t at = circuit.rfind(head); at != std::string::npos && (cut == std::string::npos || at > cut)) cut = at;
    if (cut == std::string::npos) return;
    now = circuit.substr(cut + 1);
    circuit.resize(cut + 1);
}

std::vector<std::string> askTurns(App& a, const std::vector<AiAskRound>& rounds, const AiAskRound& next) {
    size_t from = rounds.size() - std::min(rounds.size(), kAskRounds - 1);
    for (;; ++from) {
        std::vector<std::string> out;
        const std::string* before = nullptr;
        size_t letters = 0;
        for (size_t k = from; k <= rounds.size(); ++k) {
            const AiAskRound& r = k < rounds.size() ? rounds[k] : next;
            out.push_back(turnOf(a, r, before));
            if (out.back().empty()) return {};
            letters += out.back().size() + r.answer.size();
            before = &r.circuit;
            if (k < rounds.size()) out.push_back(r.answer);
        }
        if (letters <= kAskLetters || from >= rounds.size()) return out;
    }
}

std::string askClean(const std::string& text, size_t most) {
    std::string out;
    for (size_t at = 0; at < text.size();) {
        unsigned c = 0;
        const size_t n = runeAt(text, at, c);
        if (n == 0) {
            ++at;
            continue;
        }
        if (out.size() + n > most) return trimmed(out) + "\n(The rest is left out: it was too long.)";
        const bool turns = (c >= 0x202A && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069) || c == 0xFEFF;
        if (c == '\t') out += ' ';
        else if (c == '\n' || (c >= 0x20 && !(c >= 0x7F && c < 0xA0) && !turns)) out.append(text, at, n);
        at += n;
    }
    return trimmed(out);
}

std::string askBroken(const std::string& text) {
    std::string out;
    int run = 0;
    for (const char c : text) {
        if ((static_cast<unsigned char>(c) & 0xC0) != 0x80) {   // a letter begins
            run = c == ' ' || c == '\n' ? 0 : run + 1;
            if (run > 30) out += ' ', run = 1;
        }
        out += c;
    }
    return out;
}

std::vector<std::string> askParts(const Editor& e, const std::string& text) {
    std::vector<std::string> out;
    const auto word = [&](size_t k) { return k < text.size() && (std::isalnum(static_cast<unsigned char>(text[k])) || text[k] == '_' || text[k] == '.'); };
    for (size_t at = 0; at < text.size() && out.size() < 12;) {
        size_t end = at;
        while (word(end)) ++end;
        std::string id = text.substr(at, end - at);
        at = end + 1;
        while (!id.empty() && id.back() == '.') id.pop_back();   // the end of a sentence
        for (bool found = false; !found && id.size() >= 2 && id.size() <= 60 && !std::isdigit(static_cast<unsigned char>(id[0]));) {
            std::vector<std::string> ids(1);
            for (const char c : id) {
                if (c == '.') ids.emplace_back();
                else ids.back() += c;
            }
            found = e.locate(ids);
            if (found && std::find(out.begin(), out.end(), id) == out.end()) out.push_back(id);
            const size_t dot = id.rfind('.');   // a net's name, "Q1.0": the part before the dot
            id.resize(dot == std::string::npos ? 0 : dot);
        }
    }
    return out;
}

std::string askDescription(const std::string& answer) {
    std::istringstream in(aiProse(answer));
    std::string all;
    for (std::string line; std::getline(in, line);) {
        line = trimmed(line);
        while (!line.empty() && (line[0] == '#' || line[0] == '>' || line[0] == ' ' || line.rfind("- ", 0) == 0 || line.rfind("* ", 0) == 0)) line.erase(0, 1);
        if (!line.empty()) all += (all.empty() ? "" : " ") + line;
    }
    std::string plain;
    for (size_t k = 0; k < all.size(); ++k)
        if (all.compare(k, 2, "**") == 0) ++k;
        else if (all[k] != '`') plain += all[k];
    constexpr size_t kMost = 400;
    if (plain.size() <= kMost) return plain;
    size_t end = 0;   // after the last whole sentence that fits
    for (size_t k = 0; k + 1 < kMost; ++k)
        if ((plain[k] == '.' || plain[k] == '!' || plain[k] == '?') && plain[k + 1] == ' ') end = k + 1;
    if (end >= 60) return plain.substr(0, end);
    end = plain.rfind(' ', kMost);
    if (end == std::string::npos || end < 60) {
        end = kMost;
        while (end > 0 && (static_cast<unsigned char>(plain[end]) & 0xC0) == 0x80) --end;
    }
    return plain.substr(0, end) + "\xE2\x80\xA6";
}

std::string askList(const std::vector<std::string>& ids) {
    std::string out;
    for (size_t k = 0; k < ids.size(); ++k) out += (k == 0 ? "" : k + 1 == ids.size() ? " and " : ", ") + ids[k];
    return out;
}

std::vector<std::string> askTrial(const AiTrial& before, const AiTrial& after) {
    std::vector<std::string> out;
    if (!after.error.empty()) return { "Melange tried them, and the circuit cannot run then: " + after.error };
    int same = 0;
    for (const AiReading& r : after.readings) {
        const std::string then = aiReadingText(r);
        std::string now;
        for (const AiReading& b : before.readings)
            if (b.probe == r.probe && b.of == r.of) now = aiReadingText(b);
        if (now == then) ++same;
        else if (out.size() < 8) {
            if (!now.empty()) out.push_back("Now " + now);
            out.push_back("Then " + then);
        }
    }
    if (out.empty() && same > 0) out.push_back("Melange tried them: the probes read the same as now.");
    else if (!out.empty()) out.insert(out.begin(), "Melange tried them, from the start:");
    else out.push_back("Melange tried them: it runs. A probe would show what they do.");
    for (const std::string& w : after.warnings)
        if (out.size() < 12 && std::find(before.warnings.begin(), before.warnings.end(), w) == before.warnings.end()) out.push_back("New problem: " + w);
    return out;
}

std::string askCopy(const std::vector<AiAskRound>& rounds, const std::string& title) {
    std::string out = "A talk with an AI about " + (title.empty() ? std::string("a circuit") : "the circuit \"" + title + "\"") + " in Melange\n";
    for (const AiAskRound& r : rounds) out += "\nQuestion: " + r.question + "\n\n" + r.answer + "\n";
    return out;
}

}  // namespace ohm
