// src/app/source_dialog.cpp - the waveform editor of a V or I source: what its preview shows (the waveform over two
// periods, or all of a pulse or of PWL points) and where its buttons, rows and preview are.
#include "ui.h"

#include <algorithm>
#include <cmath>

namespace ohm {

WavePreview wavePreview(const Wave& w) {
    WavePreview p;
    using T = Wave::Type;
    const double period = w.type == T::Pulse ? w.per : w.type == T::Pwl ? (w.repeat && !w.points.empty() ? w.points.back().first : 0)
                          : w.type == T::DC ? 0 : 1 / w.freq;
    const bool delayed = w.type == T::Sine || w.type == T::Pulse || w.type == T::Pwl;
    const double td = delayed ? std::max(w.td, 0.0) : 0;
    double span = 1e-3;   // DC: any time will do
    if (period > 0) span = 2 * period;
    else if (w.type == T::Pulse) span = (w.tr + w.pw + w.tf) * 1.3;
    else if (w.type == T::Pwl && !w.points.empty()) span = w.points.back().first * 1.15;
    if (!(span > 0) || !std::isfinite(span)) span = 1e-3;
    p.t1 = td + span;

    // Even steps, and both sides of every corner, so that no edge is slanted or missed.
    constexpr int kSteps = 600;
    std::vector<double> ts;
    for (int i = 0; i <= kSteps; ++i) ts.push_back(p.t1 * i / kSteps);
    const double eps = p.t1 * 1e-9;
    const auto corner = [&](double t) {
        for (const double at : { t - eps, t, t + eps })
            if (at > 0 && at < p.t1) ts.push_back(at);
    };
    corner(td);
    for (int k = 0; k < (period > 0 ? 3 : 1); ++k) {
        const double at = td + k * period;
        if (w.type == T::Pulse)
            for (const double d : { 0.0, w.tr, w.tr + w.pw, w.tr + w.pw + w.tf }) corner(at + d);
        else if (w.type == T::Square)
            for (const double d : { 0.0, w.duty * period }) corner(at + d);
        else if (w.type == T::Triangle)
            for (const double d : { 0.25 * period, 0.75 * period }) corner(at + d);
        else if (w.type == T::Pwl)
            for (const auto& pt : w.points) corner(at + pt.first);
    }
    std::sort(ts.begin(), ts.end());
    p.min = p.max = w.at(0);
    double area = 0, square = 0;
    for (size_t i = 0; i < ts.size(); ++i) {
        const double v = w.at(ts[i]);
        p.points.emplace_back(ts[i], v);
        p.min = std::min(p.min, v);
        p.max = std::max(p.max, v);
        if (i == 0) continue;
        const double v0 = p.points[i - 1].second, dt = ts[i] - ts[i - 1];
        area += (v0 + v) / 2 * dt;
        square += (v0 * v0 + v0 * v + v * v) / 3 * dt;
    }
    p.mean = area / p.t1;
    p.rms = std::sqrt(std::max(square / p.t1, 0.0));
    return p;
}

int sourcePart(const UiState& s, const Editor& e) {
    if (!s.sourceOpen || e.selectedParts().size() != 1) return -1;
    const int i = e.selectedParts()[0];
    if (i < 0 || i >= static_cast<int>(e.doc().parts.size())) return -1;
    const Part& q = e.doc().parts[static_cast<size_t>(i)];
    return q.type == Part::Type::Component && (q.comp.type == "V" || q.comp.type == "I") ? i : -1;
}

SourceGeom sourceGeom(const UiState& s, const Editor& e) {
    SourceGeom g;
    g.part = sourcePart(s, e);
    if (g.part < 0) return g;
    const float w = std::min(760.0f, s.w - 40), h = std::min(450.0f, s.h - 40);
    const float x = (s.w - w) / 2, y = std::max(20.0f, (s.h - h) * 0.4f);
    g.box = { x, y, x + w, y + h };
    const Component& c = e.doc().parts[static_cast<size_t>(g.part)].comp;
    std::vector<std::string> waves;
    for (const ParamDef& pd : findType(c.type)->params)
        if (pd.name == "wave") waves = pd.choices;
    const float bw = (w - 32) / static_cast<float>(std::max<size_t>(waves.size(), 1));
    for (size_t k = 0; k < waves.size(); ++k) {
        Button b;
        b.act = Act::PickWave;
        b.r = { x + 16 + bw * static_cast<float>(k) + 2, y + 44, x + 16 + bw * static_cast<float>(k + 1) - 2, y + 74 };
        b.key = b.label = waves[k];
        b.on = static_cast<size_t>(std::llround(c.get("wave"))) == k;
        g.buttons.push_back(b);
    }
    float ry = y + 88;
    for (const Field& f : e.fields(g.part)) {
        if (f.key == "id" || f.key == "wave") continue;
        Button b;
        b.act = Act::Field;
        b.r = { x + 16, ry, x + 266, ry + 30 };
        b.key = f.key;
        b.label = f.label;
        g.buttons.push_back(b);
        ry += 34;
    }
    Button done;
    done.act = Act::CloseDialog;
    done.r = { x + w - 106, y + h - 46, x + w - 16, y + h - 16 };
    done.label = "Done";
    g.buttons.push_back(done);
    g.plot = { x + 336, y + 92, x + w - 18, y + h - 106 };
    return g;
}

}  // namespace ohm
