// src/app/screenshot.cpp - --screenshot (SPEC.md): strict options, one frame offscreen into a PNG, no window.
#include "../core/sch_deck.h"
#include "app.h"
#include "beside.h"
#include "picture.h"
#include "render_internal.h"
#include "viewer.h"
#include "../core/sch_analysis.h"

#include <d2d1.h>
#include <d2d1helper.h>
#include <dwrite.h>
#include <objidl.h>
#include <wincodec.h>
#include <wrl/client.h>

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

/// Checks an HRESULT, reporting it and returning 1 when it failed.
#define HR(...) \
    do { \
        const HRESULT hr_ = (__VA_ARGS__); \
        if (FAILED(hr_)) { \
            fwprintf(stderr, L"Melange: line %d failed (0x%08X)\n", __LINE__, hr_); \
            return 1; \
        } \
    } while (0)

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
    std::vector<std::wstring> sets;   // --set key=value: settings
    int mouseX = -1, mouseY = -1;
    std::wstring outPath, find, sheet, settings, scheme, exampleKey, filePath, tab = L"scope", selectId, simulate, printer;
    bool plot = false;   // --tab or --simulate given: a vector picture is of the plot
    bool haveExample = false, haveSelect = false, haveFile = false, cursors = false, menu = false, finder = false, source = false, about = false;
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
            }
        } else if (a == L"--simulate") {   // the Results tab with this analysis (op tran ac dc noise tf sens), run
            need(simulate);
            plot = true;
            if (err.empty()) tab = L"results";
        } else if (a == L"--printer") {   // prints on it, into the output path when it makes files
            need(printer);
        } else if (a == L"--cursors") {   // the cursors on: the scope's, or the Results viewer's
            cursors = true;
        } else if (a == L"--find") {   // the part search, with this text
            need(find);
            finder = true;
        } else if (a == L"--settings") {   // the Settings dialog at this page
            need(settings);
        } else if (a == L"--about") {
            about = true;
        } else if (a == L"--scheme") {     // a colour scheme of the folder schemes
            need(scheme);
        } else if (a == L"--set") {   // a setting, key=value
            need(sets.emplace_back());
        } else if (a == L"--sheet") {   // into the sheet of this block (X1, or X1.X2)
            need(sheet);
        } else if (a == L"--source") {   // the waveform editor of the source chosen with --select
            source = true;
        } else if (a == L"--menu") {   // the context menu of the --select part (else of the sheet)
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
            // A box of zero width at the part's centre selects exactly that part.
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
        const std::vector<ScopeStats> stats = sampleMeasures(g, sch.measures, 10);

        UiState ui;
        ui.w = static_cast<float>(sizeW);
        ui.h = static_cast<float>(sizeH);
        ui.scopeShare = 0.35f;
        ui.mouseX = static_cast<float>(mouseX);
        ui.mouseY = static_cast<float>(mouseY);
        ui.animation = 0.0;
        ui.tab = tab == L"bode" ? Tab::Bode : tab == L"results" ? Tab::Results : tab == L"messages" ? Tab::Messages : Tab::Scope;
        ui.checks = circuitChecks(sch, g);
        ui.measures = sch.measures;
        ui.measureStats = stats;
        ui.cursors.time = ui.cursors.volts = cursors;
        std::vector<SimRun> runs;
        if (ui.tab == Tab::Results) {   // the chosen analysis (added when there is none of that type), run
            Schematic withRun = ed.doc();
            int chosen = withRun.analyses.empty() ? -1 : 0;
            if (!simulate.empty()) {
                chosen = -1;
                for (Analysis::Type t : { Analysis::Type::OP, Analysis::Type::DC, Analysis::Type::AC, Analysis::Type::Tran, Analysis::Type::Noise,
                                          Analysis::Type::TF, Analysis::Type::Sens })
                    if (simulate == wide(analysisKeyword(t))) {
                        for (size_t k = 0; k < withRun.analyses.size() && chosen < 0; ++k)
                            if (withRun.analyses[k].type == t) chosen = static_cast<int>(k);
                        if (chosen < 0) {
                            withRun.analyses.push_back(defaultAnalysis(t, withRun));
                            chosen = static_cast<int>(withRun.analyses.size()) - 1;
                        }
                    }
                if (chosen < 0) return report(L"--simulate must be op, tran, ac, dc, noise, tf or sens");
                ed.load(withRun);
            }
            ui.analysis = chosen;
            if (chosen >= 0) {
                SimRun r;
                r.id = 1;
                r.analysis = chosen;
                r.title = analysisSummary(withRun.analyses[static_cast<size_t>(chosen)]);
                r.type = withRun.analyses[static_cast<size_t>(chosen)].type;
                r.running = false;
                try {
                    r.data = runSchematic(withRun, withRun.analyses[static_cast<size_t>(chosen)]);
                } catch (const CircuitError& e) {
                    r.error = e.what();
                }
                runs.push_back(std::move(r));
                syncViewer(ui.view, &runs.back(), withRun);
                if (cursors && viewerShown(ui.view)) setCursors(ui.view, runs.back().data, true);
            }
            if (!haveSelect) ed.clearSelection();
        }

        BodeData bode;
        if (ui.tab == Tab::Bode) bode = computeBode(sch);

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

        ui.sourceOpen = source;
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
            if (wide(settingPages()[k]) == settings) ui.settings.page = static_cast<int>(k);
        ui.settings.open = !settings.empty();
        if (settings == L"Colours") ui.settings.hue = toHsv(theme::kCanvas).h;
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
            const Picture pic = plot ? plotPicture(ui, ed, g, bode, runs) : circuitPicture(ui, ed, g);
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

        // The WIC bitmap at the physical size, and the software render target at the scaled DPI.
        const uint32_t pixW = static_cast<uint32_t>(std::lround(sizeW * scale));
        const uint32_t pixH = static_cast<uint32_t>(std::lround(sizeH * scale));
        const float dpi = static_cast<float>(96.0 * scale);

        ComPtr<IWICImagingFactory> wic;
        HR(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)));
        ComPtr<IWICBitmap> bitmap;
        HR(wic->CreateBitmap(pixW, pixH, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bitmap));

        ComPtr<ID2D1Factory> d2d;
        HR(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory),
                             reinterpret_cast<void**>(d2d.GetAddressOf())));
        const D2D1_RENDER_TARGET_PROPERTIES rtProps = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), dpi, dpi);
        ComPtr<ID2D1RenderTarget> rt;
        HR(d2d->CreateWicBitmapRenderTarget(bitmap.Get(), rtProps, &rt));
        rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);

        Renderer renderer;
        if (!renderer.draw(*rt.Get(), ui, l, ed, g, bode, runs)) return report(L"drawing failed");

        // Encode the bitmap as a PNG.
        ComPtr<IStream> stream;
        HR(CreateStreamOnHGlobal(nullptr, TRUE, &stream));
        ComPtr<IWICBitmapEncoder> encoder;
        HR(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder));
        HR(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache));
        ComPtr<IWICBitmapFrameEncode> frame;
        HR(encoder->CreateNewFrame(&frame, nullptr));
        HR(frame->Initialize(nullptr));
        HR(frame->SetSize(pixW, pixH));
        HR(frame->SetResolution(static_cast<double>(dpi), static_cast<double>(dpi)));
        HR(frame->WriteSource(bitmap.Get(), nullptr));
        HR(frame->Commit());
        HR(encoder->Commit());

        LARGE_INTEGER zero = {};
        HR(stream->Seek(zero, STREAM_SEEK_SET, nullptr));
        STATSTG st = {};
        HR(stream->Stat(&st, STATFLAG_NONAME));
        std::string bytes(static_cast<size_t>(st.cbSize.QuadPart), '\0');
        ULONG got = 0;
        HR(stream->Read(&bytes[0], static_cast<ULONG>(bytes.size()), &got));
        bytes.resize(got);

        const HANDLE file = CreateFileW(outPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                        FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return report(L"cannot create " + outPath);
        DWORD written = 0;
        const BOOL ok = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
        CloseHandle(file);
        if (!ok || written != bytes.size()) return report(L"cannot write " + outPath);
        return 0;
    }();

    CoUninitialize();
    return code;
}

}  // namespace ohm