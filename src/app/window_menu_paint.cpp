// src/app/window_menu_paint.cpp - window_menu_paint.h.
#include "window_menu_paint.h"

#include <commctrl.h>
#include <dwmapi.h>

#include <algorithm>
#include <string>

#include "theme.h"

namespace ohm {

COLORREF cref(uint32_t argb) { return RGB((argb >> 16) & 0xFF, (argb >> 8) & 0xFF, argb & 0xFF); }
uint32_t menuColour() { return theme::mix(theme::kPanel, theme::kText, 0.05); }

MenuBuffer::MenuBuffer(HDC to, const RECT& r) : to_(to), r_(r) {
    dc_ = CreateCompatibleDC(to);
    bitmap_ = dc_ != nullptr ? CreateCompatibleBitmap(to, std::max<int>(1, r.right - r.left), std::max<int>(1, r.bottom - r.top)) : nullptr;
    if (bitmap_ == nullptr) {   // no memory for it: straight to the screen
        if (dc_ != nullptr) DeleteDC(dc_);
        dc_ = nullptr;
        return;
    }
    oldBitmap_ = SelectObject(dc_, bitmap_);
    oldFont_ = SelectObject(dc_, GetCurrentObject(to, OBJ_FONT));
    SetWindowOrgEx(dc_, r.left, r.top, nullptr);
}

MenuBuffer::~MenuBuffer() {
    if (dc_ == nullptr) return;
    BitBlt(to_, r_.left, r_.top, r_.right - r_.left, r_.bottom - r_.top, dc_, r_.left, r_.top, SRCCOPY);
    SelectObject(dc_, oldFont_);
    SelectObject(dc_, oldBitmap_);
    DeleteObject(bitmap_);
    DeleteDC(dc_);
}

namespace {

COLORREF lineColour() { return cref(theme::mix(theme::kLine, theme::kText, 0.08)); }

/// The thin frame Windows 11 draws around a drop-down (and its shadow's edge) in the menus' line colour instead of the
/// light grey of the system theme: DWMWA_BORDER_COLOR (34) on the menu's window.  Older Windows ignore it.
void darkFrame(HWND menu) {
    const COLORREF c = lineColour();
    DwmSetWindowAttribute(menu, 34, &c, sizeof(c));
}

/// Paints a drop-down's frame (the window outside its client area) on dc: the menus' background with a thin line at
/// the edge, where Windows would draw its light-theme frame.
void paintMenuFrame(HWND menu, HDC dc) {
    RECT win = {}, client = {};
    GetWindowRect(menu, &win);
    GetClientRect(menu, &client);
    MapWindowPoints(menu, nullptr, reinterpret_cast<POINT*>(&client), 2);
    OffsetRect(&client, -win.left, -win.top);
    OffsetRect(&win, -win.left, -win.top);
    ExcludeClipRect(dc, client.left, client.top, client.right, client.bottom);
    const HBRUSH bg = CreateSolidBrush(cref(menuColour()));
    FillRect(dc, &win, bg);
    DeleteObject(bg);
    const HBRUSH line = CreateSolidBrush(lineColour());
    FrameRect(dc, &win, line);
    DeleteObject(line);
}

/// The subclass of a drop-down window: its frame painted dark, also into PrintWindow's pictures.
LRESULT CALLBACK menuFrameProc(HWND w, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR) {
    switch (msg) {
        case WM_NCPAINT: {
            const HDC dc = GetWindowDC(w);
            paintMenuFrame(w, dc);
            ReleaseDC(w, dc);
            return 0;
        }
        case WM_PRINT: {
            const LRESULT r = DefSubclassProc(w, msg, wp, lp & ~static_cast<LPARAM>(PRF_NONCLIENT));
            if ((lp & PRF_NONCLIENT) != 0) {
                const HDC dc = reinterpret_cast<HDC>(wp);
                const int saved = SaveDC(dc);
                paintMenuFrame(w, dc);
                RestoreDC(dc, saved);
            }
            return r;
        }
        case WM_NCDESTROY:
            RemoveWindowSubclass(w, menuFrameProc, id);
            break;
        default:
            break;
    }
    return DefSubclassProc(w, msg, wp, lp);
}

/// EnumThreadWindows: the drop-downs among them.
BOOL CALLBACK frameOf(HWND w, LPARAM) {
    darkMenuFrame(w);
    return TRUE;
}

}  // namespace

void darkMenuFrame(HWND menu) {
    wchar_t cls[16] = {};
    if (GetClassNameW(menu, cls, 16) <= 0 || std::wstring(cls) != L"#32768") return;
    DWORD_PTR has = 0;
    const DWORD_PTR line = lineColour();   // kept with the subclass: another colour scheme paints it again
    if (GetWindowSubclass(menu, menuFrameProc, 1, &has) && has == line) return;
    darkFrame(menu);
    SetWindowSubclass(menu, menuFrameProc, 1, line);
    if (IsWindowVisible(menu)) RedrawWindow(menu, nullptr, nullptr, RDW_FRAME | RDW_INVALIDATE);
}

void darkMenuFrames() { EnumThreadWindows(GetCurrentThreadId(), frameOf, 0); }

}  // namespace ohm
