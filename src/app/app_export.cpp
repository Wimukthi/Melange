// src/app/app_export.cpp - File > Export SPICE netlist: the circuit as a deck (spice.h writeSpice).
#include <fstream>
#include "app.h"
#include "app_internal.h"
#include "../core/spice.h"

namespace ohm {

bool App::exportNetlist() {
    std::string base = name_.empty() ? std::string("circuit") : name_;
    if (base.size() > 4 && base.compare(base.size() - 4, 4, ".ohm") == 0) base.resize(base.size() - 4);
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
