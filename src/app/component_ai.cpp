// src/app/component_ai.cpp - where everything of the component editor's page for an AI is: a chat by copy and paste, or a
// service that Melange asks itself.
#include "component_geom.h"

#include <algorithm>

namespace ohm {

void askGeom(const UiState& s, ComponentGeom& g, float x0, float x1, float y, float bottom) {
    const ComponentForm& f = s.component;
    const AiDesk& t = f.ai;
    const AiService* who = t.service();
    const bool low = bottom - y < 330;   // a small window: the words get less room
    const float gap = low ? 5.0f : 16.0f, bx = x0 + 22, bw = std::min(210.0f, (x1 - bx) * 0.5f), half = bx + (x1 - bx) * 0.56f;
    const auto words = [&](float from, float to, float top, float h) { g.steps.push_back({ from, top, to, top + h }); };
    const auto button = [&](const Rc& r, const char* key, const std::string& label, const std::string& tip, bool on = false, bool can = true) { g.buttons.push_back(dialogButton(r, "comp", key, label, tip, on, can)); };
    const auto box = [&](const Rc& r, const char* key) { g.buttons.push_back(dialogButton(r, "box", key, "")); };
    g.status = { x0, bottom - 18, x1, bottom };
    const bool wrong = f.answered && !askProblems(f).empty();
    // Who, and which part.
    words(bx, half - 8, y, 18);
    words(half, x1, y, 18);
    button({ bx, y + 20, half - 8, y + 48 }, "who", (who == nullptr ? std::string("Any AI chat") : who->name) + "   \xE2\x96\xBE", "A chat you copy the question into, or a service that Melange asks for you");
    box({ half, y + 20, x1, y + 48 }, "part");
    y += 48 + gap;
    if (who == nullptr) {
        words(bx, x1, y, 36);
        button({ bx, y + 40, bx + bw, y + 70 }, "question", "Copy the question", "Puts it on the clipboard. It asks for the figures Melange needs, in a form Melange can read", !f.asked && !f.answered);
        y += 70 + gap;
        words(bx, x1, y, 36);
        button({ bx, y + 40, bx + bw, y + 70 }, "answer", "Paste the answer", "Reads the answer you copied from the chat (Ctrl+V)", f.asked);
        y += 70 + gap;
        g.help = { x0, y, x1, bottom - 36 };
        if (wrong) {
            g.help.y1 = bottom - 54;
            button({ bx, bottom - 50, bx + bw, bottom - 20 }, "correct", "Copy a correction", "Asks the same chat to put these things right; then paste its new answer", !f.asked);
        }
        return;
    }
    const bool busy = t.run != 0;
    words(bx, x1, y, 18);
    button({ bx, y + 20, bx + bw, y + 48 }, "pdf", t.sheet != nullptr ? "Another PDF\xE2\x80\xA6" : "Choose the PDF\xE2\x80\xA6", "The maker's datasheet, from its web page. Nothing is sent yet", t.sheet == nullptr, !busy);
    g.sheet = { bx + bw + 12, y + 20, x1, y + 48 };
    y += 48 + gap;
    // Where the server is and the key for it.
    float kx = bx;
    if (who->address) {
        words(bx, half - 8, y, 18);
        box({ bx, y + 20, half - 8, y + 48 }, "aiurl");
        kx = half;
    }
    words(kx, x1, y, 18);
    const float forget = t.keyKept ? 72.0f : 0.0f;
    box({ kx, y + 20, x1 - forget, y + 48 }, "aikey");
    if (t.keyKept) button({ x1 - 66, y + 20, x1, y + 48 }, "aiforget", "Forget", "Windows forgets this key");
    y += 48 + gap;
    // Ask, once more before it sends, stop.
    const std::string name = who->name.substr(0, who->name.find(' ')) == "A" ? "it" : who->name;
    if (busy) {
        button({ bx, y, bx + bw, y + 30 }, "aistop", "Stop", "Breaks off the question");
    } else if (t.confirm != 0) {
        button({ bx, y, bx + bw, y + 30 }, "aisend", "Yes, send it", "Sends it now, on your account", true);
        button({ bx + bw + 8, y, std::min(x1, bx + 2 * bw + 8), y + 30 }, "aino", "Don't send", "Nothing is sent");
    } else {
        const bool ready = t.sheet != nullptr && (t.keyKept || !who->keyNeeded);
        button({ bx, y, bx + bw, y + 30 }, "aiask", "Ask " + name, serviceLocal(t.url) ? "The model reads the datasheet and fills in the form" : "Shows first what is sent and about what it costs", ready && !wrong);
        if (wrong) button({ bx + bw + 8, y, std::min(x1, bx + 2 * bw + 8), y + 30 }, "aicorrect", "Ask to correct it", "Sends the datasheet again with what is not right yet", true);
    }
    y += 30 + (low ? 4.0f : 14.0f);
    g.help = { x0, y, x1, bottom - 18 };
}

}  // namespace ohm
