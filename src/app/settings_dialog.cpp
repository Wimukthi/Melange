// src/app/settings_dialog.cpp - where everything of the Settings and About dialogs is.
#include "ui.h"

#include <algorithm>
#include <cmath>

namespace ohm {

namespace {

Button dialogButton(const Rc& r, const char* kind, const std::string& key, const std::string& label, bool on = false, bool enabled = true) {
    Button b;
    b.act = Act::Dialog;
    b.r = r;
    b.kind = kind;
    b.key = key;
    b.label = label;
    b.on = on;
    b.enabled = enabled;
    return b;
}

constexpr float kColourRow = 24;

}  // namespace

SettingsGeom settingsGeom(const UiState& s) {
    SettingsGeom g;
    const SettingsDialog& d = s.settings;
    const std::vector<std::string>& pages = settingPages();
    const int page = std::clamp(d.page, 0, static_cast<int>(pages.size()) - 1);
    const float w = std::min(880.0f, s.w - 30), h = std::min(600.0f, s.h - 30);
    const float x = (s.w - w) / 2, y = (s.h - h) / 2;
    g.box = { x, y, x + w, y + h };
    for (size_t k = 0; k < pages.size(); ++k) {
        const float py = y + 54 + 36 * static_cast<float>(k);
        g.buttons.push_back(dialogButton({ x + 12, py, x + 162, py + 32 }, "page", std::to_string(k), pages[k], static_cast<int>(k) == page));
    }
    g.buttons.push_back(dialogButton({ x + w - 106, y + h - 44, x + w - 16, y + h - 14 }, "close", "", "Done"));
    const Rc c{ x + 180, y + 54, x + w - 18, y + h - 58 };   // the page
    g.page = c;
    const std::string& name = pages[static_cast<size_t>(page)];
    if (name == "Schemes") {
        constexpr int cols = 4;
        const float cw = (c.w() - 10 * (cols - 1)) / cols, ch = 88;
        g.capacity = std::max(1, static_cast<int>((c.h() + 10) / (ch + 10)));
        g.total = (static_cast<int>(schemes().size()) + cols - 1) / cols;
        g.top = std::clamp(d.top, 0, std::max(0, g.total - g.capacity));
        for (int k = 0; k < static_cast<int>(schemes().size()); ++k) {
            const int row = k / cols - g.top;
            if (row < 0 || row >= g.capacity) continue;
            const float bx = c.x0 + static_cast<float>(k % cols) * (cw + 10), by = c.y0 + static_cast<float>(row) * (ch + 10);
            const std::string& n = schemes()[static_cast<size_t>(k)].name;
            g.buttons.push_back(dialogButton({ bx, by, bx + cw, by + ch }, "scheme", n, n, n == s.prefs.scheme));
        }
    } else if (name == "Colours") {
        const float listW = std::min(290.0f, c.w() * 0.45f);
        g.list = { c.x0, c.y0, c.x0 + listW, c.y1 };
        std::vector<std::pair<std::string, const ColourDef*>> rows;   // a heading has no colour
        for (const ColourDef& cd : colourDefs()) {
            if (rows.empty() || std::string(rows.back().second->group) != cd.group) rows.push_back({ cd.group, nullptr });
            rows.push_back({ cd.label, &cd });
        }
        g.capacity = std::max(1, static_cast<int>(g.list.h() / kColourRow));
        g.total = static_cast<int>(rows.size());
        g.top = std::clamp(d.top, 0, std::max(0, g.total - g.capacity));
        for (int k = g.top; k < std::min(g.total, g.top + g.capacity); ++k) {
            const float ry = g.list.y0 + static_cast<float>(k - g.top) * kColourRow;
            const auto& [label, cd] = rows[static_cast<size_t>(k)];
            const Rc r{ g.list.x0, ry, g.list.x1 - 10, ry + kColourRow - 1 };
            if (cd == nullptr) g.headings.push_back({ r, label });
            else g.buttons.push_back(dialogButton(r, "colour", cd->key, label, d.colour == cd->key));
        }
        const float rx = g.list.x1 + 14;
        const float sq = std::clamp(c.h() - 290, 90.0f, 190.0f);
        g.square = { rx, c.y0 + 26, c.x1, c.y0 + 26 + sq };
        g.hue = { rx, g.square.y1 + 10, c.x1, g.square.y1 + 28 };
        float by = g.hue.y1 + 10;
        g.buttons.push_back(dialogButton({ rx, by, c.x1, by + 28 }, "set", "hex", "Red, green, blue"));
        by += 34;
        const bool own = s.prefs.colours.count(d.colour) != 0;
        const float mid = rx + (c.x1 - rx) / 2;
        g.buttons.push_back(dialogButton({ rx, by, mid - 4, by + 28 }, "act", "resetcolour", "The scheme's colour", false, own));
        g.buttons.push_back(dialogButton({ mid + 4, by, c.x1, by + 28 }, "act", "resetall", "All as in the scheme", false, !s.prefs.colours.empty()));
        by += 34;
        g.buttons.push_back(dialogButton({ rx, by, c.x1, by + 28 }, "set", "savescheme", "Save as a scheme named"));
        by += 36;
        g.preview = { rx, by, c.x1, c.y1 };
    } else if (name == "AI") {
        aiSettingsGeom(s, g);
    } else {
        float ry = c.y0;
        for (const SettingDef& def : settingDefs()) {
            if (def.hidden || name != def.page) continue;
            Button b = dialogButton({ c.x0, ry, c.x1, ry + 32 }, "set", def.key, def.label, def.num != nullptr && s.prefs.*def.num != 0);
            b.tip = def.help;
            g.buttons.push_back(b);
            ry += 38;
        }
        if (name == "Editing") g.buttons.push_back(dialogButton({ c.x0, ry + 6, c.x0 + 190, ry + 38 }, "act", "tips", "Show every tip again", false, !s.prefs.tipsOff.empty()));
        if (name == "Updates") {
            ry += 10;
            g.text = { c.x0, ry + 44, c.x1, c.y1 };
            g.buttons.push_back(dialogButton({ c.x0, ry, c.x0 + 130, ry + 32 }, "act", "check", "Look now", false, !s.update.busy));
            if (!s.update.version.empty())
                g.buttons.push_back(dialogButton({ c.x0 + 140, ry, c.x0 + 340, ry + 32 }, "act", "install", "Install " + s.update.version, true, !s.update.busy));
        }
    }
    return g;
}

SettingsGeom aboutGeom(const UiState& s) {
    SettingsGeom g;
    const float w = 560, h = 310, x = (s.w - w) / 2, y = std::max(15.0f, (s.h - h) * 0.4f);
    g.box = { x, y, x + w, y + h };
    g.preview = { x + 24, y + 26, x + 120, y + 122 };
    g.text = { x + 144, y + 22, x + w - 24, y + h - 60 };
    g.buttons.push_back(dialogButton({ x + 16, y + h - 46, x + 156, y + h - 16 }, "act", "updates", "Updates"));
    g.buttons.push_back(dialogButton({ x + 166, y + h - 46, x + 306, y + h - 16 }, "act", "github", "GitHub page"));
    g.buttons.push_back(dialogButton({ x + w - 106, y + h - 46, x + w - 16, y + h - 16 }, "close", "", "Done"));
    return g;
}

}  // namespace ohm
