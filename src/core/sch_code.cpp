// src/core/sch_code.cpp - sch_code.h: programs to begin with, from files, made to fit a chip.
#include "sch_code.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace ohm {

namespace {

std::vector<CodeSample>& all() {
    static std::vector<CodeSample> list;
    return list;
}

std::vector<CodeWord>& words() {
    static std::vector<CodeWord> list;
    return list;
}

/// "if ~ if (^) {\n}~ Does the lines ...": the blanks after the first ~ go, those before the second one stay.
void readWords(std::istream& in, std::vector<std::string>& warnings) {
    for (std::string l; std::getline(in, l);) {
        if (!l.empty() && l.back() == '\r') l.pop_back();
        const size_t a = l.find('~'), b = a == std::string::npos ? a : l.find('~', a + 1);
        if (l.empty() || l[0] == '#') continue;
        if (b == std::string::npos) {
            warnings.push_back("words.txt has a line without its two ~: " + l);
            continue;
        }
        const auto trim = [](std::string s) {
            s.erase(0, s.find_first_not_of(' ') == std::string::npos ? s.size() : s.find_first_not_of(' '));
            while (!s.empty() && s.back() == ' ') s.pop_back();
            return s;
        };
        CodeWord w{ trim(l.substr(0, a)), "", trim(l.substr(b + 1)) };
        std::string put = l.substr(a + 1, b - a - 1);
        if (!put.empty() && put[0] == ' ') put.erase(0, 1);
        for (size_t k = 0; k < put.size(); ++k)
            if (put.compare(k, 2, "\\n") == 0) w.put += '\n', ++k;
            else w.put += put[k];
        const auto same = std::find_if(words().begin(), words().end(), [&](const CodeWord& o) { return o.name == w.name; });
        if (same != words().end()) *same = std::move(w);
        else words().push_back(std::move(w));
    }
}

std::string defined(const sim::CChip& chip, const std::string& name) {
    for (const auto& [n, v] : chip.defines)
        if (n == name) return v;
    return "";
}

/// The pins a program's $words stand for: each word another one.
class Pins {
public:
    explicit Pins(const sim::CChip& c) : c_(c) {
        for (const int k : { c.tx, c.rx })
            if (k >= 0) used_.insert(k);
        const std::string led = defined(c, "LED_BUILTIN");
        if (!led.empty()) led_ = c.pinOf(std::atoi(led.c_str()));
    }
    std::string of(const std::string& word) {
        const auto free = [&](const sim::CChip::Pin& p, int k) { return p.number >= 0 && !p.reset && used_.count(k) == 0 && k != led_; };
        const int n = static_cast<int>(c_.pins.size());
        int found = -1;
        if (word == "LED") found = led_;
        for (int round = 0; round < 2 && found < 0; ++round)
            for (int k = 0; k < n && found < 0; ++k) {
                const sim::CChip::Pin& p = c_.pins[static_cast<size_t>(k)];
                if (!free(p, k)) continue;
                const bool special = round == 0 && (p.adc >= 0 || p.pwm);   // those that can more are kept when others will do
                if (word == "PWM" ? p.pwm : word == "ANALOG" ? p.adc >= 0 : word == "BUTTON" ? !p.openDrain && !special : !p.openDrain && !p.inputOnly && !special) found = k;
            }
        if (found < 0) return "";
        used_.insert(found);
        return word == "ANALOG" ? codeAnalogName(c_, found) : codePinName(c_, found);
    }
private:
    const sim::CChip& c_;
    std::set<int> used_;
    int led_ = -1;
};

}  // namespace

const std::vector<CodeSample>& codeSamples() { return all(); }
const std::vector<CodeWord>& codeWords() { return words(); }

