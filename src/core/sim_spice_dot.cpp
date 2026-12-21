// src/core/sim_spice_dot.cpp - the dot lines of the SPICE reader: .op, .dc, .ac, .tran and
// .model, and the ones that are only skipped.  The sources of the .dc and .ac lines are recorded
// and checked when the deck is finished, so that the order of the lines does not matter.
#include "sim_spice.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace ohm {

namespace {

/// VDMOS, and ngspice's VDMOSN and VDMOSP.
bool isVdmos(const std::string& type) { return type == "vdmos" || type == "vdmosn" || type == "vdmosp"; }
std::string familyOf(const std::string& type) { return isVdmos(type) ? "vdmos" : type == "vswitch" ? "sw" : type == "iswitch" ? "csw" : type; }

/// What the reader does with a .model parameter.
enum class ModelKey { Unknown, Known, NoEffect };

ModelKey modelKey(const std::string& type, const std::string& key) {
    static const char* const kDiode[] = { "is", "n", "rs", "cjo", "cj0", "vj", "m", "fc", "tt", "bv", "ibv", "tnom", "eg", "xti", "kf", "af",
                                         "ron", "roff", "vfwd", "vrev", "rrev", "ilimit", "revilimit", "epsilon", "revepsilon" };
    static const char* const kBjt[] = { "is", "bf", "br", "nf", "nr", "vaf", "va", "var", "vb", "ikf", "ik", "ikr",
                                       "ise", "ne", "isc", "nc", "rb", "rbm", "irb", "re", "rc", "cje", "vje", "pe",
                                       "mje", "me", "cjc", "vjc", "pc", "mjc", "mc", "fc", "tf", "xtf", "vtf", "itf", "tr",
                                       "tnom", "eg", "xti", "xtb", "kf", "af" };
    static const char* const kMos[] = { "level", "vto", "kp", "lambda", "gamma", "phi", "rd", "rs", "is", "cbd", "cbs", "pb", "cj",
                                        "mj", "cjsw", "mjsw", "fc", "cgso", "cgdo", "cgbo", "tox", "u0", "ld", "tnom", "kf", "af" };
    static const char* const kSwitch[] = { "ron", "roff", "vt", "vh", "it", "ih", "von", "voff" };
    static const char* const kJfet[] = { "vto", "beta", "lambda", "b", "rd", "rs", "cgs", "cgd", "pb", "is", "n", "fc", "tnom",
                                         "vtotc", "betatce", "kf", "af" };
    if (type == "vdmos") {   // and LTspice's notes on the part, which are not parameters
        const std::vector<std::string>& k = spiceVdmosKeys();
        if (std::find(k.begin(), k.end(), key) != k.end()) return ModelKey::Known;
        return key == "mfg" || key == "vds" || key == "ron" || key == "qg" ? ModelKey::NoEffect : ModelKey::Unknown;
    }
    // The temperature keys a model type does not use are ignored, as in SPICE.
    static const char* const kNoEffect[] = { "xti", "eg", "xtb", "vtotc", "betatce" };
    const bool known = (type == "d" && std::find(std::begin(kDiode), std::end(kDiode), key) != std::end(kDiode)) ||
                       ((type == "npn" || type == "pnp") && std::find(std::begin(kBjt), std::end(kBjt), key) != std::end(kBjt)) ||
                       ((type == "nmos" || type == "pmos") && std::find(std::begin(kMos), std::end(kMos), key) != std::end(kMos)) ||
                       ((type == "njf" || type == "pjf") && std::find(std::begin(kJfet), std::end(kJfet), key) != std::end(kJfet));
    static const char* const kLine[] = { "r", "l", "g", "c", "len" };
    if (type == "ltra") return std::find(std::begin(kLine), std::end(kLine), key) != std::end(kLine) ? ModelKey::Known : ModelKey::NoEffect;   // the rest is for SPICE's solver
    if ((type == "sw" || type == "csw") && std::find(std::begin(kSwitch), std::end(kSwitch), key) != std::end(kSwitch)) return ModelKey::Known;
    if (known) return ModelKey::Known;
    return std::find(std::begin(kNoEffect), std::end(kNoEffect), key) != std::end(kNoEffect) ? ModelKey::NoEffect : ModelKey::Unknown;
}

}  // namespace

