// src/app/render_props.cpp - the text of the properties panel: the title of the selected part or chosen analysis, or
// the short help when nothing is selected.  The rows themselves are buttons (render.cpp).
#include "render_internal.h"
#include "../core/sch_analysis.h"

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

void drawPropsText(ID2D1RenderTarget& rt, StyleCache& sc, const UiState& s, const UiLayout& l, const Editor& e) {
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
        if (analysisParams(a).empty())
            drawText(rt, sc, L"It has no settings.", l.props.x0 + 10, l.props.y0 + 34, theme::kDim, theme::kFontSmall, l.props.w() - 20);
    } else if (sel.empty()) {
        static const struct {
            const wchar_t* key;
            const wchar_t* meaning;
        } kHelp[] = {
            {L"W", L"wire"},
            {L"F", L"fit the view"},
            {L"Space", L"pause the scope"},
            {L"Ctrl+R", L"rotate"},
            {L"Ctrl+M", L"mirror"},
            {L"Del", L"delete"},
            {L"Ctrl+Z", L"undo"},
            {L"Ctrl+Y", L"redo"},
            {L"Esc", L"select"},
            {L"Right click", L"what you can do there"},
        };
        float y = l.props.y0 + 12;
        drawText(rt, sc, L"Click a part to see its properties.", l.props.x0 + 10, y, theme::kDim, theme::kFontSmall,
                 l.props.w() - 20);
        y += 19;
        drawText(rt, sc, L"The most useful keys:", l.props.x0 + 10, y, theme::kDim, theme::kFontSmall,
                 l.props.w() - 20);
        y += 19;
        for (const auto& row : kHelp) {
            drawText(rt, sc, row.key, l.props.x0 + 10, y, theme::kDim, theme::kFontSmall, 64.0f);
            drawText(rt, sc, row.meaning, l.props.x0 + 80, y, theme::kDim, theme::kFontSmall, l.props.w() - 90);
            y += 19;
        }
        y += 6;
        drawText(rt, sc, L"Letters in the palette place parts.", l.props.x0 + 10, y, theme::kDim, theme::kFontSmall,
                 l.props.w() - 20);
    }

}

}  // namespace ohm
