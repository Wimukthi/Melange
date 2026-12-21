// src/core/sim_spice_elements.cpp - the element lines of the SPICE reader: R C L V I D Q M.  The
// D, Q and M parts only record the model they name; the model is resolved when the deck is
// finished, so that the order of the lines does not matter.
#include "sim_spice.h"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace ohm {

void spiceElement(SpiceDeckBuilder& b, const std::vector<std::string>& tokens, int line) {
    const std::string id = tokens[0];
    const char letter = id[0];
    switch (letter) {
        case 'r':
        case 'c':
        case 'l': {
            if (tokens.size() < 4) b.fail(line, id + ": too few nodes");
            Component comp;
            comp.id = id;
            comp.type = letter == 'r' ? "R" : letter == 'c' ? "C" : "L";
            comp.nodes = { tokens[1], tokens[2] };
            const size_t named = letter == 'r' && tokens.size() > 4 && std::isalpha(static_cast<unsigned char>(tokens[3][0])) && tokens[4].find('=') == std::string::npos ? 1 : 0;   // R1 a b MODEL 1k
            comp.set("value", b.number(tokens[3 + named], line, id));
            for (size_t k = 4 + named; k < tokens.size(); ++k) {   // ic= (C, L), tc1= tc2= or tc=a[,b]
                const std::string& t = tokens[k];
                const size_t eq = t.find('=');
                const std::string key = t.substr(0, eq == std::string::npos ? 0 : eq), value = eq == std::string::npos ? "" : t.substr(eq + 1);
                if ((key == "ic" && letter != 'r') || key == "tc1" || key == "tc2") {
                    comp.set(key, b.number(value, line, id));
                } else if (letter == 'r' && (key == "noisy" || key == "noise" || key == "noiseless" || b.resistorModels.count(t) != 0)) {
                    continue;
                } else if (key == "tc") {
                    const size_t comma = value.find(',');
                    comp.set("tc1", b.number(value.substr(0, comma), line, id));
                    if (comma != std::string::npos) comp.set("tc2", b.number(value.substr(comma + 1), line, id));
                } else {
                    b.fail(line, id + ": " + t + " is not supported yet");
                }
            }
            b.addComponent(std::move(comp), line);
            break;
        }
        case 'v':
        case 'i': {
            if (tokens.size() < 4) b.fail(line, id + ": too few nodes");
            // AC mag [phase] may stand before the wave: it goes to the end.
            const auto ac = std::find(tokens.begin() + 3, tokens.end(), "ac");
            const auto wave = std::find_if(ac, tokens.end(), [](const std::string& t) { return t.find('(') != std::string::npos || t == "pwl" || t == "dc"; });
            if (wave != tokens.end()) {
                std::vector<std::string> turned(tokens.begin(), ac);
                turned.insert(turned.end(), wave, tokens.end());
                turned.insert(turned.end(), ac, wave);
                return spiceElement(b, turned, line);
            }
            Component comp;
            comp.id = id;
            comp.type = letter == 'v' ? "V" : "I";
            comp.nodes = { tokens[1], tokens[2] };
            Wave w;
            bool haveDc = false;
            double dcValue = 0;
            size_t k = 3;
            if (k < tokens.size() && tokens[k] == "dc") {
                if (k + 1 >= tokens.size()) b.fail(line, id + ": DC needs a value");
                dcValue = b.number(tokens[k + 1], line, id);
                w.type = Wave::Type::DC;
                w.offset = dcValue;
                haveDc = true;
                k += 2;
            }
            bool sineSeen = false;
            if (k < tokens.size() && spiceStartsWith(tokens[k], "sin(")) {
                std::vector<std::string> inside;
                if (!spiceParenContents(tokens[k], inside)) b.fail(line, id + ": " + tokens[k] + " is not a number");
                if (inside.size() < 3) b.fail(line, id + ": SIN needs vo, va and freq");
                w.type = Wave::Type::Sine;
                w.offset = b.number(inside[0], line, id);
                w.amplitude = b.number(inside[1], line, id);
                w.freq = b.number(inside[2], line, id);
                if (inside.size() > 3) w.td = b.number(inside[3], line, id);
                if (inside.size() > 4) w.theta = b.number(inside[4], line, id);
                if (w.td < 0) b.fail(line, id + ": the sine's delay must not be negative");
                if (inside.size() > 5) w.phaseDeg = b.number(inside[5], line, id);
                sineSeen = true;
                ++k;
            } else if (k < tokens.size() && (spiceStartsWith(tokens[k], "pulse(") || spiceStartsWith(tokens[k], "pwl("))) {
                const bool pulse = tokens[k][1] == 'u';
                std::vector<std::string> inside;
                if (!spiceParenContents(tokens[k], inside)) b.fail(line, id + ": " + tokens[k] + " is not closed");
                std::vector<double> v;
                for (const std::string& word : inside) v.push_back(b.number(word, line, id));
                ++k;
                bool repeats = false;
                double td = 0;
                for (; !pulse && k < tokens.size() && (spiceStartsWith(tokens[k], "r=") || spiceStartsWith(tokens[k], "td=")); ++k) {
                    const double x = b.number(tokens[k].substr(tokens[k].find('=') + 1), line, id);
                    if (tokens[k][0] == 'r') {
                        if (x != 0) b.fail(line, id + ": a PWL repeats only from its start (R=0)");
                        repeats = true;
                    } else {
                        td = x;
                    }
                }
                if (pulse && (v.size() < 2 || v.size() > 7)) b.fail(line, id + ": PULSE needs v1 v2 [td tr tf pw per]");
                if (!pulse && td == 0 && spiceWaveOf(false, v, repeats, w)) {
                    // exactly a repeating triangle: kept as one
                } else if (pulse && spiceWaveOf(true, v, false, w)) {
                    // exactly a square wave
                } else if (pulse) {
                    w.type = Wave::Type::Pulse;
                    w.v1 = v[0];
                    w.v2 = v[1];
                    w.td = v.size() > 2 ? v[2] : 0.0;
                    // what is left out or 0 is ngspice's default: TR TF the .tran step, PW PER its stop time (finish())
                    w.tr = v.size() > 3 ? v[3] : 0.0;
                    w.tf = v.size() > 4 ? v[4] : 0.0;
                    w.pw = v.size() > 5 ? v[5] : -1.0;
                    w.per = v.size() > 6 ? v[6] : -1.0;
                    if (w.td < 0 || w.tr < 0 || w.tf < 0) b.fail(line, id + ": a pulse's times must not be negative");
                    b.pulseDefaults.push_back(b.deck.circuit.components.size());
                } else {
                    w.type = Wave::Type::Pwl;
                    try {
                        w.points = parsePwl(spiceJoin(inside, 0));
                    } catch (const CircuitError& e) {
                        b.fail(line, id + ": " + e.what());
                    }
                    w.repeat = repeats;
                    w.td = td;
                }
                sineSeen = true;
            } else if (k + 1 < tokens.size() && tokens[k] == "pwl" && spiceStartsWith(tokens[k + 1], "file=")) {   // LTspice: PWL FILE=name
                const std::string file = spiceResolve(tokens[k + 1].substr(5), b.dir);
                std::ifstream in(file, std::ios::binary);
                if (!in) b.fail(line, id + ": cannot read the PWL file " + file);
                std::stringstream text;
                text << in.rdbuf();
                w.type = Wave::Type::Pwl;
                try {
                    w.points = parsePwl(text.str());
                } catch (const CircuitError& e) {
                    b.fail(line, id + ": " + file + ": " + e.what());
                }
                k += 2;
                sineSeen = true;
            }
            if (!sineSeen && !haveDc && (k >= tokens.size() || tokens[k] == "ac")) {   // no value: DC 0, as ngspice
                w.type = Wave::Type::DC;
                w.offset = 0;
            } else if (!sineSeen && !haveDc) {
                if (tokens[k].find('(') != std::string::npos)
                    b.fail(line, id + ": " + tokens[k] + " is not supported yet");
                w.type = Wave::Type::DC;
                w.offset = b.number(tokens[k], line, id);
                ++k;
            }
            if (haveDc && sineSeen && w.type == Wave::Type::Sine && w.offset != dcValue)
                b.fail(line, id + ": the DC value is unlike the sine's offset");
            if (k < tokens.size()) {
                if (tokens[k] != "ac") b.fail(line, id + ": " + tokens[k] + " is not supported yet");
                ++k;
                if (k >= tokens.size()) b.fail(line, id + ": AC needs a magnitude");
                (void)b.number(tokens[k], line, id);  // the excitation is always 1 (analysis.h)
                ++k;
                if (k < tokens.size()) {
                    if (b.number(tokens[k], line, id) != 0) b.fail(line, id + ": the AC phase must be 0");
                    ++k;
                }
                if (!b.acSource.empty() && b.acSource != id) b.fail(line, id + ": only one source may have AC");
                b.acSource = id;
            }
            if (k != tokens.size()) b.fail(line, id + ": " + tokens[k] + " is not supported yet");
            comp.setWave(w);
            b.addComponent(std::move(comp), line);
            break;
        }
        case 'd': {
            const bool area = tokens.size() == 5 && spiceStartsWith(tokens[4], "area=");
            if (tokens.size() != 4 && !area)
                b.fail(line, tokens.size() < 4 ? id + ": too few nodes" : id + ": too many tokens");
            Component comp;
            comp.id = id;
            comp.type = "D";
            comp.nodes = { tokens[1], tokens[2] };
            const size_t index = b.addComponent(std::move(comp), line);
            b.pending.push_back({ index, 'd', tokens[3], line, {} });
            if (area) b.pending.back().inst.emplace_back("area", b.number(tokens[4].substr(5), line, id));
            break;
        }
        case 'q': {
            if (tokens.size() < 5) b.fail(line, id + ": too few nodes");
            const bool area = tokens.size() == 6 && spiceStartsWith(tokens[5], "area=");
            if (tokens.size() > 5 && !area) b.fail(line, id + ": a substrate node is not supported yet");
            Component comp;
            comp.id = id;
            comp.type = "NPN";  // the model decides NPN or PNP
            comp.nodes = { tokens[1], tokens[2], tokens[3] };
            const size_t index = b.addComponent(std::move(comp), line);
            b.pending.push_back({ index, 'q', tokens[4], line, {} });
            if (area) b.pending.back().inst.emplace_back("area", b.number(tokens[5].substr(5), line, id));
            break;
        }
        case 'b': {   // B n+ n- V=expr | I=expr
            if (tokens.size() < 4) b.fail(line, id + ": needs two nodes and V=expression or I=expression");
            std::string rest;
            for (size_t k = 3; k < tokens.size(); ++k) rest += (k == 3 ? "" : " ") + tokens[k];
            const size_t eq = rest.find('=');
            std::string kind = eq == std::string::npos ? std::string() : rest.substr(0, eq);
            while (!kind.empty() && kind.back() == ' ') kind.pop_back();
            if (kind != "v" && kind != "i") b.fail(line, id + ": needs V=expression or I=expression");
            Component comp;
            comp.id = id;
            comp.type = "B";
            comp.nodes = { tokens[1], tokens[2] };
            comp.set("output", kind == "v" ? 0 : 1);
            comp.expr = rest.substr(eq + 1);
            b.addComponent(std::move(comp), line);
            break;
        }
        case 'e':
        case 'g':
        case 'f':
        case 'h':
            if (tokens.size() == 4 && tokens[3].rfind("value=", 0) == 0) {   // VALUE= (and POLY, made one): a B source
                Component comp;
                comp.id = id;
                comp.type = "B";
                comp.nodes = { tokens[1], tokens[2] };
                comp.set("output", letter == 'e' || letter == 'h' ? 0 : 1);
                comp.expr = tokens[3].substr(6);
                b.addComponent(std::move(comp), line);
                break;
            }
            if (letter == 'f' || letter == 'h') goto currentControlled;
            if (tokens.size() == 6 && tokens[5].rfind("laplace=", 0) == 0) {   // laplaceLines() has made it so
                Component comp;
                comp.id = id;
                comp.type = "Laplace";
                comp.nodes = { tokens[1], tokens[2], tokens[3], tokens[4] };
                comp.set("output", letter == 'e' ? 0 : 1);
                comp.expr = tokens[5].substr(8);
                b.addComponent(std::move(comp), line);
                break;
            }
            {   // E/G out+ out- in+ in- value
            if (tokens.size() < 6) b.fail(line, id + ": needs four nodes and a value");
            if (tokens.size() > 6 || tokens[3].rfind("poly", 0) == 0) b.fail(line, id + ": this form is not supported yet");
            Component comp;
            comp.id = id;
            comp.type = letter == 'e' ? "E" : "G";
            comp.nodes = { tokens[1], tokens[2], tokens[3], tokens[4] };
            comp.set(letter == 'e' ? "gain" : "gm", b.number(tokens[5], line, id));
            b.addComponent(std::move(comp), line);
            break;
        }
        currentControlled: {   // F/H out+ out- Vcontrol value
            if (tokens.size() != 5) b.fail(line, id + ": needs two nodes, the controlling source and a value");
            Component comp;
            comp.id = id;
            comp.type = letter == 'f' ? "F" : "H";
            comp.nodes = { tokens[1], tokens[2] };
            comp.refs = { tokens[3] };
            comp.set(letter == 'f' ? "gain" : "r", b.number(tokens[4], line, id));
            b.addComponent(std::move(comp), line);
            break;
        }
        case 't':
        case 'o':
            spiceCable(b, tokens, line);
            break;
        case 'k': {   // K L1 L2 coupling
            if (tokens.size() != 4) b.fail(line, id + ": needs two inductors and the coupling");
            Component comp;
            comp.id = id;
            comp.type = "K";
            comp.refs = { tokens[1], tokens[2] };
            comp.set("k", b.number(tokens[3], line, id));
            b.addComponent(std::move(comp), line);
            break;
        }
        case 'j': {
            if (tokens.size() < 5) b.fail(line, id + ": too few nodes");
            if (tokens.size() > 5) b.fail(line, id + ": " + tokens[5] + " is not supported yet");
            Component comp;
            comp.id = id;
            comp.type = "NJFET";  // the model decides N or P
            comp.nodes = { tokens[1], tokens[2], tokens[3] };
            const size_t index = b.addComponent(std::move(comp), line);
            b.pending.push_back({ index, 'j', tokens[4], line, {} });
            break;
        }
        case 'm': {
            size_t words = 1;   // M d g s b model, or a power MOSFET's M d g s model
            while (words < tokens.size() && tokens[words].find('=') == std::string::npos) ++words;
            if (words < 5) b.fail(line, id + ": too few nodes");
            const size_t at = words > 5 ? 5 : 4;
            Component comp;
            comp.id = id;
            comp.type = "NMOS";   // the model decides N or P; a bulk not on the source makes it the four-pin type
            comp.nodes = { tokens[1], tokens[2], tokens[3] };
            if (at == 5 && tokens[4] != tokens[3]) comp.nodes.push_back(tokens[4]);
            SpiceDeckBuilder::Pending pe;
            pe.letter = 'm';
            pe.model = tokens[at];
            pe.line = line;
            for (size_t t = at + 1; t < tokens.size(); ++t) {
                const size_t eq = tokens[t].find('=');
                const std::string key = eq == std::string::npos ? std::string() : tokens[t].substr(0, eq);
                if (key == "w" || key == "l" || key == "ad" || key == "as" || key == "pd" || key == "ps" || key == "m")
                    pe.inst.emplace_back(key, b.number(tokens[t].substr(eq + 1), line, id));
                else
                    b.fail(line, id + ": " + tokens[t] + " is not supported yet");
            }
            pe.comp = b.addComponent(std::move(comp), line);
            b.pending.push_back(pe);
            break;
        }
        case 's':    // S a b control+ control- model [on|off]
        case 'w': {  // W a b Vcontrol model [on|off]
            const size_t at = letter == 's' ? 5 : 4;
            if (tokens.size() < at + 1) b.fail(line, id + ": too few nodes");
            if (tokens.size() > at + 2 || (tokens.size() == at + 2 && tokens[at + 1] != "on" && tokens[at + 1] != "off")) b.fail(line, id + ": " + tokens[at + 1] + " is not supported yet");
            Component comp;
            comp.id = id;
            comp.type = "B";   // the current of a conductance that the control sets
            comp.nodes = { tokens[1], tokens[2] };
            comp.set("output", 1);
            comp.expr = letter == 's' ? "v(" + tokens[3] + "," + tokens[4] + ")" : "i(" + tokens[3] + ")";   // the control; finish() makes it whole
            const size_t index = b.addComponent(std::move(comp), line);
            b.pending.push_back({ index, letter, tokens[at], line, {} });
            break;
        }
        case 'u':
            spiceLogicElement(b, tokens, line);
            break;
        default:
            b.fail(line, id + ": the element " + std::string(1, letter) + " is not supported yet");
            break;
    }
}

}  // namespace ohm