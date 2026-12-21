// src/app/values.cpp - values.h: the rows of the scope's table of values, their numbers and their places.
#include "values.h"

#include "engine_channels.h"
#include "engine_measure.h"
#include "scope_cursors.h"
#include "theme.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace ohm {

namespace {

constexpr float kGap = 14, kNarrowest = 430, kForStatistics = 560;
const double kNone = std::numeric_limits<double>::quiet_NaN();

/// The curve of that name; -1 without one that has points.
int curveOf(const ValueSource* src, const std::string& name) {
    if (src == nullptr || src->t == nullptr) return -1;
    for (size_t k = 0; k < src->t->curves.size(); ++k)
        if (src->t->curves[k].probe == name && !src->t->curves[k].points.empty()) return static_cast<int>(k);
    return -1;
}

/// The scope's traces: the probes, maths and references, each with its name written out.
struct Named {
    std::string id, name;
    bool shown = true;
};
std::vector<Named> tracesOf(const UiState& s, const Schematic& whole, const std::vector<std::string>& probes) {
    std::vector<Named> out;
    for (const std::string& id : probes) {
        const Channel c = channelFor(whole, id);
        out.push_back({ id, traceName(id, c), c.shown });
    }
    if (probes.empty()) return out;
    for (const ScopeMath& m : s.maths)
        if (m.op != ScopeMath::Op::FFT) out.push_back({ m.name, m.name + " = " + mathLabel(m, mathSources(s, probes, m.name)), m.shown });
    for (const ScopeRef& r : s.refs) out.push_back({ r.name, refLabel(s.refs, r.name), r.shown });
    return out;
}

std::string topicOf(const UiState& s, const std::string& trace) {   // the command that opens a trace's settings
    if (mathNamed(s, trace) != nullptr) return "page:open|math:" + trace;
    for (const ScopeRef& r : s.refs)
        if (r.name == trace) return "page:open|refs";
    return "page:open|ch:" + trace;
}

}  // namespace

std::vector<ValueBlock> valueBlocks(const UiState& s, const Schematic& whole, const std::vector<std::string>& probes, const ValueSource* src) {
    std::vector<ValueBlock> out;
    const std::vector<Named> traces = tracesOf(s, whole, probes);
    if (s.prefs.scopeValues != 0 && !traces.empty()) {
        ValueBlock b;
        b.title = "Trace";
        b.heads = { "Minimum", "Maximum", "Peak to peak", "Mean", "Frequency" };
        for (const auto& [id, name, shown] : traces) {
            ValueRow row{ name, id, {}, topicOf(s, id), "What " + id + " does on the screen now; click for its settings", !shown };
            if (const int k = shown ? curveOf(src, id) : -1; k >= 0) {
                const size_t at = static_cast<size_t>(k);
                const Measurement m = shownMeasurement(src->t->curves[at], src->t->views[at]);
                const char* unit = unitOf(src->t->chans[at]);
                const double pp = m.max - m.min, noise = std::max(1e-9, 1e-5 * pp);
                const auto text = [&](double v) { return measureText(std::abs(v) < noise ? 0.0 : v, MeasureUnit::Value, unit); };
                row.cells = { text(m.min), text(m.max), measureText(pp, MeasureUnit::Value, unit), text(m.mean), measureText(m.hasFreq ? m.freq : kNone, MeasureUnit::Freq, nullptr) };
            }
            b.rows.push_back(std::move(row));
        }
        out.push_back(std::move(b));
    }
    if (!s.measures.empty()) {
        ValueBlock b;
        b.kind = ValueBlock::Kind::Measured;
        b.title = "Measured";
        b.heads = { "Now", "Mean", "Minimum", "Maximum" };
        for (size_t i = 0; i < s.measures.size(); ++i) {
            const ScopeMeasure& m = s.measures[i];
            const MeasureInfo* info = measureInfo(m.kind);
            if (info == nullptr) continue;
            ValueRow row{ m.probe + " " + info->label, m.probe, {}, "page:src|" + m.probe, std::string(info->tip) };
            if (info->two) row.name = std::string(info->label) + " " + m.probe + " \xE2\x86\x92 " + m.probe2;
            if (src != nullptr && src->t != nullptr) {
                const int k = curveOf(src, m.probe);
                const std::string unit = k >= 0 ? unitOf(src->t->chans[static_cast<size_t>(k)]) : unitOf(scopeChannel(s, whole, m.probe));
                const ScopeStats st = i < s.measureStats.size() ? s.measureStats[i] : ScopeStats{};
                const bool any = st.n > 0;
                for (const double v : { measureNow(m, src->t->curves, src->perDiv), any ? st.mean : kNone, any ? st.min : kNone, any ? st.max : kNone, st.n > 1 ? st.sdev() : kNone })
                    row.cells.push_back(measureText(v, info->unit, unit.c_str()));
                row.cells.push_back(std::to_string(st.n));
            }
            b.rows.push_back(std::move(row));
        }
        out.push_back(std::move(b));
    }
    const ScopeCursors& c = s.cursors;
    if ((c.time || c.volts) && !s.xy.on && !traces.empty()) {
        ValueBlock b;
        b.kind = ValueBlock::Kind::Cursors;
        b.title = "Cursor lines";
        b.heads = { "Line 1", "Line 2", "Difference", "As a frequency" };
        CursorReading r;
        const bool have = src != nullptr && src->t != nullptr;
        if (have) r = cursorReading(c, src->t->curves, src->t->chans, src->t->views, src->perDiv, src->zeroDiv);
        const std::string open = "page:open|cursors";
        if (c.time) {
            ValueRow row{ "Time at X1, X2", "", {}, open, "From the trigger point; drag the upright lines over the screen" };
            const double dt = r.t2 - r.t1;
            if (have) row.cells = { measureText(r.t1, MeasureUnit::Time, nullptr), measureText(r.t2, MeasureUnit::Time, nullptr), measureText(dt, MeasureUnit::Time, nullptr),
                                    measureText(dt != 0 ? 1 / std::abs(dt) : kNone, MeasureUnit::Freq, nullptr) };
            b.rows.push_back(std::move(row));
            for (const auto& [id, name, shown] : traces) {
                ValueRow at{ name, id, {}, open, id + " where the upright lines are", !shown };
                for (const CursorReading::Row& q : r.rows)
                    if (q.probe == id) at.cells = { measureText(q.v1, MeasureUnit::Value, q.unit), measureText(q.v2, MeasureUnit::Value, q.unit), measureText(q.v2 - q.v1, MeasureUnit::Value, q.unit) };
                b.rows.push_back(std::move(at));
            }
        }
        if (c.volts) {
            std::string on;   // as cursorSource: the chosen one when it is shown, else the first shown
            for (const auto& [id, name, shown] : traces)
                if (shown && (on.empty() || id == c.source)) on = id;
            if (have && r.source >= 0) on = r.yprobe;
            ValueRow row{ "Level at Y1, Y2" + (on.empty() ? on : " on " + on), on, {}, open, "Drag the level lines over the screen; their settings choose the trace" };
            if (have && r.source >= 0)
                row.cells = { measureText(r.y1, MeasureUnit::Value, r.yunit), measureText(r.y2, MeasureUnit::Value, r.yunit), measureText(r.y2 - r.y1, MeasureUnit::Value, r.yunit) };
            b.rows.push_back(std::move(row));
        }
        out.push_back(std::move(b));
    }
    return out;
}