bool spiceDotLine(SpiceDeckBuilder& b, const std::vector<std::string>& tokens, int line) {
    const std::string& head = tokens[0];
    if (head == ".end") return true;
    if (spiceOutputLine(b, tokens, line)) return false;   // .four .noise .tf .sens (sim_spice_dot_out.cpp)
    if (head == ".meas" || head == ".measure") {
        if (tokens.size() < 4) b.fail(line, head + " needs an analysis (tran, ac, dc), a name and what to measure");
        const std::string& an = tokens[1];
        if (an != "tran" && an != "ac" && an != "dc") b.fail(line, head + " " + an + ": only tran, ac and dc results can be measured");
        const Analysis::Type type = an == "tran" ? Analysis::Type::Tran : an == "ac" ? Analysis::Type::AC : Analysis::Type::DC;
        for (const Measure& m : b.deck.measures)
            if (m.name == tokens[2]) b.fail(line, head + ": " + tokens[2] + " is measured twice");
        try {
            b.deck.measures.push_back(parseMeasure(type, tokens[2], std::vector<std::string>(tokens.begin() + 3, tokens.end()), spiceJoin(tokens, 0)));
        } catch (const CircuitError& e) {
            b.fail(line, e.what());
        }
        return false;
    }
    if (head == ".op") {
        Analysis an;
        an.type = Analysis::Type::OP;
        b.deck.analyses.push_back(an);
        return false;
    }
    if (head == ".temp") {   // one temperature, or a list of them that every analysis is repeated over
        if (tokens.size() < 2) b.fail(line, ".temp needs a temperature");
        b.deck.circuit.temp = b.number(tokens[1], line, ".temp");
        if (tokens.size() > 2) {
            StepAxis ax;
            ax.kind = StepAxis::Kind::Temp;
            for (size_t k = 1; k < tokens.size(); ++k) ax.values.push_back(b.number(tokens[k], line, ".temp"));
            spiceAddStep(b, ax, line);
        }
        return false;
    }
    if (head == ".step") {
        spiceStepLine(b, tokens, line);
        return false;
    }
    if (head == ".options" || head == ".option") {   // TEMP TNOM METHOD are read; the rest only tune ngspice's own solver
        bool other = false;
        for (size_t k = 1; k < tokens.size(); ++k) {
            const size_t eq = tokens[k].find('=');
            const std::string key = tokens[k].substr(0, eq);
            if (eq != std::string::npos && key == "temp") b.deck.circuit.temp = b.number(tokens[k].substr(eq + 1), line, ".options");
            else if (eq != std::string::npos && key == "tnom") b.tnom = b.number(tokens[k].substr(eq + 1), line, ".options");
            else if (eq != std::string::npos && key == "method") {
                const std::string m = tokens[k].substr(eq + 1);
                if (m != "gear" && m != "trap" && m != "trapezoidal") b.fail(line, ".options method=" + m + " is not supported (gear or trap)");
                b.gear = m == "gear";
            }
            else other = true;
        }
        if (other) b.deck.warnings.push_back("line " + std::to_string(line) + ": the other .options are skipped");
        return false;
    }
    if (head == ".save" || head == ".print" || head == ".probe" ||
        head == ".plot" || head == ".width") {
        b.deck.warnings.push_back("line " + std::to_string(line) + ": " + head + " is skipped");
        return false;
    }
    if (head == ".model") {
        if (tokens.size() < 3) b.fail(line, ".model needs a name and a type");
        std::string type = tokens[2];
        std::string paramsText;
        const size_t par = type.find('(');
        if (par != std::string::npos) {
            paramsText = type.substr(par + 1);
            type = type.substr(0, par);
        }
        if (type == "r" || type == "res") {   // a resistor model: nothing but what makes it noiseless or warm is of use in one
            b.resistorModels.insert(tokens[1]);
            return false;
        }
        for (size_t t = 3; t < tokens.size(); ++t) paramsText += " " + tokens[t];
        for (char& ch : paramsText)
            if (ch == '(' || ch == ')' || ch == ',') ch = ' ';
        if (type != "d" && type != "npn" && type != "pnp" && type != "nmos" && type != "pmos" && type != "njf" && type != "pjf" &&
            familyOf(type) != "sw" && familyOf(type) != "csw" && !isVdmos(type) && type != "ltra")
            b.fail(line, ".model " + tokens[1] + ": " + type + " is not a model type");
        SpiceDeckBuilder::ModelDef md;
        md.type = familyOf(type);
        if (type == "vdmosp") md.params["pchan"] = 1;
        size_t p = 0;
        while (p < paramsText.size()) {
            while (p < paramsText.size() && (paramsText[p] == ' ' || paramsText[p] == '\t')) ++p;
            size_t e = p;
            while (e < paramsText.size() && paramsText[e] != ' ' && paramsText[e] != '\t') ++e;
            const std::string word = paramsText.substr(p, e - p);
            p = e;
            if (word.empty()) continue;
            const size_t eq = word.find('=');
            if (md.type == "vdmos" && (word == "nchan" || word == "pchan")) {
                if (word == "pchan") md.params["pchan"] = 1;
                continue;
            }
            if (eq == std::string::npos && md.type == "ltra") continue;   // "nocontrol", "linearinterp"
            if (eq == std::string::npos)
                b.fail(line, ".model " + tokens[1] + ": " + word + " is not a parameter");
            const std::string key = word.substr(0, eq);
            const ModelKey known = modelKey(md.type, key);
            if (known == ModelKey::NoEffect) {
                if (md.type != "vdmos") (void) b.number(word.substr(eq + 1), line, ".model " + tokens[1]);
                continue;
            }
            if (known == ModelKey::Unknown) b.fail(line, ".model " + tokens[1] + ": " + key + " is not supported yet");
            md.params[key] = b.number(word.substr(eq + 1), line, ".model " + tokens[1]);
        }
        if (b.models.count(tokens[1]) != 0) b.fail(line, ".model " + tokens[1] + " is defined twice");
        b.models[tokens[1]] = md;
        return false;
    }
    if (head == ".dc") {
        if (tokens.size() != 5) b.fail(line, ".dc needs a source, a start, a stop and a step");
        const double start = b.number(tokens[2], line, ".dc");
        const double stop = b.number(tokens[3], line, ".dc");
        const double step = b.number(tokens[4], line, ".dc");
        if (step == 0) b.fail(line, ".dc: the step must not be 0");
        const double count = static_cast<double>(std::llround((stop - start) / step)) + 1;
        if (!(count >= 1)) b.fail(line, ".dc: the step does not fit between the start and the stop");
        if (count > 1000000) b.fail(line, ".dc: the sweep has more than 1,000,000 points");
        Analysis an;
        an.type = Analysis::Type::DC;
        an.part = tokens[1];
        an.param = "offset";
        an.sweep = Sweep{ Sweep::Scale::Linear, start, stop, static_cast<int>(count) };
        b.srcRefs.push_back({ b.deck.analyses.size(), line, false });
        b.deck.analyses.push_back(an);
        return false;
    }
    if (head == ".ac") {
        if (tokens.size() != 5)
            b.fail(line, ".ac needs dec, oct or lin, a number of points, a start and a stop");
        const std::string& scale = tokens[1];
        if (scale != "dec" && scale != "oct" && scale != "lin")
            b.fail(line, ".ac: " + scale + " is not a sweep scale");
        const double n = b.number(tokens[2], line, ".ac");
        if (!(n >= 1)) b.fail(line, ".ac: the number of points must be at least 1");
        if (n > 1000000) b.fail(line, ".ac: the sweep has more than 1,000,000 points");
        const double f1 = b.number(tokens[3], line, ".ac");
        const double f2 = b.number(tokens[4], line, ".ac");
        Analysis an;
        an.type = Analysis::Type::AC;
        an.sweep = Sweep{ scale == "dec" ? Sweep::Scale::Decade
                         : scale == "oct" ? Sweep::Scale::Octave
                                          : Sweep::Scale::Linear,
                         f1, f2, static_cast<int>(n) };
        b.srcRefs.push_back({ b.deck.analyses.size(), line, true });
        b.deck.analyses.push_back(an);
        return false;
    }
    if (head == ".tran") {
        if (tokens.size() < 3) b.fail(line, ".tran needs a time step and an end time");
        Analysis an;
        an.type = Analysis::Type::Tran;
        an.tstep = b.number(tokens[1], line, ".tran");
        an.tstop = b.number(tokens[2], line, ".tran");
        for (size_t t = 3; t < tokens.size(); ++t) {
            if (tokens[t] == "uic") {
                an.uic = true;
                continue;
            }
            const double v = b.number(tokens[t], line, ".tran");
            if (t == 3 && v != 0) b.fail(line, ".tran: a tstart other than 0 is not supported yet");
            if (t == 4) an.tmax = v;
        }
        b.deck.analyses.push_back(an);
        return false;
    }
    b.fail(line, head + " is not supported yet");
    return false;
}

