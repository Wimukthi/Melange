// tests/test_export.cpp - the circuit and the plots as pictures: recorded, written as SVG and PDF, painted, printed.
#include "../src/app/app.h"
#include "../src/app/picture.h"
#include "../src/app/settings.h"
#include "../src/app/theme.h"
#include "check.h"
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <windows.h>
using namespace ohm;
namespace {
struct Fake : Host {
    std::string path, suggested; int prints = 0; Printed answer = Printed::Done; Picture printed;
    std::string askOpen() override { return {}; }
    std::string askSaveAs(const std::string&) override { return {}; }
    std::string askPicture(const std::string& s) override { suggested = s; return path; }
    Printed print(const Picture& p) override { ++prints; printed = p; return answer; }
    Answer askUnsaved(const std::string&) override { return Answer::Discard; }
    void showEdit(const Rc&, const std::string&) override {}
    void hideEdit() override {}
};
struct Person {
    Fake h; App a{h};
    Person() { std::vector<std::string> w; readSchemes(std::string(MELANGE_SOURCE) + "/schemes", w); applyTheme(Settings{}); a.resize(1600, 1000); }
    ~Person() { applyTheme(Settings{}); }
    Picture circuit() { return circuitPicture(a.ui, a.ed, a.eng); }
    Picture plot() { return plotPicture(a.ui, a.ed, a.eng, a.bode, a.runs); }
};
bool has(const Picture& p, const std::wstring& t) { return std::any_of(p.texts.begin(), p.texts.end(), [&](const PicText& x) { return x.text.find(t) != std::wstring::npos; }); }
bool inside(const Picture& p) {
    for (const PicShape& s : p.shapes) for (const PicPt& q : s.pts) if (!s.clipped && (q.x < 0 || q.y < 0 || q.x > p.w || q.y > p.h)) return false;
    return true;
}
/// Every shape's points are as many as its ops say.
bool sound(const Picture& p) {
    for (const PicShape& s : p.shapes) {
        size_t n = 0;
        for (const char op : s.ops) n += op == 'Z' ? 0 : op == 'C' ? 3 : 1;
        if (n != s.pts.size() || s.ops.empty() || s.ops[0] != 'M') return false;
    }
    return true;
}
std::string temp(const char* name) { const std::u8string u = (std::filesystem::temp_directory_path() / name).u8string(); return std::string(u.begin(), u.end()); }
std::string read(const std::string& path) { std::ifstream in(std::filesystem::path(std::u8string(path.begin(), path.end())), std::ios::binary); std::ostringstream o; o << in.rdbuf(); return o.str(); }
size_t count(const std::string& s, const std::string& what) { size_t n = 0; for (size_t i = 0; (i = s.find(what, i)) != std::string::npos; i += what.size()) ++n; return n; }
}  // namespace

TEST(export_circuit) {
    Person p;
    const uint32_t canvas = theme::kCanvas, part = theme::kPart;
    const Picture pic = p.circuit();
    CHECK(pic.shapes.size() > 40 && pic.w > 100 && pic.h > 100 && pic.background == 0xFFFFFFFFu);
    CHECK(sound(pic) && inside(pic) && has(pic, L"Q1"));
    CHECK(theme::kCanvas == canvas && theme::kPart == part);   // the window's colours are back
    for (const PicShape& s : pic.shapes) if (theme::lightness(s.colour) > 0.75) { CHECK_MSG(false, "light ink on white"); break; }
    // Neither the zoom nor the selection nor the mouse shows.
    const std::string before = pictureSvg(pic);
    p.a.ui.zoom = 40; p.a.ui.originX = -500; p.a.ui.mouseX = p.a.ui.mouseY = 500; p.a.ed.selectAll(); p.a.ui.boxing = true;
    CHECK(pictureSvg(p.circuit()) == before);
    // As on the screen, when asked for.
    p.a.ui.prefs.exportColours = 1;
    CHECK(p.circuit().background == theme::kCanvas);
    // Every example can be drawn.
    p.a.ui.prefs.exportColours = 0;
    for (const Example& e : examples()) { p.a.openExample(e.key); const Picture q = p.circuit(); CHECK_MSG(q.shapes.size() > 5 && sound(q) && inside(q), e.key); }
    p.a.newFile();
    CHECK(p.circuit().shapes.empty() && p.plot().shapes.empty());
}

TEST(export_plots) {
    Person p;
    for (int i = 0; i < 30; ++i) p.a.tick(0.05);
    Picture pic = p.plot();
    CHECK(sound(pic) && pic.w == 1120 && has(pic, L"/div") && has(pic, L"min "));
    CHECK(std::any_of(pic.shapes.begin(), pic.shapes.end(), [](const PicShape& s) { return s.clipped; }));
    p.a.command(Act::TabBode);
    CHECK(p.plot().shapes.empty() || has(p.plot(), L"dB"));   // not computed yet, or there
    p.a.waitForJobs(); p.a.tick(0.02);
    pic = p.plot();
    CHECK(sound(pic) && has(pic, L"dB"));
    CHECK(std::any_of(pic.shapes.begin(), pic.shapes.end(), [](const PicShape& s) { return !s.dash.empty() && s.pts.size() > 20; }));   // the phase is one dashed line
    p.a.simulate(Analysis::Type::AC); p.a.waitForJobs(); p.a.tick(0.02);
    pic = p.plot();
    CHECK(sound(pic) && pic.w == 1120 && pic.shapes.size() > 30);
    p.a.simulate(Analysis::Type::OP); p.a.waitForJobs(); p.a.tick(0.02);
    pic = p.plot();   // a table
    CHECK(sound(pic) && inside(pic) && has(pic, L"V("));
}

