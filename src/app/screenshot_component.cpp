// src/app/screenshot_component.cpp - screenshot_component.h.
#include "screenshot_component.h"

#include "explorer.h"

#include "beside.h"
#include "component_geom.h"
#include "own_component.h"
#include "render_internal.h"  // wide()

#include <filesystem>
#include <fstream>
#include <sstream>

namespace ohm {

void showProviders(UiState& ui, const std::wstring& page) {
    std::vector<std::string> ignored;
    ui.ai.looked = true;
    ui.ai.providers = readServices(readModelText(std::filesystem::path(wide(besideProgram("lib"))) / L"AI services.txt"), ignored);
    if (page != L"AI models") return;
    for (int k = 1; k <= 30; ++k) ui.ai.models.push_back("some-model-" + std::to_string(k));
    ui.ai.says = "It has 30 models. Click the one to use.";
}

namespace {

void showService(UiState& ui, const std::wstring& what) {
    ComponentForm& f = ui.component;
    AiDesk& t = f.ai;
    showProviders(ui, L"");
    if (what == L"ask") return;
    const bool local = what == L"ask-local";
    for (const AiService& s : ui.ai.providers)
        if (serviceLocal(s.url) == local && ui.prefs.aiProvider.empty()) ui.prefs.aiProvider = s.name, ui.prefs.aiAddress = s.url, ui.prefs.aiModel = s.models.empty() ? "" : s.models[0].name;
    f.d.name = "NE5532";
    if (what == L"ask-claude") return;
    Datasheet d;   // as long as the real one
    d.name = "ne5532.pdf";
    d.bytes.assign(1031225, ' ');
    d.pages.assign(23, std::string(1690, ' '));
    t.sheet = std::make_shared<const Datasheet>(std::move(d));
    ui.ai.keyKept = !local;
    t.confirm = what == L"ask-send" ? 1 : 0;
    if (what == L"ask-busy") t.run = 1, t.seconds = 24;
    if (what == L"ask-failed") t.error = statusText(401, "", false, true);
}

}  // namespace

void showComponent(UiState& ui, const Editor& ed, const std::wstring& what) {
    ComponentForm& f = ui.component;
    std::ifstream in(std::filesystem::path(what), std::ios::binary);
    if (in) {
        std::ostringstream text;
        text << in.rdbuf();
        f.d.text = tidySpiceText(text.str());
        f.values = false;
        readComponent(f.d);
        recognizeValues(f);
        checkValues(f, nullptr);
    }
    f.open = true;
    f.ask = !in && what.rfind(L"ask", 0) == 0;
    if (f.ask) showService(ui, what);
    if (what != L"drawing") return;
    f.values = false;
    drawnSheets(f, ed.whole());
    for (int i = 0; i < static_cast<int>(f.sheets.size()); ++i)
        if (!f.sheets[static_cast<size_t>(i)].name.empty()) useSheet(f, i, ed.whole().title);
    f.drawing = true;
}

void showParts(UiState& ui, const Editor& ed, const std::string& text) {
    Explorer& x = ui.explorer;
    x.open = true;
    explorerLook(x, ed.library());
    for (const ExplorerArea& a : x.areas)
        if (a.group == text) x.group = text;
    if (x.group.empty()) x.text = text;
    explorerLook(x, ed.library());
    if (x.hot >= 0) x.uses = explorerUses(x.found[0].part, 4);
}

}  // namespace ohm