void readCodeSamples(const std::vector<std::string>& folders, std::vector<std::string>& warnings) {
    all().clear();
    words().clear();
    std::map<std::string, std::string> libraries;
    for (const std::string& folder : folders) {
        const std::filesystem::path dir(std::u8string(folder.begin(), folder.end()));
        std::error_code ec;
        std::vector<std::filesystem::path> files;
        for (const auto& e : std::filesystem::directory_iterator(dir, ec))
            if (e.is_regular_file(ec) && e.path().extension() == ".c") files.push_back(e.path());
        std::sort(files.begin(), files.end());
        if (std::ifstream in(dir / "words.txt"); in) readWords(in, warnings);
        for (const std::filesystem::path& where : { dir / "Libraries", dir })
            for (const auto& e : std::filesystem::directory_iterator(where, ec)) {
                if (!e.is_regular_file(ec) || e.path().extension() != ".h") continue;
                std::ifstream in(e.path(), std::ios::binary);
                std::stringstream text;
                text << in.rdbuf();
                const std::u8string name = e.path().filename().u8string();
                if (in) libraries[std::string(name.begin(), name.end())] = text.str();
                else warnings.push_back("The library " + std::string(name.begin(), name.end()) + " could not be read");
            }
        for (const std::filesystem::path& f : files) {
            const std::u8string stem = f.stem().u8string();
            CodeSample s;
            s.name.assign(stem.begin(), stem.end());
            const size_t word = s.name.find_first_not_of("0123456789 -");   // "01 Blink": the number is for the order
            if (word != std::string::npos) s.name.erase(0, word);
            std::ifstream in(f, std::ios::binary);
            std::stringstream text;
            text << in.rdbuf();
            for (const char c : text.str())
                if (c != '\r') s.text += c;
            if (!in || s.text.empty()) {
                warnings.push_back("The program " + s.name + " could not be read");
                continue;
            }
            if (s.text.rfind("//", 0) == 0) {
                const size_t from = s.text.find_first_not_of("/ ");
                s.about = s.text.substr(from, s.text.find('\n') - from);
            }
            const auto same = std::find_if(all().begin(), all().end(), [&](const CodeSample& o) { return o.name == s.name; });
            if (same != all().end()) *same = std::move(s);
            else all().push_back(std::move(s));
        }
    }
    sim::setCHeaders(std::move(libraries));
}

std::string codePinName(const sim::CChip& chip, int pin) {
    const sim::CChip::Pin& p = chip.pins[static_cast<size_t>(pin)];
    const std::string number = std::to_string(p.number);
    if (defined(chip, "LED_BUILTIN") == number) return "LED_BUILTIN";
    std::string plain = p.name;
    std::replace(plain.begin(), plain.end(), '.', '_');
    for (const std::string& n : { plain, "PIN_" + (plain[0] == 'R' ? plain.substr(1) : plain) })
        if (defined(chip, n) == number) return n;
    if (chip.family == "PIC" && plain[0] == 'R')
        if (defined(chip, "PIN_" + plain.substr(1)) == number) return "PIN_" + plain.substr(1);
    return number;
}

std::string codeAnalogName(const sim::CChip& chip, int pin) {
    const int adc = chip.pins[static_cast<size_t>(pin)].adc;
    if (adc < 0) return "";
    const std::string a = "A" + std::to_string(adc);
    return !defined(chip, a).empty() ? a : chip.adcChannelFirst ? std::to_string(adc) : codePinName(chip, pin);
}

std::string fittedSample(const CodeSample& s, const sim::CChip& chip) {
    Pins pins(chip);
    std::map<std::string, std::string> known;
    std::string out;
    for (size_t k = 0; k < s.text.size();) {
        if (s.text[k] != '$') {
            out += s.text[k++];
            continue;
        }
        size_t e = k + 1;
        while (e < s.text.size() && std::isalnum(static_cast<unsigned char>(s.text[e])) != 0) ++e;
        const std::string word = s.text.substr(k + 1, e - k - 1);
        k = e;
        if (known.count(word) == 0) known[word] = pins.of(word);
        const std::string& name = known[word];
        if (name.empty()) return "";
        out += name;
    }
    return out;
}

std::string starterProgram(const Subcircuit& def) {
    const std::string code = microCode(def);
    if (code.empty()) return "";
    try {
        const sim::CChip chip = sim::readChip(code);
        for (const CodeSample& s : codeSamples())
            if (const std::string text = fittedSample(s, chip); !text.empty() && sim::compileC(text, chip).code != nullptr) return text;
    } catch (const CircuitError&) {
    }
    return "";
}

const Subcircuit* microOf(const Schematic& doc, const Component& c) {
    if (c.type != "X") return nullptr;
    std::string want = c.subckt;
    for (char& k : want) k = static_cast<char>(std::tolower(static_cast<unsigned char>(k)));
    for (const Subcircuit& s : doc.subckts)
        if (s.name == want) return microCode(s).empty() ? nullptr : &s;
    return nullptr;
}

}  // namespace ohm
