// src/app/render_page.cpp - draws the right panel's page of settings (page.h).
#include "page.h"

#include "render_internal.h"
#include "theme.h"

namespace ohm {

namespace {

void centred(ID2D1RenderTarget& rt, StyleCache& sc, const std::string& text, const Rc& r, uint32_t ink, DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_NORMAL) {
    float w = 0, h = 0;
    textSize(sc, wide(text), theme::kFontSmall, weight, w, h);
    drawText(rt, sc, wide(text), r.x0 + (r.w() - w) / 2, r.y0 + (r.h() - h) / 2, ink, theme::kFontSmall, w + 4, weight);
}

}  // namespace

void drawPage(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Editor& e, const Engine& g) {
    drawPageItems(rt, sc, s, e, pageOf(s, e, g, l.props, true).items);
}

void drawPageItems(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const Editor& e, const std::vector<PageItem>& items) {
    const bool mouse = !s.menu.open && !s.finder.open && !s.gallery.open && sourcePart(s, e) < 0;
    for (const PageItem& it : items) {
        const Rc& r = it.r;
        const bool hover = mouse && it.enabled && r.has(s.mouseX, s.mouseY);
        const D2D1_ROUNDED_RECT box = D2D1::RoundedRect(D2D1::RectF(r.x0 + 0.5f, r.y0 + 0.5f, r.x1 - 0.5f, r.y1 - 0.5f), 4, 4);
        switch (it.kind) {
            case PageItem::Kind::Title: {
                float x = r.x0;
                if (it.colour >= 0) {
                    rt.FillEllipse(D2D1::Ellipse({ x + 6, r.y0 + 9 }, 5, 5), sc.brush(rt, theme::traceColor(it.colour)));
                    x += 18;
                }
                drawText(rt, sc, wide(it.text), x, r.y0 + 1, theme::kText, theme::kFont, r.x1 - x, DWRITE_FONT_WEIGHT_SEMI_BOLD);
                break;
            }
            case PageItem::Kind::Close:
                if (hover) rt.FillRoundedRectangle(box, sc.brush(rt, theme::mix(theme::kPanel, theme::kText, 0.14f)));
                centred(rt, sc, it.text, r, hover ? theme::kText : theme::kDim, DWRITE_FONT_WEIGHT_SEMI_BOLD);
                break;
            case PageItem::Kind::Heading:
                rt.DrawLine({ r.x0, r.y0 }, { r.x1, r.y0 }, sc.brush(rt, theme::mix(theme::kPanel, theme::kText, 0.12f)), 1.0f);
                drawText(rt, sc, wide(it.text), r.x0, r.y0 + 5, theme::kText, theme::kFontSmall, r.w(), DWRITE_FONT_WEIGHT_SEMI_BOLD);
                break;
            case PageItem::Kind::Text:
                drawText(rt, sc, wide(it.text), r.x0, r.y0, theme::kDim, theme::kFontSmall, r.w() + 6);
                break;
            case PageItem::Kind::Said:
                drawText(rt, sc, wide(it.text), r.x0, r.y0, theme::kText, theme::kFontSmall, r.w() + 6);
                break;
            case PageItem::Kind::Code:   // on a darker ground, every letter as wide as the next
                rt.FillRectangle({ r.x0, r.y0, r.x1, r.y1 }, sc.brush(rt, theme::mix(theme::kPanel, theme::kText, 0.08f)));
                drawText(rt, sc, wide(it.text), r.x0 + 5, r.y0 + 1, theme::kText, theme::kFontSmall, r.w() - 6, kFixedWidth);
                break;
            case PageItem::Kind::Mine:   // a bar at the left, as beside a quotation
                rt.FillRectangle({ r.x0, r.y0, r.x0 + 2, r.y1 }, sc.brush(rt, theme::kAccent));
                drawText(rt, sc, wide(it.text), r.x0 + 7, r.y0, theme::mix(theme::kText, theme::kAccent, 0.35f), theme::kFontSmall, r.w());
                break;
            case PageItem::Kind::Label:
                drawText(rt, sc, wide(it.text), r.x0, r.y0 + 2, theme::mix(theme::kDim, theme::kText, 0.55f), theme::kFontSmall, r.w());
                break;
            case PageItem::Kind::Chip:
                rt.FillRoundedRectangle(box, sc.brush(rt, it.on ? theme::mix(theme::kPanel, theme::kAccent, 0.32f) : theme::mix(theme::kPanel, theme::kText, hover ? 0.16f : 0.07f)));
                rt.DrawRoundedRectangle(box, sc.brush(rt, it.on ? theme::kAccent : theme::mix(theme::kPanel, theme::kText, 0.22f)), 1.0f);
                centred(rt, sc, it.text, r, it.enabled ? theme::kText : theme::mix(theme::kPanel, theme::kDim, 0.55f));
                break;
            case PageItem::Kind::Box: {
                const bool typing = (s.editPart == kSettingEdit && s.editKey == "page:" + it.cmd.substr(10)) || (s.editPart == kMathEdit && it.cmd.find("formula") != std::string::npos);
                drawValueBox(rt, sc, r, wide(it.text), typing ? BoxLook::Editing : BoxLook::Text, hover);
                break;
            }
            case PageItem::Kind::Drawn:
                if (it.draw) it.draw(rt, sc, r);
                break;
            case PageItem::Kind::Do:
                rt.FillRoundedRectangle(box, sc.brush(rt, theme::mix(theme::kPanel, theme::kText, hover ? 0.13f : 0.05f)));
                drawText(rt, sc, wide(it.text), r.x0 + 8, r.y0 + 4, it.enabled ? theme::kText : theme::kDim, theme::kFontSmall, r.w() - 16);
                drawText(rt, sc, wide(it.note), r.x0 + 8, r.y0 + 19, it.enabled ? theme::kDim : theme::mix(theme::kPanel, theme::kDim, 0.6f), theme::kFontSmall, r.w() - 16);
                break;
        }
    }
}

}  // namespace ohm
