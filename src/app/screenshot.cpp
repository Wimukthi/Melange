// src/app/screenshot.cpp - --screenshot (SPEC.md): strict options, one frame offscreen into a PNG, no window.
#include "../core/sch_deck.h"
#include "scope_math.h"
#include "app.h"
#include "beside.h"
#include "component_geom.h"
#include "screenshot_component.h"
#include "picture.h"
#include "gallery.h"
#include "render_dialog.h"
#include "viewer.h"
#include "overview.h"
#include "../core/sch_analysis.h"

#include <d2d1.h>
#include <d2d1helper.h>
#include <dwrite.h>
#include <objidl.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <string>
#include <vector>

namespace ohm {

namespace {

using Microsoft::WRL::ComPtr;

/// Prints the message on stderr; the caller returns its code.
int report(const std::wstring& message) {
    fwprintf(stderr, L"Melange: %s\n", message.c_str());
    return 1;
}

bool parseDouble(const std::wstring& s, double& out) {
    if (s.empty()) return false;
    wchar_t* end = nullptr;
    const double d = std::wcstod(s.c_str(), &end);
    if (end == s.c_str() || *end != L'\0') return false;
    out = d;
    return std::isfinite(d);
}

bool parseSize(const std::wstring& s, int& w, int& h) {
    const size_t x = s.find_first_of(L"xX");
    if (x == std::wstring::npos || x == 0 || x + 1 >= s.size()) return false;
    wchar_t* end = nullptr;
    const long lw = std::wcstol(s.c_str(), &end, 10);
    if (end != s.c_str() + static_cast<ptrdiff_t>(x)) return false;
    const long lh = std::wcstol(end + 1, &end, 10);
    if (*end != L'\0' || lw <= 0 || lh <= 0 || lw > 100000 || lh > 100000) return false;
    w = static_cast<int>(lw);
    h = static_cast<int>(lh);
    return true;
}

}  // namespace

int runScreenshot(const std::vector<std::wstring>& args) {
    // The options of SPEC.md, parsed strictly.
    std::wstring codeOf;
    std::vector<std::wstring> codeDo;
    std::vector<std::wstring> sets;   // --set key=value: settings
    int mouseX = -1, mouseY = -1;
    std::wstring outPath, component, find, gallery, sheet, settings, scheme, exampleKey, filePath, tab = L"scope", selectId, simulate, printer, topic, list, parts;
    bool plot = false;   // --tab or --simulate given: a vector picture is of the plot
    bool add = false, haveExample = false, haveSelect = false, haveFile = false, cursors = false, menu = false, finder = false, explorer = false, browser = false, source = false, about = false;
    double runSeconds = -1, scale = 1.0;
    int sizeW = 1600, sizeH = 1000;
    std::wstring err;

    for (size_t i = 1; i < args.size() && err.empty(); ++i) {
        const std::wstring a = args[i];
        auto need = [&](std::wstring& dest) {
            if (i + 1 >= args.size()) {
                err = L"the option " + a + L" needs a value";
                return;
            }
            dest = args[++i];
        };
        if (a == L"--screenshot") {
            need(outPath);
        } else if (a == L"--example") {
            need(exampleKey);
            if (err.empty()) haveExample = true;
        } else if (a == L"--file") {
            need(filePath);
            if (err.empty()) haveFile = true;
        } else if (a == L"--run") {
            std::wstring v;
            need(v);
            if (err.empty()) {
                double d = 0;
                if (!parseDouble(v, d) || d <= 0) err = L"--run needs a positive number of seconds";
                else runSeconds = d;
            }
        } else if (a == L"--size") {
            std::wstring v;
            need(v);
            if (err.empty() && !parseSize(v, sizeW, sizeH))
                err = L"--size needs WIDTHxHEIGHT, for example 1600x1000";
        } else if (a == L"--mouse") {   // the pointer at XxY, in pixels
            std::wstring v;
            need(v);
            if (err.empty() && !parseSize(v, mouseX, mouseY)) err = L"--mouse needs XxY, for example 400x300";
        } else if (a == L"--tab") {
            std::wstring v;
            need(v);
            plot = true;
            if (err.empty()) {
                if (v != L"scope" && v != L"bode" && v != L"results" && v != L"messages") err = L"--tab must be scope, bode, results or messages";
                else tab = v;
                if (v == L"bode") tab = L"results", simulate = L"ac";   // its name before they were one
            }
        } else if (a == L"--simulate") {   // the Results tab, this analysis run (or spectrum)
            need(simulate);
            plot = true;
            if (err.empty()) tab = L"results";
        } else if (a == L"--printer") {
            need(printer);
        } else if (a == L"--cursors") {
            cursors = true;
        } else if (a == L"--examples") {   // the examples browser, with this text
            need(gallery);
            browser = true;
        } else if (a == L"--parts") {   // the parts explorer with this text, or at the group of this name
            need(parts);
            explorer = true;
        } else if (a == L"--find") {
            need(find);
            finder = true;
        } else if (a == L"--settings") {
            need(settings);
        } else if (a == L"--component") {   // the component editor with the model of this file ("new": empty, "drawing": from its last sheet, "ask...")
            need(component);
        } else if (a == L"--code") {   // the program editor on this microcontroller; --code-do: what is done in it
            need(codeOf);
        } else if (a == L"--code-do") {
            need(codeDo.emplace_back());
        } else if (a == L"--about") {
            about = true;
        } else if (a == L"--scheme") {
            need(scheme);
        } else if (a == L"--set") {
            need(sets.emplace_back());
        } else if (a == L"--sheet") {   // into the sheet of this block (X1, or X1.X2)
            need(sheet);
        } else if (a == L"--source") {   // the --select source's waveform editor
            source = true;
        } else if (a == L"--topic") {   // the right panel's settings page (page.h): ch:P1, time, trig ...
            need(topic);
        } else if (a == L"--add") {   // + Add's menu
            add = true;
        } else if (a == L"--list") {   // the list under this box of the right panel
            need(list);
        } else if (a == L"--menu") {   // the --select part's menu (else the sheet's)
            menu = true;
        } else if (a == L"--select") {
            need(selectId);
            if (err.empty()) haveSelect = true;
        } else if (a == L"--scale") {
            std::wstring v;
            need(v);
            if (err.empty()) {
                double d = 0;
                if (!parseDouble(v, d) || d <= 0 || d > 8) err = L"--scale must be between 0 and 8";
                else scale = d;
            }
        } else {
            err = L"unknown option: " + a;
        }
    }
    if (!err.empty()) return report(err);
    if (outPath.empty()) return report(L"--screenshot needs an output path");

    readProgramFiles();
    // The circuit: the named example, or an empty document.
    Schematic sch;
    if (haveExample) {
        bool found = false;
        for (const Example& e : examples()) {
            if (wide(e.key) == exampleKey) {
                sch = e.schematic;
                found = true;
                break;
            }
        }
        if (!found) return report(L"no example named " + exampleKey);
    }
    if (haveFile) {   // a .ohm file instead of an example
        if (haveExample) return report(L"--file and --example cannot be used together");
        std::ifstream in(filePath, std::ios::binary);
        if (!in) return report(L"cannot read " + filePath);
        std::ostringstream text;
        text << in.rdbuf();
        try {
            const std::u8string u = std::filesystem::path(filePath).u8string();
            const std::string name(u.begin(), u.end());
            sch = !importedFrom(name).empty() ? importFile(name, standardLibrary()).schematic : loadSchematic(text.str());
        } catch (const CircuitError& e) {
            return report(L"the file does not load: " + wide(e.what()));
        }
    }

    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(com) && com != RPC_E_CHANGED_MODE) return report(L"COM could not start");