float placeValues(std::vector<ValueBlock>& blocks, float width) {
    if (blocks.empty()) return 0;
    const int across = std::clamp(static_cast<int>((width + kGap) / (kNarrowest + kGap)), 1, static_cast<int>(blocks.size()));
    const float w = (width - kGap * static_cast<float>(across - 1)) / static_cast<float>(across);
    std::vector<float> foot(static_cast<size_t>(across), 0.0f);
    for (size_t i = 0; i < blocks.size(); ++i) {   // the next into the shortest column
        size_t c = 0;
        for (size_t k = 1; k < foot.size(); ++k)
            if (foot[k] < foot[c]) c = k;
        ValueBlock& b = blocks[i];
        if (b.kind == ValueBlock::Kind::Measured && w >= kForStatistics) b.heads.insert(b.heads.end(), { "Std dev", "Screens" });
        const float x = (w + kGap) * static_cast<float>(c);
        b.r = { x, foot[c], x + w, foot[c] + theme::kValueRowH * static_cast<float>(b.rows.size() + 1) };
        foot[c] = b.r.y1 + 4;
    }
    return *std::max_element(foot.begin(), foot.end());
}

void valueColumn(const ValueBlock& b, int k, float& x, float& w) {
    const float room = b.r.w() - (b.kind == ValueBlock::Kind::Measured ? 60.0f : 22.0f);   // the buttons at the right end
    const float name = room * 0.32f;
    w = k < 0 ? name : (room - name) / static_cast<float>(std::max<size_t>(b.heads.size(), 1));
    x = k < 0 ? 0.0f : name + w * static_cast<float>(k);
}

void layoutValues(UiLayout& l, const UiState& s, std::vector<ValueBlock> blocks) {
    const Rc& v = l.values;
    const float total = placeValues(blocks, v.w());
    l.valuesOver = std::max(0.0f, total - v.h());
    const float down = std::min(s.valuesScroll, l.valuesOver);
    const auto add = [&](Rc r, Act act, const std::string& key, const std::string& kind, const std::string& label, const std::string& tip) {
        r.y0 += v.y0 - down, r.y1 += v.y0 - down, r.x0 += v.x0, r.x1 += v.x0;
        if (r.y0 < v.y0 - 0.5f || r.y1 > v.y1 + 0.5f) return;
        Button b;
        b.r = r;
        b.act = act;
        b.key = key;
        b.kind = kind;
        b.label = label;
        b.tip = tip;
        l.buttons.push_back(b);
    };
    const float h = theme::kValueRowH;
    for (const ValueBlock& b : blocks) {
        const Rc head{ b.r.x1 - 18, b.r.y0 + 1, b.r.x1, b.r.y0 + h };
        if (b.kind == ValueBlock::Kind::Traces) add(head, Act::Page, "page:values", "", "\xC3\x97", "Hide these; Measure above brings them back");
        else if (b.kind == ValueBlock::Kind::Cursors) add(head, Act::Page, "cur:off", "", "\xC3\x97", "Hide the cursor lines");
        else add({ b.r.x1 - 54, b.r.y0 + 1, b.r.x1, b.r.y0 + h }, Act::MeasureReset, "", "", "Reset", "Start the mean, minimum and maximum again");
        for (size_t i = 0; i < b.rows.size(); ++i) {
            const float y = b.r.y0 + h * static_cast<float>(i + 1);
            if (b.kind == ValueBlock::Kind::Measured) add({ b.r.x1 - 18, y + 1, b.r.x1, y + h }, Act::MeasureRemove, std::to_string(i), "", "\xC3\x97", "Remove this value");
            add({ b.r.x0, y, b.r.x1, y + h }, Act::Page, b.rows[i].cmd, "row", "", b.rows[i].tip);
        }
    }
}

}  // namespace ohm