void spiceAddStep(SpiceDeckBuilder& b, const StepAxis& ax, int line) {
    if (b.deck.steps.size() >= 3) b.fail(line, "at most three .step lines (and a .temp list) can be nested");
    b.deck.steps.push_back(ax);
    b.stepLines.push_back(line);
}

void spiceStepLine(SpiceDeckBuilder& b, const std::vector<std::string>& tokens, int line) {
    size_t k = 1;
    const bool dec = k < tokens.size() && tokens[k] == "dec", oct = k < tokens.size() && tokens[k] == "oct";
    if (dec || oct) ++k;
    StepAxis ax;
    if (k >= tokens.size()) b.fail(line, ".step needs param NAME, temp or a source, and its values");
    if (tokens[k] == "param") {
        ax.kind = StepAxis::Kind::Param;
        if (++k >= tokens.size()) b.fail(line, ".step param needs the name of a .param");
        ax.param = tokens[k++];
    } else if (tokens[k] == "temp") {
        ax.kind = StepAxis::Kind::Temp;
        ++k;
    } else {
        if (tokens[k][0] != 'v' && tokens[k][0] != 'i') b.fail(line, ".step " + tokens[k] + ": only param NAME, temp or a V or I source can be stepped");
        ax.part = tokens[k++];
        ax.param = "offset";
    }
    if (k < tokens.size() && tokens[k] == "list") {
        if (dec || oct) b.fail(line, ".step: a list has no dec or oct");
        for (++k; k < tokens.size(); ++k) ax.values.push_back(b.number(tokens[k], line, ".step"));
        if (ax.values.empty()) b.fail(line, ".step: the list is empty");
    } else {
        if (tokens.size() - k != 3) b.fail(line, ".step needs a start, a stop and a step (dec, oct: points), or list and values");
        const double start = b.number(tokens[k], line, ".step"), stop = b.number(tokens[k + 1], line, ".step");
        const double third = b.number(tokens[k + 2], line, ".step");
        if (dec || oct) {
            if (!(third >= 1) || third != std::floor(third)) b.fail(line, ".step: the points per decade or octave must be a whole number from 1");
            try {
                ax.values = sweepValues(Sweep{ dec ? Sweep::Scale::Decade : Sweep::Scale::Octave, start, stop, static_cast<int>(third) });
            } catch (const CircuitError& e) {
                b.fail(line, std::string(".step: ") + e.what());
            }
        } else {
            if (third == 0) b.fail(line, ".step: the step must not be 0");
            const double count = std::floor((stop - start) / third + 1e-9) + 1;
            if (!(count >= 1)) b.fail(line, ".step: the step does not fit between the start and the stop");
            if (count > 100000) b.fail(line, ".step: more than 100,000 values");
            for (int n = 0; n < static_cast<int>(count); ++n) ax.values.push_back(start + n * third);
        }
    }
    spiceAddStep(b, ax, line);
}