    const int code = [&]() -> int {
        if (!codeOf.empty()) {
            std::vector<std::string> steps;
            for (const std::wstring& w : codeDo) steps.push_back(narrow(w));
            return showCode(sch, narrow(codeOf), steps, runSeconds, mouseX, mouseY, sizeW, sizeH, scale, outPath);
        }
        Editor ed;
        ed.load(sch);

        if (haveSelect) {
            int index = -1;
            for (size_t i = 0; i < sch.parts.size(); ++i)
                if (wide(sch.parts[i].comp.id) == selectId) {
                    index = static_cast<int>(i);
                    break;
                }
            if (index < 0) return report(L"no part named " + selectId);
            // A zero-width box at the part's centre selects just it.
            const Vec at{static_cast<double>(sch.parts[static_cast<size_t>(index)].pos.x),
                         static_cast<double>(sch.parts[static_cast<size_t>(index)].pos.y)};
            ed.selectBox(at, at, false);
        }

        Engine g;
        g.restart(ed.whole());   // as the editor holds it: with the real kinds a file may lack
        g.setTrigger(sch.trigger);
        g.setRunning(true);
        const double spDiv = sch.secondsPerDiv > 0 ? sch.secondsPerDiv : 1e-3;
        g.simulate(runSeconds > 0 ? runSeconds : 25.0 * spDiv);
        UiState ui;
        ui.maths = sch.maths;
        const std::vector<ScopeStats> stats = sampleMeasures(g, sch.measures, 10, [&](const std::vector<Curve>& c) { return scopeTraces(ui, sch, c, g.secondsPerDiv()).curves; });
        ui.w = static_cast<float>(sizeW);
        ui.h = static_cast<float>(sizeH);
        ui.scopeShare = 0.35f;
        ui.mouseX = static_cast<float>(mouseX);
        ui.mouseY = static_cast<float>(mouseY);
        ui.animation = 0.0;
        ui.tab = tab == L"results" ? Tab::Results : tab == L"messages" ? Tab::Messages : Tab::Scope;
        ui.checks = circuitChecks(sch, g);
        ui.measures = sch.measures;
        ui.measureStats = stats;
        ui.xy = sch.xy;
        ui.cursors.time = ui.cursors.volts = cursors;
        ui.topic = narrow(topic);
        if (!topic.empty()) ed.clearSelection();
        if (topic == L"speed")   // its page says how fast the circuit runs: long enough to measure that
            for (int k = 0; k < 40; ++k) g.advance(1 / 60.0);
        std::vector<SimRun> runs;
        if (ui.tab == Tab::Results) {
            if (!pictureRun(ui, ed, narrow(simulate), cursors, runs)) return report(L"--simulate must be op, tran, ac, dc, noise, tf, sens or spectrum, with :N for a histogram");
            if (!haveSelect) ed.clearSelection();
        }

        if (!sheet.empty()) {
            std::vector<std::string> ids(1);
            for (const wchar_t c : sheet) {
                if (c == L'.') ids.emplace_back();
                else ids.back() += static_cast<char>(c);
            }
            if (!ed.show(ids)) return report(L"no block named " + sheet);
            g.showSheet(ed.prefix());
        }
        for (const std::wstring& kv : sets)
            if (!setSettingLine(ui.prefs, std::filesystem::path(kv).u8string())) return report(L"--set needs a setting's key=value: " + kv);
        fitView(ui, ed, g);
        const UiLayout l = layoutUi(ui, ed, g);
        if (menu) {
            const std::vector<int>& sel = ed.selectedParts();
            const Vec at = sel.empty() ? ui.toGrid(l.canvas.x0 + 60, l.canvas.y0 + 60)
                                       : Vec{static_cast<double>(ed.doc().parts[static_cast<size_t>(sel[0])].pos.x),
                                             static_cast<double>(ed.doc().parts[static_cast<size_t>(sel[0])].pos.y)};
            ui.menu.items = sheetMenuItems(ed, at, false);
            ui.menu.open = !ui.menu.items.empty();
            ui.menu.x = ui.sx(at.x) + 8;
            ui.menu.y = ui.sy(at.y) + 4;
            ui.menu.hot = 1;
        }

        for (const Button& b : l.buttons)
            if (add && b.act == Act::Math && b.key == "add") {
                ui.menu.items = addItems(ui, ed, shownRun(ui, runs), "", 0);
                ui.menu.open = true;
                ui.menu.x = b.r.x0, ui.menu.y = b.r.y0 - 2;
                ui.menu.hot = 0;
            }

        ui.sourceOpen = source;
        if (source) ui.dialogs.active = Surface::Source;
        if (!list.empty()) listField(ui, ed, g, narrow(list));
        wchar_t exe[2048] = {};
        GetModuleFileNameW(nullptr, exe, 2048);
        const std::u8string folder = (std::filesystem::path(exe).parent_path() / L"schemes").u8string();
        std::vector<std::string> ignored;
        readSchemes(std::string(folder.begin(), folder.end()), ignored);
        for (const Scheme& k : schemes())
            if (wide(k.name) == scheme) ui.prefs.scheme = k.name;
        if (!scheme.empty() && wide(ui.prefs.scheme) != scheme) return report(L"no scheme named " + scheme);
        applyTheme(ui.prefs);
        ui.aboutOpen = about;
        for (size_t k = 0; k < settingPages().size(); ++k)
            if (wide(settingPages()[k]) == settings.substr(0, settings.find(L' '))) ui.settings.page = static_cast<int>(k);
        if (settings.rfind(L"AI", 0) == 0) showProviders(ui, settings);
        ui.settings.open = !settings.empty();
        if (settings == L"Colours") ui.settings.hue = toHsv(theme::kCanvas).h;
        if (!component.empty()) showComponent(ui, ed, component);
        if (browser) {
            ui.gallery.open = true;
            for (const wchar_t c : gallery) ui.gallery.text += static_cast<char>(c);
            const std::vector<GalleryArea> all = galleryAreas("");
            if (std::any_of(all.begin(), all.end(), [&](const GalleryArea& k) { return k.group == ui.gallery.text; })) std::swap(ui.gallery.group, ui.gallery.text);
            ui.gallery.areas = galleryAreas(ui.gallery.text);
            ui.gallery.found = galleryFind(ui.gallery.group, ui.gallery.text);
            ui.gallery.hot = ui.gallery.found.empty() ? -1 : 0;
        }
        if (explorer) showParts(ui, ed, narrow(parts));
        if (finder) {
            ui.finder.open = true;
            for (const wchar_t c : find) ui.finder.text += static_cast<char>(c);
            ui.finder.rows = finderRows(ed.library(), nullptr, ui.finder.text);
            ui.finder.hot = ui.finder.rows.empty() ? -1 : 0;
        }

        // Vectors, not a picture of the window: an .svg or .pdf, or a printer.
        const std::wstring ext = outPath.size() > 4 ? outPath.substr(outPath.size() - 4) : L"";
        const bool vectors = ext == L".svg" || ext == L".pdf";
        if (vectors || !printer.empty()) {
            const Picture pic = plot ? plotPicture(ui, ed, g, runs) : circuitPicture(ui, ed, g);
            if (pic.shapes.empty()) return report(L"there is nothing to draw");
            const std::u8string u8 = std::filesystem::path(outPath).u8string();
            const std::string out8(u8.begin(), u8.end());
            if (printer.empty()) {
                const std::string wrong = writePicture(pic, out8);
                return wrong.empty() ? 0 : report(wide(wrong));
            }
            const HDC dc = CreateDCW(L"WINSPOOL", printer.c_str(), nullptr, nullptr);
            if (dc == nullptr) return report(L"no printer named " + printer);
            const bool printed = printPicture(dc, pic, out8);
            DeleteDC(dc);
            return printed ? 0 : report(L"it could not be printed");
        }

        placeDialogs(ui, ed);
        return savePng(ui, l, ed, g, runs, sizeW, sizeH, scale, outPath);
    }();

    CoUninitialize();
    return code;
}

}  // namespace ohm