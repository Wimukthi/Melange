// src/app/app_export.cpp - File > Export and Print: the circuit as a SPICE deck (spice.h writeSpice), the circuit and the
// plots as pictures (picture.h).
#include <fstream>
#include "app.h"
#include "app_internal.h"
#include "picture.h"
#include "../core/spice.h"

namespace ohm {

std::string App::baseName() const {
    std::string base = name_.empty() ? std::string("circuit") : name_;
    if (base.size() > 4 && base.compare(base.size() - 4, 4, ".ohm") == 0) base.resize(base.size() - 4);
    return base;
}

Picture App::pictureOf(bool plot) {
    if (plot) syncView();
    Picture p = plot ? plotPicture(ui, ed, eng, bode, runs) : circuitPicture(ui, ed, eng);
    if (p.shapes.empty()) say(plot ? "There is no plot: run the circuit or an analysis first" : "The sheet is empty", true);
    return p;
}

bool App::exportPicture(bool plot) {
    const Picture p = pictureOf(plot);
    if (p.shapes.empty()) return false;
    const char* kind = ui.tab == Tab::Results ? "-results" : ui.tab == Tab::Bode ? "-bode" : "-scope";
    const std::string target = host_.askPicture(baseName() + (plot ? kind : "") + ".pdf");
    if (target.empty()) return false;
    const std::string wrong = writePicture(p, target);
    say(wrong.empty() ? "Exported " + baseNameOf(target) : wrong, !wrong.empty());
    return wrong.empty();
}

bool App::printPicture(bool plot) {
    const Picture p = pictureOf(plot);
    if (p.shapes.empty()) return false;
    const Host::Printed how = host_.print(p);
    if (how == Host::Printed::Done) say("Sent to the printer", false);
    if (how == Host::Printed::Failed) say("It could not be printed", true);
    return how == Host::Printed::Done;
}

bool App::exportNetlist() {
    const std::string base = baseName();
    const std::string target = host_.askExport(base + ".cir");
    if (target.empty()) return false;
    std::string text;
    try {
        Analysis a;
        a.type = Analysis::Type::Tran;
        a.tstep = ed.doc().dt;
        a.tstop = 10 * eng.secondsPerDiv();
        a.uic = true;
        text = writeSpice(buildNetlist(ed.whole()).circuit, { a }, ed.doc().title.empty() ? base : ed.doc().title);
    } catch (const CircuitError& e) {
        ui.message = std::string("Cannot export: ") + e.what();
        ui.messageIsError = true;
        messageAge = 0;
        return false;
    }
    std::ofstream out(fromUtf8(target), std::ios::binary | std::ios::trunc);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    out.close();
    ui.message = out.good() ? "Exported " + baseNameOf(target) : "Cannot write " + target;
    ui.messageIsError = !out.good();
    messageAge = 0;
    return out.good();
}

}  // namespace ohm
