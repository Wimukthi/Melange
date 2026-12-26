// src/app/code_book.cpp - code_editor.h: the colours of a program's words, and what is known of each: the language's
// (lib/Code/words.txt says what they do), the library's functions, the chip's pins and registers, and the program's own.
#include <algorithm>
#include <cctype>
#include <set>
#include <sstream>

#include "code_editor.h"

namespace ohm {

namespace {

bool isStart(char c) { return std::isalpha(static_cast<unsigned char>(c)) != 0 || c == '_'; }
bool isWord(char c) { return isStart(c) || std::isdigit(static_cast<unsigned char>(c)) != 0; }
std::string low(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

const std::set<std::string>& types() {
    static const std::set<std::string> t = { "int", "long", "short", "char", "float", "double", "bool", "byte", "void", "unsigned", "signed", "word", "String", "size_t",
                                             "uint8_t", "int8_t", "uint16_t", "int16_t", "uint32_t", "int32_t", "uint64_t", "int64_t", "boolean", "uint" };
    return t;
}

const char* does(sim::CChip::Register::Does d) {
    using Does = sim::CChip::Register::Does;
    switch (d) {
        case Does::Out: return "Port register: the levels that the pins drive";
        case Does::Dir: return "Port register: a 1 makes the pin an output";
        case Does::DirInv: return "Port register: a 0 makes the pin an output, a 1 an input";
        case Does::DirSet: return "Port register: writing a 1 makes the pin an output";
        case Does::DirClear: return "Port register: writing a 1 makes the pin an input";
        case Does::In: return "Port register: the levels at the pins";
        case Does::Set: return "Port register: writing a 1 makes the pin high";
        case Does::Clear: return "Port register: writing a 1 makes the pin low";
        case Does::Toggle: return "Port register: writing a 1 turns the pin over";
        case Does::PullUp: return "Port register: a 1 switches the pin's pull-up on";
        case Does::SetClear: return "Port register: the low 16 bits make pins high, the high 16 bits make them low";
        case Does::Pull: return "Port register: a 1 switches a pull resistor on, up or down as the output register says";
        case Does::Mode2: return "Port register: two bits for each pin, 0 input, 1 output, 2 PWM, 3 analog";
        case Does::Pull2: return "Port register: two bits for each pin, 1 pull-up, 2 pull-down";
        case Does::Mode4: return "Port register: four bits for each pin; 0010 is an output, 0100 an input, 1000 one with a pull";
        case Does::Plain: break;
    }
    return "A register that keeps what is written to it, and does nothing else here";
}

}  // namespace

std::string codeOwner(const std::string& line, int column) {
    const size_t at = static_cast<size_t>(std::max(column, 0));
    if (at < 2 || at > line.size() || line[at - 1] != '.' || !(isWord(line[at - 2]) || line[at - 2] == ']' || line[at - 2] == ')')) return {};
    if (at >= 7 && line.compare(at - 7, 7, "Serial.") == 0) return "Serial.";
    size_t from = at - 1;
    while (from > 0 && isWord(line[from - 1])) --from;
    return std::isdigit(static_cast<unsigned char>(line[from])) != 0 ? std::string() : "String.";
}

/// What a library has, from its lines: "  void write(int angle) {" in a class, "char* itoa(...) {" outside of one.
void CodeBook::library(const std::string& file, const std::string& text) {
    std::vector<CodeHint>& out = libraries_[file];
    std::istringstream lines(text);
    std::string l, type;
    for (bool open = true; std::getline(lines, l);) {
        if (l.rfind("class ", 0) == 0) {
            type = l.substr(6, l.find_first_of(" {:", 6) - 6), open = false;
            out.push_back({ type, "", "From " + file, "", CodeKind::Own });
        } else if (l.rfind("public:", 0) == 0) {
            open = true;
        } else if (l.rfind("};", 0) == 0) {
            type.clear(), open = true;
        }
        const size_t in = type.empty() ? 0 : 2, bracket = l.find('('), end = bracket == std::string::npos ? bracket : l.find(')', bracket);
        if (!open || end == std::string::npos || l.size() <= in || l.compare(0, in, "  ", in) != 0 || !isStart(l[in]) || l.find('{', end) == std::string::npos || l.find('=') < bracket) continue;
        size_t from = bracket;
        while (from > 0 && isWord(l[from - 1])) --from;
        std::string name = l.substr(from, bracket - from);
        if (from == in && !type.empty()) {   // its constructor
            for (CodeHint& h : out)
                if (h.name == type && h.shape.empty()) h.shape = type + " name" + l.substr(bracket, end - bracket + 1), h.about = "From " + file + ": " + h.shape;
            continue;
        }
        if (name.rfind("Serial_", 0) == 0) name[6] = '.';
        else if (name.find('_') != std::string::npos) continue;   // for its own use
        out.push_back({ name, name + l.substr(bracket, end - bracket + 1), type.empty() ? "From Arduino's core" : "Of a " + type, name + (end == bracket + 1 ? "()" : "(^)"), type.empty() ? CodeKind::Function : CodeKind::Own });
    }
    for (CodeHint& h : out)
        if (h.shape.empty() && h.about == "From " + file) h.about += ": " + h.name + " name;";
}

CodeBook::CodeBook(const sim::CChip& chip) {
    for (const auto& [file, text] : sim::cHeaders()) library(file, text);
    const auto add = [&](CodeHint h) {
        if (at_.emplace(h.name, all_.size()).second) all_.push_back(std::move(h));
    };
    for (int k = 0; k < static_cast<int>(sim::CLib::count); ++k) {
        const sim::CLibrary& f = sim::cLibrary(static_cast<sim::CLib>(k));
        CodeHint h{ f.name, f.shape, f.help, "", CodeKind::Function };
        if (h.shape.rfind("Serial.", 0) == 0) h.name = "Serial." + h.name;
        if (h.shape.rfind("text", 0) == 0 && h.shape.size() > 4 && (h.shape[4] == '.' || h.shape[4] == ' ')) {   // what a String can do
            if (h.shape[4] == ' ') continue;
            h.name = "String." + h.name;
        }
        h.put = (h.name.rfind("String.", 0) == 0 ? h.name.substr(7) : h.name) + (f.args[0] == '\0' ? "()" : "(^)");
        const bool says = h.name.rfind("Serial.pr", 0) == 0 || h.name == "Serial.write" || h.name == "printf";   // nobody uses their result
        if (f.result == 'v' || says) h.put += ";";
        add(h);
    }
    for (const CodeWord& w : codeWords()) {
        const bool fn = w.put.find('(') != std::string::npos && w.name != "if" && w.name != "for" && w.name != "while" && w.name != "switch" && w.name != "sizeof" && w.name != "do";
        const auto& words = sim::cWords();
        const CodeKind kind = types().count(w.name) != 0 ? CodeKind::Type : std::find(words.begin(), words.end(), w.name) != words.end() ? CodeKind::Word : fn ? CodeKind::Function : CodeKind::Known;
        add({ w.name, "", w.about, w.put, kind });
    }
    for (const std::string& w : sim::cWords()) add({ w, "", "A word of the language C", "", types().count(w) != 0 ? CodeKind::Type : CodeKind::Word });
    for (const std::string& w : types()) add({ w, "", "A type of number", "", CodeKind::Type });
    for (const std::string& w : sim::cKnownNames()) add({ w, "", "Known to every program", "", CodeKind::Known });
    for (const auto& [name, k] : chip.registerAt) {
        const sim::CChip::Register& r = chip.registers[static_cast<size_t>(k)];
        std::string about = r.bit >= 0 ? "One bit of a port register" : does(r.does);
        if (r.bit < 0 && r.does != sim::CChip::Register::Does::Plain) {   // its pins, the lowest bit first
            about += ". Bit 0 up:";
            for (const int p : r.pins) about += p < 0 ? " -" : " " + chip.pins[static_cast<size_t>(p)].name;
        }
        add({ name, "", about, "", CodeKind::Register });
    }
    for (const auto& [name, value] : chip.defines) {
        std::string about = "Stands for " + value;
        for (const sim::CChip::Pin& p : chip.pins)
            if (value == std::to_string(p.number) && (name[0] == 'A' || name == "LED_BUILTIN" || low(name).find(low(p.name.substr(0, 2))) != std::string::npos)) about += ": pin " + p.name;
        add({ name, "", about, "", CodeKind::Known });
    }
}

const CodeHint* CodeBook::find(const std::string& name) const {
    const auto it = at_.find(name);
    return it == at_.end() ? nullptr : &all_[it->second];
}

CodeKind CodeBook::kindOf(const std::string& word) const {
    const CodeHint* h = find(word);
    return h == nullptr ? CodeKind::Plain : h->kind;
}

std::vector<CodeRun> CodeBook::colours(const std::string& l, bool& inComment) const {
    std::vector<CodeRun> out;
    const int n = static_cast<int>(l.size());
    const auto at = [&](int k) { return k < n ? l[static_cast<size_t>(k)] : '\0'; };
    const auto run = [&](int from, int to, CodeKind kind) { out.push_back({ from, to, kind }); };
    int k = 0;
    if (inComment) {
        const size_t end = l.find("*/");
        k = end == std::string::npos ? n : static_cast<int>(end) + 2;
        inComment = end == std::string::npos;
        run(0, k, CodeKind::Comment);
    }
    const size_t first = l.find_first_not_of(' ');
    while (k < n) {
        const int from = k;
        const char c = at(k);
        if (c == '/' && at(k + 1) == '/') {
            run(from, k = n, CodeKind::Comment);
        } else if (c == '/' && at(k + 1) == '*') {
            const size_t end = l.find("*/", static_cast<size_t>(k) + 2);
            k = end == std::string::npos ? n : static_cast<int>(end) + 2;
            inComment = end == std::string::npos;
            run(from, k, CodeKind::Comment);
        } else if (c == '"' || c == '\'') {
            for (++k; k < n && at(k) != c; ++k)
                if (at(k) == '\\') ++k;
            run(from, k = std::min(k + 1, n), CodeKind::Text);
        } else if (c == '#' && static_cast<size_t>(k) == first) {
            for (++k; at(k) == ' ' || isWord(at(k)); ++k)
                if (isWord(at(k)) && at(k + 1) == ' ') {
                    ++k;
                    break;
                }
            run(from, k, CodeKind::Directive);
            if (l.compare(static_cast<size_t>(from), static_cast<size_t>(k - from), "#include") == 0) {
                const size_t slash = l.find("//", static_cast<size_t>(k));
                run(k, slash == std::string::npos ? n : static_cast<int>(slash), CodeKind::Text);
                k = out.back().to;
            }
        } else if (std::isdigit(static_cast<unsigned char>(c)) != 0 || (c == '.' && std::isdigit(static_cast<unsigned char>(at(k + 1))) != 0)) {
            while (isWord(at(k)) || at(k) == '.' || ((at(k) == '+' || at(k) == '-') && (at(k - 1) == 'e' || at(k - 1) == 'E') && at(from + 1) != 'x')) ++k;
            run(from, k, CodeKind::Number);
        } else if (isStart(c)) {
            while (isWord(at(k))) ++k;
            const std::string w = l.substr(static_cast<size_t>(from), static_cast<size_t>(k - from));
            CodeKind kind = kindOf(w);
            if (const std::string owner = codeOwner(l, from); !owner.empty() && at(k) == '(' && kindOf(owner + w) != CodeKind::Plain) kind = kindOf(owner + w);
            else if (owner == "String.") kind = CodeKind::Plain;
            if (kind == CodeKind::Plain && at(k) == '(') kind = CodeKind::Own;   // a function of the program
            if (kind == CodeKind::Plain && at(k) == '-' && at(k + 1) == '>') kind = kindOf(w + "->ODR") == CodeKind::Plain ? kind : CodeKind::Register;
            run(from, k, kind);
        } else {
            ++k;
            if (from > 0 && !out.empty() && out.back().kind == CodeKind::Plain && out.back().to == from && !isWord(at(from - 1))) out.back().to = k;
            else run(from, k, CodeKind::Plain);
        }
    }
    return out;
}

std::vector<CodeHint> CodeBook::matches(const std::string& begun, const CodeText& text, CodePos at) const {
    std::vector<CodeHint> first, later;
    std::set<std::string> have;
    const size_t dot = begun.find('.');
    const bool member = dot != std::string::npos;   // after a dot only what can stand there: its functions, and the program's own names
    const std::string want = low(begun), after = member ? want.substr(dot + 1) : want;
    const auto offer = [&](const CodeHint& h) {
        const std::string n = low(h.name);
        const bool of = n.rfind("string.", 0) == 0;
        if (member ? n.rfind(want.substr(0, dot + 1), 0) != 0 && (want[1] == 'e' || h.kind != CodeKind::Own) : of) return;
        if (member && h.kind == CodeKind::Own) {
            if (n.rfind(after, 0) == 0 && have.insert(h.name).second) first.push_back(h);
            return;
        }
        if (h.name == begun || !have.insert(h.name).second) return;
        if (n.rfind(want, 0) == 0) first.push_back(h);
        else if (want.size() > 2 && n.find(want) != std::string::npos) later.push_back(h);
    };
    bool comment = false;
    for (int k = 0; k < text.count(); ++k) {   // the program's own names, and what the comment beside them says
        const std::string& l = text.line(k);
        const size_t slash = l.find("//");
        for (const CodeRun& r : colours(l, comment)) {
            if (r.kind != CodeKind::Plain && r.kind != CodeKind::Own) continue;
            const std::string w = l.substr(static_cast<size_t>(r.from), static_cast<size_t>(r.to - r.from));
            if (!isStart(w[0]) || (k == at.line && r.from <= at.col && r.to >= at.col)) continue;
            std::string about = slash == std::string::npos ? "" : l.substr(l.find_first_not_of("/ ", slash) == std::string::npos ? l.size() : l.find_first_not_of("/ ", slash));
            offer({ w, "", about.empty() ? "In your program, line " + std::to_string(k + 1) : about, r.kind == CodeKind::Own ? w + "(^)" : "", CodeKind::Own });
        }
    }
    for (const auto& [file, hints] : libraries_) {   // of the libraries it includes
        bool here = file == "Arduino.h";
        for (int k = 0; k < text.count() && !here; ++k) here = text.line(k).find("#include") != std::string::npos && text.line(k).find(file) != std::string::npos;
        if (!here) continue;
        for (const CodeHint& h : hints)
            if (member || h.about.rfind("Of a ", 0) != 0) offer(h);
    }
    for (const CodeHint& h : all_) offer(h);
    const auto shorter = [](const CodeHint& a, const CodeHint& b) { return a.name.size() < b.name.size(); };
    std::stable_sort(first.begin(), first.end(), shorter);
    std::stable_sort(later.begin(), later.end(), shorter);
    first.insert(first.end(), later.begin(), later.end());
    return first;
}

bool codeInComment(const CodeText& text, int line) {
    bool in = false;
    for (int k = 0; k < line; ++k) {
        const std::string& l = text.line(k);
        char quote = '\0';
        for (size_t i = 0; i < l.size(); ++i) {
            const char c = l[i], next = i + 1 < l.size() ? l[i + 1] : '\0';
            if (in ? c == '*' && next == '/' : quote == '\0' && c == '/' && next == '*') in = !in, ++i;
            else if (in) continue;
            else if (quote != '\0' && c == '\\') ++i;
            else if (c == quote) quote = '\0';
            else if (quote == '\0' && (c == '"' || c == '\'')) quote = c;
            else if (quote == '\0' && c == '/' && next == '/') break;
        }
    }
    return in;
}

std::string codeCallAt(const CodeText& text, CodePos p, int& value) {
    const std::string& l = text.line(p.line);
    int depth = 0;
    value = 0;
    char quote = '\0';
    std::vector<int> open;           // where each bracket still open is; the values before it in `counts`
    std::vector<int> counts;
    for (int k = 0; k < p.col; ++k) {
        const char c = l[static_cast<size_t>(k)];
        if (quote != '\0') {
            if (c == '\\') ++k;
            else if (c == quote) quote = '\0';
        } else if (c == '"' || c == '\'') {
            quote = c;
        } else if (c == '/' && k + 1 < p.col && l[static_cast<size_t>(k) + 1] == '/') {
            return "";
        } else if (c == '(') {
            open.push_back(k), counts.push_back(0), ++depth;
        } else if (c == ')' && depth > 0) {
            open.pop_back(), counts.pop_back(), --depth;
        } else if (c == ',' && depth > 0) {
            ++counts.back();
        }
    }
    if (depth == 0) return "";
    int b = open.back(), a = b;
    while (a > 0 && (isWord(l[static_cast<size_t>(a) - 1]) || l[static_cast<size_t>(a) - 1] == '.')) --a;
    value = counts.back();
    return l.substr(static_cast<size_t>(a), static_cast<size_t>(b - a));
}

}  // namespace ohm
