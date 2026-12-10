// src/core/sim_spice_dot_out.cpp - the dot lines of the SPICE reader that name an output: .noise, .tf and .sens
// (analyses), and .four (on the transient result).  Their sources are checked when the deck is finished, like .dc's.
#include "sim_spice.h"

#include <string>
#include <vector>

namespace ohm {
namespace {

/// v(node), v(node,node) or, when currents are allowed, i(part), into the analysis's output fields; false when tok
/// is none of those.
bool readOutput(const std::string& tok, bool currents, std::string& out, std::string& ref, bool& current) {
    if (tok.size() < 4 || tok[1] != '(' || tok.back() != ')' || (tok[0] != 'v' && !(currents && tok[0] == 'i'))) return false;
    const std::string in = tok.substr(2, tok.size() - 3);
    const size_t comma = in.find(',');
    current = tok[0] == 'i';
    out = spiceTrim(in.substr(0, comma));
    ref = comma == std::string::npos ? std::string() : spiceTrim(in.substr(comma + 1));
    if (ref == "0") ref.clear();
    return !out.empty() && !(current && comma != std::string::npos);
}

/// dec|oct|lin N F1 F2 from tokens[k].
Sweep readSweep(SpiceDeckBuilder& b, const std::vector<std::string>& tokens, size_t k, int line, const std::string& head) {
    const std::string& scale = tokens[k];
    if (scale != "dec" && scale != "oct" && scale != "lin") b.fail(line, head + ": " + scale + " is not a sweep scale");
    const double n = b.number(tokens[k + 1], line, head);
    if (!(n >= 1) || n > 1000000) b.fail(line, head + ": the number of points must be 1 to 1,000,000");
    return Sweep{ scale == "dec" ? Sweep::Scale::Decade : scale == "oct" ? Sweep::Scale::Octave : Sweep::Scale::Linear,
                  b.number(tokens[k + 2], line, head), b.number(tokens[k + 3], line, head), static_cast<int>(n) };
}

}  // namespace

bool spiceOutputLine(SpiceDeckBuilder& b, const std::vector<std::string>& tokens, int line) {
    const std::string& head = tokens[0];
    if (head == ".four" || head == ".fourier") {   // .four F0 OUTPUT...
        if (tokens.size() < 3) b.fail(line, head + " needs a fundamental frequency and at least one output");
        FourierRequest r;
        r.f0 = b.number(tokens[1], line, head);
        if (!(r.f0 > 0)) b.fail(line, head + ": the fundamental must be above 0 Hz");
        r.text = spiceJoin(tokens, 0);
        for (size_t k = 2; k < tokens.size(); ++k) {
            MeasureSignal sg;
            std::string ref;
            if (!readOutput(tokens[k], true, sg.a, ref, sg.current)) b.fail(line, head + ": " + tokens[k] + " is not v(node), v(node,node) or i(part)");
            sg.b = ref;
            r.signals.push_back(sg);
        }
        b.deck.fouriers.push_back(r);
        return true;
    }
    if (head == ".noise") {   // .noise v(out[,ref]) SOURCE dec|oct|lin N F1 F2 [points per summary, ignored]
        if (tokens.size() != 7 && tokens.size() != 8) b.fail(line, ".noise needs v(out), a source, dec, oct or lin, a number of points, a start and a stop");
        Analysis an;
        an.type = Analysis::Type::Noise;
        bool current = false;
        if (!readOutput(tokens[1], false, an.output, an.outputRef, current)) b.fail(line, ".noise: the output must be v(node) or v(node,node)");
        an.source = an.part = tokens[2];
        an.sweep = readSweep(b, tokens, 3, line, ".noise");
        b.srcRefs.push_back({ b.deck.analyses.size(), line, false });
        b.deck.analyses.push_back(an);
        return true;
    }
    if (head == ".tf") {   // .tf v(out[,ref]) | i(PART) SOURCE
        if (tokens.size() != 3) b.fail(line, ".tf needs v(out) or i(source), and an input source");
        Analysis an;
        an.type = Analysis::Type::TF;
        if (!readOutput(tokens[1], true, an.output, an.outputRef, an.outputCurrent)) b.fail(line, ".tf: the output must be v(node), v(node,node) or i(source)");
        an.source = an.part = tokens[2];
        b.srcRefs.push_back({ b.deck.analyses.size(), line, false });
        b.deck.analyses.push_back(an);
        return true;
    }
    if (head == ".sens") {   // .sens v(out[,ref]) | i(VX) [ac dec|oct|lin N F1 F2]
        if (tokens.size() != 2 && tokens.size() != 7) b.fail(line, ".sens needs v(out) or i(source), and for AC: ac dec|oct|lin N F1 F2");
        Analysis an;
        an.type = Analysis::Type::Sens;
        if (!readOutput(tokens[1], true, an.output, an.outputRef, an.outputCurrent)) b.fail(line, ".sens: the output must be v(node), v(node,node) or i(source)");
        if (tokens.size() == 7) {
            if (tokens[2] != "ac") b.fail(line, ".sens: only ac follows the output");
            an.sensAc = true;
            an.sweep = readSweep(b, tokens, 3, line, ".sens");
            b.srcRefs.push_back({ b.deck.analyses.size(), line, true });   // the AC source, as .ac's
        }
        b.deck.analyses.push_back(an);
        return true;
    }
    return false;
}

}  // namespace ohm
