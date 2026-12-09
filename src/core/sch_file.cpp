// src/core/sch_file.cpp - the .ohm text format: one fact per line, strict on loading.
#include "sch_file.h"

#include <charconv>
#include <cmath>
#include <string>
#include <vector>

namespace ohm {

namespace {

constexpr const char* kHeader = "Melange 1";
constexpr const char* kOldHeader = "OhmBench 1";  // the same format, from before the program was renamed
constexpr int kMaxParts = 4096;
constexpr int kMaxWires = 8192;
constexpr int kMaxCoord = 1000000;

[[noreturn]] void fail(size_t line, const std::string& what) {
    throw CircuitError("line " + std::to_string(line + 1) + ": " + what);
}

/// Escapes the characters that would otherwise end or split a line.  Ids also escape blanks as
/// "\s", because a line is split at blanks before the escapes are read; titles run to the end of
/// their line and keep their blanks.
std::string escape(const std::string& t, bool spaces) {
    std::string o;
    o.reserve(t.size());
    for (char c : t) {
        switch (c) {
            case '\\': o += "\\\\"; break;
            case '\n': o += "\\n"; break;
            case '\r': o += "\\r"; break;
            case '\t': o += "\\t"; break;
            default:
                if (spaces && c == ' ') o += "\\s";
                else o += c;
        }
    }
    return o;
}

std::string unescape(const std::string& t, bool spaces, size_t line) {
    std::string o;
    o.reserve(t.size());
    for (size_t i = 0; i < t.size(); ++i) {
        if (t[i] != '\\') {
            o += t[i];
            continue;
        }
        if (i + 1 >= t.size()) fail(line, "a backslash at the end of the line");
        const char c = t[++i];
        switch (c) {
            case '\\': o += '\\'; break;
            case 'n': o += '\n'; break;
            case 'r': o += '\r'; break;
            case 't': o += '\t'; break;
            case 's':
                if (!spaces) fail(line, "an escaped blank here is not needed");
                o += ' ';
                break;
            default: fail(line, std::string("an unknown escape \\") + c);
        }
    }
    return o;
}

std::string fmtDouble(double v) {
    char buf[64];
    const std::to_chars_result r = std::to_chars(buf, buf + sizeof(buf), v);
    return std::string(buf, r.ptr);
}

double parseDouble(const std::string& tok, size_t line, const char* what) {
    double v = 0;
    const auto r = std::from_chars(tok.data(), tok.data() + tok.size(), v);
    if (tok.empty() || r.ec != std::errc{} || r.ptr != tok.data() + tok.size())
        fail(line, std::string(what) + " is not a number: " + tok);
    if (!std::isfinite(v)) fail(line, std::string(what) + " must be finite");
    return v;
}

int parseInt(const std::string& tok, size_t line, const char* what) {
    int v = 0;
    const auto r = std::from_chars(tok.data(), tok.data() + tok.size(), v);
    if (tok.empty() || r.ec != std::errc{} || r.ptr != tok.data() + tok.size())
        fail(line, std::string(what) + " is not a number: " + tok);
    if (v < -kMaxCoord || v > kMaxCoord) fail(line, std::string(what) + " is out of range");
    return v;
}

/// Blank-delimited; empty tokens are kept so that a title with doubled blanks survives, and each
/// line type checks its own field count.
std::vector<std::string> split(const std::string& line, size_t) {
    std::vector<std::string> out;
    size_t start = 0;
    for (;;) {
        const size_t sp = line.find(' ', start);
        out.push_back(line.substr(start, sp == std::string::npos ? std::string::npos : sp - start));
        if (sp == std::string::npos) break;
        start = sp + 1;
    }
    return out;
}

const char* kindName(Kind k) {
    switch (k) {
        case Kind::R: return "R";
        case Kind::C: return "C";
        case Kind::L: return "L";
        case Kind::V: return "V";
        case Kind::I: return "I";
        case Kind::D: return "D";
        case Kind::NPN: return "NPN";
        case Kind::PNP: return "PNP";
        case Kind::NMOS: return "NMOS";
        case Kind::OpAmp: return "OpAmp";
        case Kind::Switch: return "Switch";
    }
    return "part";
}

Kind kindFromName(const std::string& s, size_t line) {
    if (s == "R") return Kind::R;
    if (s == "C") return Kind::C;
    if (s == "L") return Kind::L;
    if (s == "V") return Kind::V;
    if (s == "I") return Kind::I;
    if (s == "D") return Kind::D;
    if (s == "NPN") return Kind::NPN;
    if (s == "PNP") return Kind::PNP;
    if (s == "NMOS") return Kind::NMOS;
    if (s == "OpAmp") return Kind::OpAmp;
    if (s == "Switch") return Kind::Switch;
    fail(line, "an unknown part kind: " + s);
}

const char* waveName(Wave::Type t) {
    switch (t) {
        case Wave::Type::DC: return "dc";
        case Wave::Type::Sine: return "sine";
        case Wave::Type::Square: return "square";
        case Wave::Type::Triangle: return "triangle";
    }
    return "dc";
}

Wave::Type waveFromName(const std::string& s, size_t line) {
    if (s == "dc") return Wave::Type::DC;
    if (s == "sine") return Wave::Type::Sine;
    if (s == "square") return Wave::Type::Square;
    if (s == "triangle") return Wave::Type::Triangle;
    fail(line, "an unknown waveform: " + s);
}

/// Every part line carries every field of the part, whatever the kind, so that saving and loading
/// gives back each field exactly: "part id kind x y rot value ic closed is n beta betaR vth kp
/// gain vmax vmin wave offset amplitude freq phase duty".
void savePart(std::string& out, const Part& p) {
    const Component& c = p.comp;
    out += "part " + escape(p.comp.id, true) + " ";
    out += kindName(p.comp.kind);
    out += " " + std::to_string(p.pos.x) + " " + std::to_string(p.pos.y) + " " + std::to_string(p.rot);
    out += " " + fmtDouble(c.value) + " " + fmtDouble(c.ic);
    out += c.closed ? " 1" : " 0";
    out += " " + fmtDouble(c.is) + " " + fmtDouble(c.n) + " " + fmtDouble(c.beta) + " " + fmtDouble(c.betaR);
    out += " " + fmtDouble(c.vth) + " " + fmtDouble(c.kp) + " " + fmtDouble(c.gain) + " " + fmtDouble(c.vmax) + " " +
           fmtDouble(c.vmin);
    out += " ";
    out += waveName(c.wave.type);
    out += " " + fmtDouble(c.wave.offset) + " " + fmtDouble(c.wave.amplitude);
    out += " " + fmtDouble(c.wave.freq) + " " + fmtDouble(c.wave.phaseDeg) + " " + fmtDouble(c.wave.duty);
    out += "\n";
}

}  // namespace

std::string saveSchematic(const Schematic& s) {
    std::string out = kHeader;
    out += "\ntitle " + escape(s.title, false) + "\n";
    out += "dt " + fmtDouble(s.dt) + "\n";
    out += "div " + fmtDouble(s.secondsPerDiv) + "\n";
    for (const Part& p : s.parts) {
        if (p.type == Part::Type::Ground)
            out += "ground " + escape(p.comp.id, true) + " " + std::to_string(p.pos.x) + " " + std::to_string(p.pos.y) + " " + std::to_string(p.rot) + "\n";
        else if (p.type == Part::Type::Probe)
            out += "probe " + escape(p.comp.id, true) + " " + std::to_string(p.pos.x) + " " + std::to_string(p.pos.y) + " " + std::to_string(p.rot) + "\n";
        else
            savePart(out, p);
    }
    for (const Wire& w : s.wires)
        out += "wire " + std::to_string(w.a.x) + " " + std::to_string(w.a.y) + " " + std::to_string(w.b.x) +
               " " + std::to_string(w.b.y) + "\n";
    out += "end\n";
    return out;
}

Schematic loadSchematic(const std::string& text) {
    std::vector<std::string> lines;
    size_t start = 0;
    for (;;) {
        const size_t nl = text.find('\n', start);
        std::string line = text.substr(start, nl == std::string::npos ? std::string::npos : nl - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(std::move(line));
        if (nl == std::string::npos) break;
        start = nl + 1;
    }

    Schematic s;
    bool haveTitle = false, haveDt = false, haveDiv = false, ended = false;
    size_t ln = 0;
    for (; ln < lines.size(); ++ln) {
        const std::string& line = lines[ln];
        if (line.empty()) continue;  // blank lines carry no fact
        if (!ended && ln == 0) {
            if (line != kHeader && line != kOldHeader) fail(ln, "expected the \"" + std::string(kHeader) + "\" header");
            continue;
        }
        const std::vector<std::string> t = split(line, ln);
        const std::string& key = t[0];
        if (key == "end") {
            if (t.size() != 1) fail(ln, "\"end\" takes nothing else");
            ended = true;
            continue;
        }
        if (ended) fail(ln, "the file continues after \"end\"");
        if (key == "title") {
            if (haveTitle) fail(ln, "two titles");
            const size_t sp = line.find(' ');
            s.title = sp == std::string::npos ? std::string() : unescape(line.substr(sp + 1), false, ln);
            haveTitle = true;
        } else if (key == "dt" || key == "div") {
            if (t.size() != 2) fail(ln, key + " takes exactly one number");
            double& dst = key == "dt" ? s.dt : s.secondsPerDiv;
            bool& have = key == "dt" ? haveDt : haveDiv;
            if (have) fail(ln, "two " + key + " lines");
            dst = parseDouble(t[1], ln, key.c_str());
            if (dst <= 0) fail(ln, key + " must be greater than 0");
            have = true;
        } else if (key == "ground" || key == "probe") {
            if (static_cast<int>(s.parts.size()) >= kMaxParts) fail(ln, "too many parts");
            if (t.size() != 5) fail(ln, key + " takes an id, x, y and rot");
            Part p;
            p.type = key == "ground" ? Part::Type::Ground : Part::Type::Probe;
            p.comp.id = unescape(t[1], true, ln);
            p.pos = {parseInt(t[2], ln, "x"), parseInt(t[3], ln, "y")};
            p.rot = parseInt(t[4], ln, "rot");
            if (p.rot < 0 || p.rot > 3) fail(ln, "rot must be 0 to 3");
            s.parts.push_back(std::move(p));
        } else if (key == "wire") {
            if (static_cast<int>(s.wires.size()) >= kMaxWires) fail(ln, "too many wires");
            if (t.size() != 5) fail(ln, "wire takes x1 y1 x2 y2");
            s.wires.push_back({{parseInt(t[1], ln, "x1"), parseInt(t[2], ln, "y1")},
                               {parseInt(t[3], ln, "x2"), parseInt(t[4], ln, "y2")}});
        } else if (key == "part") {
            if (static_cast<int>(s.parts.size()) >= kMaxParts) fail(ln, "too many parts");
            if (t.size() != 24) fail(ln, "a part line needs the 24 fields of savePart");
            const Kind kind = kindFromName(t[2], ln);
            Part p;
            p.type = Part::Type::Component;
            p.comp.id = unescape(t[1], true, ln);
            p.comp.kind = kind;
            p.pos = {parseInt(t[3], ln, "x"), parseInt(t[4], ln, "y")};
            p.rot = parseInt(t[5], ln, "rot");
            if (p.rot < 0 || p.rot > 3) fail(ln, "rot must be 0 to 3");
            p.comp.value = parseDouble(t[6], ln, "value");
            p.comp.ic = parseDouble(t[7], ln, "ic");
            if (t[8] == "1")
                p.comp.closed = true;
            else if (t[8] != "0")
                fail(ln, "closed must be 0 or 1");
            p.comp.is = parseDouble(t[9], ln, "is");
            p.comp.n = parseDouble(t[10], ln, "n");
            p.comp.beta = parseDouble(t[11], ln, "beta");
            p.comp.betaR = parseDouble(t[12], ln, "betaR");
            p.comp.vth = parseDouble(t[13], ln, "vth");
            p.comp.kp = parseDouble(t[14], ln, "kp");
            p.comp.gain = parseDouble(t[15], ln, "gain");
            p.comp.vmax = parseDouble(t[16], ln, "vmax");
            p.comp.vmin = parseDouble(t[17], ln, "vmin");
            p.comp.wave.type = waveFromName(t[18], ln);
            p.comp.wave.offset = parseDouble(t[19], ln, "offset");
            p.comp.wave.amplitude = parseDouble(t[20], ln, "amplitude");
            p.comp.wave.freq = parseDouble(t[21], ln, "freq");
            p.comp.wave.phaseDeg = parseDouble(t[22], ln, "phase");
            p.comp.wave.duty = parseDouble(t[23], ln, "duty");
            s.parts.push_back(std::move(p));
        } else {
            fail(ln, "an unknown line: " + line);
        }
    }
    if (!ended) fail(lines.empty() ? 0 : lines.size() - 1, "the file ends before \"end\"");
    if (!haveTitle) fail(0, "the file has no title line");
    if (!haveDt) fail(0, "the file has no dt line");
    if (!haveDiv) fail(0, "the file has no div line");
    return s;
}

}  // namespace ohm