TEST(export_svg) {
    Person p;
    Picture pic = p.circuit();
    pic.title = "a < b & c";
    const std::string svg = pictureSvg(pic);
    CHECK(svg.rfind("<?xml", 0) == 0 && svg.find("a &lt; b &amp; c") != std::string::npos && svg.size() > 5000);
    CHECK(count(svg, "<path ") == pic.shapes.size() && svg.find("nan") == std::string::npos && svg.find("inf") == std::string::npos);
    Picture q;
    q.w = q.h = 10;
    PicShape s;
    s.ops = "MLC"; s.pts = { {1, 2}, {3.456f, 4}, {5, 5}, {6, 6}, {7, 7} }; s.fill = false; s.width = 1.5f; s.colour = 0x80FF0000u; s.dash = { 3, 2 }; s.clipped = true; s.clip = { 0, 0, 5, 5 };
    q.shapes = { s };
    const std::string one = pictureSvg(q);
    CHECK(one.find("<path d=\"M1 2L3.46 4C5 5 6 6 7 7\" stroke=\"#FF0000\" stroke-opacity=\"0.5\" fill=\"none\" stroke-width=\"1.5\"") != std::string::npos);
    CHECK(one.find("stroke-dasharray=\"3 2\"") != std::string::npos && one.find("clip-path=\"url(#c1)\"") != std::string::npos && count(one, "<g ") == count(one, "</g>"));
}

TEST(export_pdf) {
    Person p;
    const Picture pic = p.circuit();
    const std::string pdf = picturePdf(pic);
    CHECK(pdf.rfind("%PDF-1.4", 0) == 0 && pdf.find("%%EOF") == pdf.size() - 6);
    const size_t xref = static_cast<size_t>(std::atoi(pdf.c_str() + pdf.find("startxref") + 10));
    CHECK(pdf.compare(xref, 4, "xref") == 0);
    for (int k = 1; k <= 6; ++k) {   // every object is where the table says
        const size_t at = static_cast<size_t>(std::atoll(pdf.c_str() + xref + 9 + 20 * static_cast<size_t>(k)));
        CHECK(pdf.compare(at, 7, std::to_string(k) + " 0 obj") == 0);
    }
    const size_t start = pdf.find("stream\n") + 7, length = static_cast<size_t>(std::atoi(pdf.c_str() + pdf.find("/Length ") + 8));
    CHECK(pdf.compare(start + length, 10, "\nendstream") == 0);
    const std::string body = pdf.substr(start, length);
    CHECK(count(body, "q ") == count(body, "Q\n") && body.find("(Q1) Tj") != std::string::npos);
}

TEST(export_commands) {
    Person p;
    CHECK(!p.a.exportPicture(false));   // cancelled
    CHECK(p.h.suggested.size() > 4 && p.h.suggested.substr(p.h.suggested.size() - 4) == ".pdf");
    p.h.path = temp("melange-test.svg");
    CHECK(p.a.exportPicture(false) && !p.a.ui.messageIsError && read(p.h.path).find("<svg") != std::string::npos);
    p.h.path = temp("melange-test.PDF");
    CHECK(p.a.exportPicture(false) && read(p.h.path).rfind("%PDF", 0) == 0);
    p.h.path = temp("melange-test.xyz");
    CHECK(!p.a.exportPicture(false) && p.a.ui.messageIsError);
    p.h.path = temp("no-such-folder/x.pdf");
    CHECK(!p.a.exportPicture(false) && p.a.ui.messageIsError);
    for (const char* n : { "melange-test.svg", "melange-test.PDF" }) { std::error_code e; std::filesystem::remove(std::filesystem::temp_directory_path() / n, e); }
    CHECK(p.a.key('P', { true, false, false }, false) && p.h.prints == 1 && p.h.printed.shapes.size() > 40);
    p.h.answer = Host::Printed::Failed;
    CHECK(!p.a.printPicture(false) && p.a.ui.messageIsError);
    p.a.newFile();
    p.h.prints = 0;
    CHECK(!p.a.printPicture(false) && !p.a.printPicture(true) && p.h.prints == 0 && p.a.ui.messageIsError);
}

TEST(export_paint) {   // what a printer gets, on a bitmap
    Person p;
    const Picture pic = p.circuit();
    const int w = static_cast<int>(pic.w), h = static_cast<int>(pic.h);
    const HDC dc = CreateCompatibleDC(nullptr);
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof info.bmiHeader; info.bmiHeader.biWidth = w; info.bmiHeader.biHeight = -h; info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    const HBITMAP bmp = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    CHECK(bmp != nullptr && bits != nullptr);
    if (bits == nullptr) return;
    const HGDIOBJ old = SelectObject(dc, bmp);
    const RECT all = { 0, 0, w, h };
    FillRect(dc, &all, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
    paintPicture(dc, pic, 0, 0, 1);
    GdiFlush();
    int dark = 0, edge = 0;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if ((static_cast<const uint32_t*>(bits)[y * w + x] & 0xFFu) < 128) { ++dark; if (x < 10 || y < 10 || x >= w - 10 || y >= h - 10) ++edge; }
    CHECK_MSG(dark > 1000 && dark < w * h / 4, std::to_string(dark));
    CHECK(edge == 0);   // the margin stays white
    SelectObject(dc, old);
    DeleteObject(bmp);
    DeleteDC(dc);
}
