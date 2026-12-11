// src/app/picture_gdi.cpp - a picture (picture.h) on a Windows device, such as a printer, as lines and curves.
#include <windows.h>

#include <algorithm>
#include <cmath>

#include "picture.h"
#include "render_internal.h"   // wide()

namespace ohm {

namespace {

/// The colour as it looks on the background: printers know no transparency.
COLORREF opaque(uint32_t c, uint32_t background) {
    const uint32_t m = theme::mix(background, c, (c >> 24) / 255.0);
    return RGB((m >> 16) & 0xFF, (m >> 8) & 0xFF, m & 0xFF);
}

}  // namespace

void paintPicture(HDC dc, const Picture& p, double x, double y, double scale) {
    const auto at = [&](const PicPt& q) { return POINT{ static_cast<LONG>(std::lround(x + q.x * scale)), static_cast<LONG>(std::lround(y + q.y * scale)) }; };
    if ((p.background & 0xFFFFFFu) != 0xFFFFFFu) {
        const POINT a = at({ 0, 0 }), b = at({ p.w, p.h });
        const RECT r = { a.x, a.y, b.x, b.y };
        const HBRUSH ink = CreateSolidBrush(opaque(p.background | 0xFF000000u, 0xFFFFFFFFu));
        FillRect(dc, &r, ink);
        DeleteObject(ink);
    }
    for (const PicShape& s : p.shapes) {
        if (s.colour >> 24 != 255 && opaque(s.colour, p.background) == opaque(p.background | 0xFF000000u, 0xFFFFFFFFu)) continue;   // a veil: it would hide what it should let through
        const int saved = SaveDC(dc);
        if (s.clipped) {
            const POINT a = at({ s.clip.x0, s.clip.y0 }), b = at({ s.clip.x1, s.clip.y1 });
            IntersectClipRect(dc, a.x, a.y, b.x, b.y);
        }
        BeginPath(dc);
        size_t k = 0;
        for (const char op : s.ops) {
            if (op == 'Z') {
                CloseFigure(dc);
            } else if (op == 'C') {
                const POINT c[3] = { at(s.pts[k]), at(s.pts[k + 1]), at(s.pts[k + 2]) };
                PolyBezierTo(dc, c, 3);
                k += 3;
            } else {
                const POINT c = at(s.pts[k++]);
                if (op == 'M') MoveToEx(dc, c.x, c.y, nullptr);
                else LineTo(dc, c.x, c.y);
            }
        }
        EndPath(dc);
        const COLORREF colour = opaque(s.colour, p.background);
        HGDIOBJ tool = nullptr;
        if (s.fill) {
            tool = CreateSolidBrush(colour);
            SelectObject(dc, tool);
            SetPolyFillMode(dc, s.evenOdd ? ALTERNATE : WINDING);
            FillPath(dc);
        } else {
            LOGBRUSH b = {};
            b.lbStyle = BS_SOLID;
            b.lbColor = colour;
            std::vector<DWORD> dash;
            for (const float d : s.dash) dash.push_back(static_cast<DWORD>(std::max(1.0, d * scale)));
            const DWORD style = PS_GEOMETRIC | (dash.empty() ? PS_SOLID : PS_USERSTYLE) | (s.roundCaps ? PS_ENDCAP_ROUND : PS_ENDCAP_FLAT) | PS_JOIN_ROUND;
            tool = ExtCreatePen(style, static_cast<DWORD>(std::max(1.0, std::round(s.width * scale))), &b, static_cast<DWORD>(dash.size()), dash.empty() ? nullptr : dash.data());
            SelectObject(dc, tool);
            StrokePath(dc);
        }
        RestoreDC(dc, saved);
        DeleteObject(tool);
    }
}

bool printPicture(HDC dc, const Picture& p, const std::string& output) {
    if (p.w <= 0 || p.h <= 0) return false;
    const std::wstring name = L"Melange: " + wide(p.title), file = wide(output);
    DOCINFOW doc = {};
    doc.cbSize = sizeof doc;
    doc.lpszDocName = name.c_str();
    doc.lpszOutput = file.empty() ? nullptr : file.c_str();
    if (StartDocW(dc, &doc) <= 0) return false;
    bool ok = StartPage(dc) > 0;
    if (ok) {
        const double dpi = GetDeviceCaps(dc, LOGPIXELSX);
        const double pageW = GetDeviceCaps(dc, HORZRES), pageH = GetDeviceCaps(dc, VERTRES), margin = dpi * 0.4;
        const double scale = std::min({ (pageW - 2 * margin) / p.w, (pageH - 2 * margin) / p.h, dpi / 96 * 2 });
        paintPicture(dc, p, (pageW - p.w * scale) / 2, (pageH - p.h * scale) / 2, scale);
        ok = EndPage(dc) > 0;
    }
    if (!ok) {
        AbortDoc(dc);
        return false;
    }
    return EndDoc(dc) > 0;
}

}  // namespace ohm
