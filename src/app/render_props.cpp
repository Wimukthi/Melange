// src/app/render_props.cpp - the text of the properties panel: the title of the selected part or chosen analysis, or
// the short help when nothing is selected.  The rows themselves are buttons (render.cpp).
#include "render_internal.h"
#include "../core/sch_analysis.h"
#include "overview.h"
#include "page.h"

namespace ohm {

namespace {

/// The name of a part for the properties title: the title of its type.
std::wstring partName(Part::Type type, const std::string& typeName) {
    if (type == Part::Type::Ground) return L"Ground";
    if (type == Part::Type::Probe) return L"Probe";
    if (type == Part::Type::Label) return L"Net label";
    if (type == Part::Type::Note) return L"Text note";
    if (const TypeInfo* ti = findType(typeName)) return wide(ti->title);
    return L"Part";
}

}  // namespace

void drawPropsText(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Editor& e, const Engine& g) {
    if (!pageTopic(s, e).empty()) return drawPage(rt, sc, s, l, e, g);
    const std::vector<int>& sel = e.selectedParts();
    if (sel.size() == 1 && sel[0] >= 0 && sel[0] < static_cast<int>(e.doc().parts.size())) {
        const Part& q = e.doc().parts[static_cast<size_t>(sel[0])];
        std::wstring title = isPort(q) ? L"Port" : isBlock(q) ? L"Sheet block" : partName(q.type, q.comp.type);
        title += L" ";
        title += wide(q.comp.id);
        drawText(rt, sc, title, l.props.x0 + 10, l.props.y0 + 9, theme::kText, theme::kFont, l.props.w() - 20);
    } else if (const PanelTarget t = panelTarget(s, e); t.analysis >= 0) {
        const Analysis& a = e.doc().analyses[static_cast<size_t>(t.analysis)];
        drawText(rt, sc, wide(std::string("Analysis: ") + analysisName(a.type)), l.props.x0 + 10, l.props.y0 + 9, theme::kText, theme::kFont,
                 l.props.w() - 20);
    }
    drawPageItems(rt, sc, s, e, panelRows(s, e, l.props).items);   // an analysis: Parts and Repeat it
    {   // the overview, or what there is to say below the fields
        for (const OverviewRow& r : overviewRows(s, e, g, l.props)) {
            switch (r.kind) {
                case OverviewRow::Kind::Title:
                    drawText(rt, sc, r.text, r.r.x0 + 2, r.r.y0 + 3, theme::kText, theme::kFont, r.r.w() - 4);
                    break;
                case OverviewRow::Kind::Heading:
                    drawText(rt, sc, r.text, r.r.x0 + 2, r.r.y0 + 8, theme::mix(theme::kDim, theme::kText, 0.5), theme::kFontSmall, r.r.w() - 4,
                             DWRITE_FONT_WEIGHT_SEMI_BOLD);
                    break;
                case OverviewRow::Kind::Text:
                    drawText(rt, sc, r.text, r.r.x0 + 2, r.r.y0 + 2, theme::kDim, theme::kFontSmall, r.r.w() - 4);
                    break;
                case OverviewRow::Kind::Key:
                    drawText(rt, sc, r.text, r.r.x0 + 2, r.r.y0 + 2, theme::kDim, theme::kFontSmall, 74.0f);
                    drawText(rt, sc, r.value, r.r.x0 + 78, r.r.y0 + 2, theme::kDim, theme::kFontSmall, r.r.w() - 80);
                    break;
                case OverviewRow::Kind::Row:
                    break;   // a button: drawOverviewRow
            }
        }
    }
}

void drawOverviewRow(ID2D1RenderTarget& rt, StyleCache& sc, const Button& b, bool hover) {
    rt.FillRectangle(D2D1::RectF(b.r.x0, b.r.y0, b.r.x1, b.r.y1), sc.brush(rt, theme::mix(theme::kPanel, theme::kText, hover ? 0.10f : 0.04f)));
    float x = b.r.x0 + 6;
    if (b.on) {   // a check: a dot, red for an error (kind "e"), amber for a warning
        rt.FillEllipse(D2D1::Ellipse({x + 3, b.r.y0 + b.r.h() / 2}, 3.0f, 3.0f), sc.brush(rt, b.kind == "w" ? theme::kWarning : theme::kError));
        x += 12;
    }
    float vw = 0, vh = 0;
    const std::wstring value = wide(b.shortcut);
    if (!value.empty()) {
        textSize(sc, value, theme::kFontSmall, DWRITE_FONT_WEIGHT_NORMAL, vw, vh);
        drawText(rt, sc, value, b.r.x1 - 6 - vw, b.r.y0 + (b.r.h() - vh) / 2, theme::kValue, theme::kFontSmall, vw + 2);
        vw += 10;
    }
    const std::wstring label = wide(b.label);
    float lw = 0, lh = 0;
    textSize(sc, label, theme::kFontSmall, DWRITE_FONT_WEIGHT_NORMAL, lw, lh);
    drawText(rt, sc, label, x, b.r.y0 + (b.r.h() - lh) / 2, b.key == "messages" ? theme::kAccent : theme::kText, theme::kFontSmall,
             b.r.x1 - 6 - vw - x);
}

}  // namespace ohm
