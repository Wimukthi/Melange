// src/app/label_place.cpp - placeLabel of label_place.h.
#include "label_place.h"

#include <algorithm>

namespace ohm {

namespace {

float overlap(const Rc& a, const Rc& b, float margin) {
    const float w = std::min(a.x1 + margin, b.x1) - std::max(a.x0 - margin, b.x0);
    const float h = std::min(a.y1 + margin, b.y1) - std::max(a.y0 - margin, b.y0);
    return w > 0 && h > 0 ? w * h : 0.0f;
}

}  // namespace

LabelSpot placeLabel(const Rc& own, float w, float h, bool horizontal, const std::vector<Rc>& obstacles, float margin) {
    const float cx = (own.x0 + own.x1) / 2, cy = (own.y0 + own.y1) / 2;
    std::vector<LabelSpot> spots;
    for (const float out : { 5.0f, 16.0f }) {   // right next to the part, then a little farther out
        const float side = out + 2;
        const LabelSide order[4] = { horizontal ? LabelSide::Above : LabelSide::Right, horizontal ? LabelSide::Below : LabelSide::Left,
                                     horizontal ? LabelSide::Left : LabelSide::Above, horizontal ? LabelSide::Right : LabelSide::Below };
        for (const LabelSide s : order)
            for (int along = 0; along < 3; ++along) {   // centred, flush with the start of the side, with its end
                Rc r;
                if (s == LabelSide::Above || s == LabelSide::Below) {
                    const float x0 = along == 0 ? cx - w / 2 : along == 1 ? own.x0 : own.x1 - w;
                    const float y0 = s == LabelSide::Above ? own.y0 - out - h : own.y1 + out;
                    r = { x0, y0, x0 + w, y0 + h };
                } else {
                    const float y0 = along == 0 ? cy - h / 2 : along == 1 ? own.y0 : own.y1 - h;
                    const float x0 = s == LabelSide::Right ? own.x1 + side : own.x0 - side - w;
                    r = { x0, y0, x0 + w, y0 + h };
                }
                spots.push_back({ r, s });
            }
    }
    size_t best = 0;
    float least = -1;
    for (size_t k = 0; k < spots.size(); ++k) {
        float covered = 0;
        for (const Rc& o : obstacles) {
            covered += overlap(spots[k].r, o, margin);
            if (least >= 0 && covered >= least) break;
        }
        if (covered == 0) return spots[k];
        if (least < 0 || covered < least) {
            least = covered;
            best = k;
        }
    }
    return spots[best];
}

}  // namespace ohm
