// tests/test_sch_analysis.cpp - the analyses a schematic keeps: settings by name, the file's lines, defaults that suit
// the circuit, and runSchematic naming probed nodes after their probes.
#include <cmath>
#include "check.h"
#include "../src/core/sch_analysis.h"
#include "../src/core/sch_file.h"

using namespace ohm;

namespace {

const Schematic& example(const char* key) {
    for (const Example& e : examples())
        if (e.key == key) return e.schematic;
    throw CircuitError(std::string("no example ") + key);
}

std::string firstProbe(const Schematic& s) {
    for (const Part& p : s.parts)
        if (p.type == Part::Type::Probe) return p.comp.id;
    return {};
}

}  // namespace

TEST(sch_analysis_file_lines) {   // every type, with names that need escapes, reads back the same
    Schematic s = example("ce-amp");
    for (Analysis::Type t : { Analysis::Type::OP, Analysis::Type::Tran, Analysis::Type::AC, Analysis::Type::DC, Analysis::Type::Noise, Analysis::Type::TF, Analysis::Type::Sens })
        s.analyses.push_back(defaultAnalysis(t, s));
    s.analyses[1].tstop = 0.0123456789;
    s.analyses[1].gear = true;
    s.analyses[2].output = "my probe\\x";
    s.analyses[5].outputCurrent = true;
    s.analyses[6].sensAc = true;
    s.analyses[6].sweep = { Sweep::Scale::Octave, 3, 3000, 7 };
    const std::string text = saveSchematic(s);
    CHECK(text.find("analysis tran tstop=0.0123456789 ") != std::string::npos && text.find("output=my\\sprobe\\\\x") != std::string::npos);
    const Schematic back = loadSchematic(text);
    CHECK(back.analyses.size() == 7);
    if (back.analyses.size() != 7) return;
    EQ(saveSchematic(back), text);
    for (size_t k = 0; k < 7; ++k) CHECK(back.analyses[k].type == s.analyses[k].type);
    CHECK(back.analyses[2].output == "my probe\\x" && back.analyses[1].gear && back.analyses[5].outputCurrent);
    CHECK(back.analyses[6].sensAc && back.analyses[6].sweep.scale == Sweep::Scale::Octave && back.analyses[6].sweep.points == 7);
    for (const char* bad : { "analysis\n", "analysis what\n", "analysis tran tstop\n", "analysis tran nope=1\n", "analysis tran tstep=0\n",
                             "analysis ac points=0\n", "analysis tran tstop=1k\n", "analysis ac scale=4\n", "analysis ac start=-1\n" })
        THROWS(loadSchematic(std::string("Melange 2\n") + bad + "end\n"));
}

TEST(sch_analysis_settings) {
    Analysis a = defaultAnalysis(Analysis::Type::AC, example("sallen-key"));
    CHECK(!a.source.empty() && !a.output.empty() && a.sweep.scale == Sweep::Scale::Decade && a.sweep.start == 10 && a.sweep.stop == 1e6);
    setAnalysisText(a, "start", "100");
    setAnalysisText(a, "stop", "10k");
    setAnalysisText(a, "scale", "linear");
    setAnalysisText(a, "points", "5");
    CHECK(a.sweep.start == 100 && a.sweep.stop == 1e4 && a.sweep.scale == Sweep::Scale::Linear && a.sweep.points == 5);
    EQ(analysisText(a, "stop"), "10000");
    EQ(analysisText(a, "scale"), "0");
    THROWS(setAnalysisText(a, "points", "2.5"));
    THROWS(setAnalysisText(a, "start", "x"));
    THROWS(setAnalysisText(a, "nope", "1"));
    Analysis t = defaultAnalysis(Analysis::Type::Tran, example("rc-charge"));
    NEAR(t.tstop, 10 * example("rc-charge").secondsPerDiv, 1e-15);
    setAnalysisText(t, "uic", "Initial values");
    setAnalysisText(t, "gear", "1");
    CHECK(t.uic && t.gear);
    t.tstep = 0;
    THROWS(checkAnalysis(t));
    Analysis d = defaultAnalysis(Analysis::Type::DC, example("ce-amp"));
    CHECK(!d.part.empty() && d.param == "offset" && d.sweep.scale == Sweep::Scale::Linear && d.sweep.points == 51);
    CHECK(analysisParams(defaultAnalysis(Analysis::Type::OP, {})).size() == 1);
    Analysis sens = defaultAnalysis(Analysis::Type::Sens, {});
    const size_t dcOnly = analysisParams(sens).size();
    sens.sensAc = true;
    CHECK(analysisParams(sens).size() == dcOnly + 5);
    CHECK(analysisSummary(t).find("Transient to") == 0);
}

TEST(sch_analysis_run) {   // a probed node's voltage is named after the probe; an output may name a probe
    const Schematic& s = example("rc-charge");
    const std::string probe = firstProbe(s);
    CHECK(!probe.empty());
    const Dataset tr = runSchematic(s, defaultAnalysis(Analysis::Type::Tran, s));
    CHECK(tr.find("V(" + probe + ")") != nullptr && tr.x.size() == 1001);
    for (size_t k = 1; k < tr.signals.size(); ++k) CHECK(tr.signals[k - 1].name < tr.signals[k].name);
    const Dataset op = runSchematic(s, defaultAnalysis(Analysis::Type::OP, s));
    CHECK(op.find("V(" + probe + ")") != nullptr);
    const Schematic& sk = example("sallen-key");
    const Dataset ac = runSchematic(sk, defaultAnalysis(Analysis::Type::AC, sk));
    const Signal* out = ac.find("V(" + firstProbe(sk) + ")");
    CHECK(out != nullptr && ac.find("Zout(" + firstProbe(sk) + ")") == nullptr);   // the port is the probe's node
    CHECK(ac.find("Zin(" + defaultAnalysis(Analysis::Type::AC, sk).source + ")") != nullptr);
    const Dataset tf = runSchematic(sk, defaultAnalysis(Analysis::Type::TF, sk));
    CHECK(tf.totals.size() == 3);
    Analysis bad = defaultAnalysis(Analysis::Type::AC, sk);
    bad.source = "nobody";
    THROWS(runSchematic(sk, bad));
}
