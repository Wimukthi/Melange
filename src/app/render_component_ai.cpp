// src/app/render_component_ai.cpp - draws the words of the component editor's page for an AI: what to do in each step,
// what would be sent and what it costs, how far the question is, and what came of it.
#include "render_component.h"

#include <algorithm>
#include <cmath>

namespace ohm {

namespace {

std::string sizeText(size_t bytes) {
    const double mb = static_cast<double>(bytes) / 1048576;
    if (mb < 0.1) return std::to_string(bytes / 1024 + 1) + " kB";
    const int tenths = static_cast<int>(std::lround(mb * 10));
    return std::to_string(tenths / 10) + "." + std::to_string(tenths % 10) + " MB";
}

std::string sheetText(const Datasheet& d) {
    const std::string pages = d.pages.empty() ? "" : std::to_string(d.pages.size()) + (d.pages.size() == 1 ? " page, " : " pages, ");
    return d.name + " (" + pages + sizeText(d.bytes.size()) + ")";
}

std::string thousands(double n) { return std::to_string(std::max(1L, std::lround(n / 1000))) + ",000"; }

/// Under the steps of a service, and its colour.
std::pair<std::string, uint32_t> serviceSays(const UiState& ui, const AiService& s) {
    const ComponentForm& f = ui.component;
    const AiDesk& t = f.ai;
    if (t.run != 0) {
        const std::string time = std::to_string(static_cast<int>(t.seconds)) + " s";
        if (t.letters > 0) return { "The answer is coming: " + std::to_string(t.letters) + " letters so far, " + time + ".", theme::kAccent };
        return { "It reads the datasheet and thinks" + (t.seconds >= 1 ? ", " + time : std::string()) + "\xE2\x80\xA6 " +
                 (serviceLocal(t.asked.url) ? "On this computer that can take some minutes." : "That takes a minute or two.") + " You can close this window meanwhile.", theme::kAccent };
    }
    if (const std::string wrong = serviceMissing(s, ui.ai.keyKept); !wrong.empty()) return { wrong + ": in Settings, on the page AI.", theme::kError };
    if (t.confirm != 0 && t.sheet != nullptr) {
        const size_t letters = 17000 + (t.confirm == 2 ? 2 * f.answer.size() : 0);
        const auto [low, high] = askCost(s, *t.sheet, letters);
        const auto [least, most] = askTokens(s, *t.sheet, letters);
        return { "This sends " + sheetText(*t.sheet) + " and the question to " + serviceHost(s.url) +
                 (high > 0 ? ". It costs about " + moneyText(low) + " to " + moneyText(high) + " on your account there." : ". That is about " + thousands(least) + " to " + thousands(most) + " tokens to read, charged to your account there.") +
                 (t.sheet->pages.empty() ? " Its pages could not be counted, so it can be more." : "") + " Send it?", theme::kText };
    }
    if (!t.error.empty()) return { t.error, theme::kError };
    return { s.about + (s.claude() ? "" : " It gets the text of the PDF, not its graphs.") + " An AI can misread a datasheet: every value shows its page, and guesses are marked.", theme::kDim };
}

}  // namespace

void drawAsk(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const ComponentGeom& g) {
    const ComponentForm& f = s.component;
    const AiService who = formAi(s);
    std::vector<std::pair<std::string, std::string>> steps = { { "a", "Who reads the datasheet?" }, { "", "Which part is it?" } };
    if (who.name.empty()) {
        steps.push_back({ "b", "Paste the question into an AI chat, such as Claude, ChatGPT or Gemini, and attach the datasheet, best as a PDF." });
        steps.push_back({ "c", "Copy the whole answer in the chat, come back and paste it. Melange fills in the form and measures the model." });
    } else {
        steps.push_back({ "b", "Its datasheet" });
    }
    for (size_t k = 0; k < g.steps.size() && k < steps.size(); ++k) {
        if (!steps[k].first.empty()) drawText(rt, sc, wide(steps[k].first), g.steps[k].x0 - 22, g.steps[k].y0, theme::kAccent, theme::kFont, 18, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        wrapped(rt, sc, steps[k].second, g.steps[k], theme::kText, theme::kFont, 2);
    }
    if (g.sheet.w() > 0) wrapped(rt, sc, f.ai.sheet != nullptr ? sheetText(*f.ai.sheet) : "A PDF, best from the maker's web page", { g.sheet.x0, g.sheet.y0 + 5, g.sheet.x1, g.sheet.y1 }, f.ai.sheet != nullptr ? theme::kText : theme::kDim, theme::kFont, 1);
    const size_t most = static_cast<size_t>(std::max(1.0f, g.help.h() / (theme::kFont + 5)));
    if (!who.name.empty() && (!f.answered || f.ai.run != 0 || f.ai.confirm != 0 || !f.ai.error.empty())) {
        const auto [text, ink] = serviceSays(s, who);
        wrapped(rt, sc, text, g.help, ink, theme::kFont, most);
        return;
    }
    if (!f.answered) {
        wrapped(rt, sc, std::string("Melange sends nothing anywhere: only what you paste yourself goes to the chat. An AI can misread a datasheet, so guesses are marked and every value shows its page: check those that matter.") + std::string(s.ai.providers.empty() || !chosenAi(s).name.empty() ? "" : " With an AI set up in Settings, Melange can ask by itself."),
                g.help, theme::kDim, theme::kFont, most);
        return;
    }
    const std::vector<std::string> bad = askProblems(f);
    if (bad.empty()) {
        const bool all = std::all_of(f.checks.begin(), f.checks.end(), [](const FormCheck& c) { return c.job.done(); });
        wrapped(rt, sc, (all ? "\xE2\x9C\x93  The answer is in the form. " : "Measuring the model\xE2\x80\xA6 ") + f.told, g.help, all ? theme::kAccent : theme::kDim, theme::kFont, most);
        return;
    }
    std::string text = "Not right yet: " + bad[0];
    for (size_t k = 1; k < bad.size(); ++k) text += (text.back() == '.' ? " Also: " : ". Also: ") + bad[k];
    wrapped(rt, sc, text, g.help, theme::kError, theme::kFont, most);
}

}  // namespace ohm