std::string spiceTidyModel(const std::string& line, std::vector<std::string>& ignored) {
    std::string flat;
    int braces = 0;
    for (char c : line) {
        braces += c == '{' ? 1 : c == '}' ? -1 : 0;
        flat += braces == 0 && (c == '(' || c == ')' || c == ',') ? ' ' : c;
    }
    const std::vector<std::string> t = spiceTokens(spiceTightEquals(flat));
    if (t.size() < 3) return line;
    const std::string type = spiceLower(t[2]) == "lpnp" ? "pnp" : spiceLower(t[2]);   // LTspice's lateral PNP
    static const char* const kTypes[] = { "d", "npn", "pnp", "nmos", "pmos", "njf", "pjf", "vdmos", "vdmosn", "vdmosp", "sw", "csw", "vswitch", "iswitch", "ltra" };
    if (std::find(std::begin(kTypes), std::end(kTypes), type) == std::end(kTypes)) return line;
    std::string out = t[0] + " " + t[1] + " " + (type == "pnp" ? type : t[2]);
    for (size_t k = 3; k < t.size(); ++k) {
        const size_t eq = t[k].find('=');
        const std::string key = spiceLower(t[k].substr(0, eq));
        if (isVdmos(type)) {
            if (key == "nchan" || key == "pchan") out += " " + key;
            if (key == "nchan" || key == "pchan" || modelKey("vdmos", key) == ModelKey::NoEffect) continue;
        }
        double v = 0;
        const std::string value = eq == std::string::npos ? std::string() : t[k].substr(eq + 1);
        if (modelKey(familyOf(type), key) == ModelKey::Unknown || value.empty() || (value[0] != '{' && value[0] != '\'' && !spiceNumber(value, v))) ignored.push_back(key);
        else if (key == "level" && type[0] != 'v' && (value == "2" || value == "3")) ignored.push_back("LEVEL=" + value), out += " level=1";   // the same device, coarser
        else out += " " + t[k];
    }
    return out;
}

}  // namespace ohm
