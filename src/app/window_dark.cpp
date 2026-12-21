// src/app/window_dark.cpp - the menu bar and its menus in the window's dark theme, keeping the real Windows menu (Alt,
// the letters, the arrows, screen readers).  The drop-down menus: owner-drawn entries (WM_MEASUREITEM, WM_DRAWITEM) on a
// dark background brush, in the colours of the context menus.  The bar: painted here on the bar messages Windows sends
// to the window before drawing it itself (WM_UAHDRAWMENU and WM_UAHDRAWMENUITEM, as Notepad++ and others do; a Windows
// that does not send them draws its own light bar), and the light line under it painted over.
#include "window.h"

#include "theme.h"

#include <uxtheme.h>
#include <vssym32.h>

#include <algorithm>
#include <iterator>

namespace ohm {

namespace {

/// In a drop-down entry's data: the entry opens a submenu.
constexpr size_t kSubmenuEntry = size_t{1} << 30;

constexpr UINT kUahDrawMenu = 0x0091;       ///< WM_UAHDRAWMENU: lParam is a UahMenu
constexpr UINT kUahDrawMenuItem = 0x0092;   ///< WM_UAHDRAWMENUITEM: lParam is a UahDrawMenuItem

struct UahMenu {
    HMENU menu;
    HDC dc;
    DWORD flags;
};
union UahMenuItemMetrics {
    struct { DWORD cx, cy; } bar[2];
    struct { DWORD cx, cy; } popup[4];
};
struct UahMenuPopupMetrics {
    DWORD cx[4];
    DWORD updateMaxWidths : 2;
};
struct UahMenuItem {
    int position;
    UahMenuItemMetrics metrics;
    UahMenuPopupMetrics popup;
};
struct UahDrawMenuItem {
    DRAWITEMSTRUCT dis;
    UahMenu um;
    UahMenuItem umi;
};

COLORREF cref(uint32_t argb) { return RGB((argb >> 16) & 0xFF, (argb >> 8) & 0xFF, argb & 0xFF); }

/// The bar's colours: the toolbar's panel, a lighter hover, the accent when open.
COLORREF barColour() { return cref(theme::kPanel); }
/// The drop-down menus' background: the context menus' raised panel.
uint32_t menuColour() { return theme::mix(theme::kPanel, theme::kText, 0.05); }

/// The area of the bar in window coordinates (the bar messages draw on the window DC).
RECT barRect(HWND hwnd) {
    MENUBARINFO mbi = { sizeof(mbi) };
    RECT out = {};
    if (!GetMenuBarInfo(hwnd, OBJID_MENU, 0, &mbi)) return out;
    RECT win = {};
    GetWindowRect(hwnd, &win);
    out = mbi.rcBar;
    OffsetRect(&out, -win.left, -win.top);
    return out;
}

/// The one-pixel light line Windows draws between the bar and the client area, painted in the bar's colour.
void paintBarLine(HWND hwnd) {
    if (GetMenu(hwnd) == nullptr) return;
    RECT client = {};
    GetClientRect(hwnd, &client);
    MapWindowPoints(hwnd, nullptr, reinterpret_cast<POINT*>(&client), 2);
    RECT win = {};
    GetWindowRect(hwnd, &win);
    OffsetRect(&client, -win.left, -win.top);
    RECT line = client;
    line.bottom = line.top;
    line.top = line.top - 1;
    const HDC dc = GetWindowDC(hwnd);
    const HBRUSH b = CreateSolidBrush(barColour());
    FillRect(dc, &line, b);
    DeleteObject(b);
    ReleaseDC(hwnd, dc);
}

/// The thin frame Windows 11 draws around a drop-down (and its shadow's edge) in the menus' line colour instead of the
/// light grey of the system theme: DWMWA_BORDER_COLOR (34) on the menu's window.  Older Windows ignore it.
void darkFrame(HWND menu) {
    const COLORREF c = cref(theme::mix(theme::kLine, theme::kText, 0.08));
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
    const HBRUSH line = CreateSolidBrush(cref(theme::mix(theme::kLine, theme::kText, 0.08)));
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

/// Every drop-down window of this thread: they exist, still hidden, when WM_INITMENUPOPUP comes.
BOOL CALLBACK darkFrameOf(HWND w, LPARAM) {
    wchar_t cls[16] = {};
    if (GetClassNameW(w, cls, 16) > 0 && std::wstring(cls) == L"#32768") {
        darkFrame(w);
        SetWindowSubclass(w, menuFrameProc, 1, 0);   // the same id again changes nothing
        if (IsWindowVisible(w)) RedrawWindow(w, nullptr, nullptr, RDW_FRAME | RDW_INVALIDATE);
    }
    return TRUE;
}

}  // namespace

void Window::darkenMenus() {
    const HMENU bar = GetMenu(hwnd_);
    if (bar == nullptr) return;
    if (menuBrush_ == nullptr) menuBrush_ = CreateSolidBrush(cref(menuColour()));
    MENUINFO mi = { sizeof(mi) };
    mi.fMask = MIM_BACKGROUND | MIM_APPLYTOSUBMENUS;
    mi.hbrBack = menuBrush_;
    menuTexts_.clear();
    // Every entry of every drop-down, submenus too (Examples), owner-drawn; the data is the text's index from 1, plus
    // kSubmenuEntry for an entry that opens a submenu (it draws its own arrow).
    const auto darken = [&](const auto& self, HMENU pop) -> void {
        SetMenuInfo(pop, &mi);
        for (int k = 0; k < GetMenuItemCount(pop); ++k) {
            wchar_t text[256] = {};
            MENUITEMINFOW it = { sizeof(it) };
            it.fMask = MIIM_FTYPE | MIIM_STRING | MIIM_SUBMENU;
            it.dwTypeData = text;
            it.cch = static_cast<UINT>(std::size(text) - 1);
            if (!GetMenuItemInfoW(pop, static_cast<UINT>(k), TRUE, &it)) continue;
            menuTexts_.push_back((it.fType & MFT_SEPARATOR) != 0 ? std::wstring() : std::wstring(text));
            MENUITEMINFOW od = { sizeof(od) };
            od.fMask = MIIM_FTYPE | MIIM_DATA;
            od.fType = it.fType | MFT_OWNERDRAW;
            od.dwItemData = menuTexts_.size() | (it.hSubMenu != nullptr ? kSubmenuEntry : 0);
            SetMenuItemInfoW(pop, static_cast<UINT>(k), TRUE, &od);
            if (it.hSubMenu != nullptr) self(self, it.hSubMenu);
        }
    };
    for (int i = 0; i < GetMenuItemCount(bar); ++i)
        if (const HMENU pop = GetSubMenu(bar, i)) darken(darken, pop);
}

HFONT Window::menuFont() {
    const UINT dpi = GetDpiForWindow(hwnd_);
    if (menuFont_ != nullptr && menuFontDpi_ == dpi) return menuFont_;
    if (menuFont_ != nullptr) DeleteObject(menuFont_);
    NONCLIENTMETRICSW ncm = { sizeof(ncm) };
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0, dpi);
    menuFont_ = CreateFontIndirectW(&ncm.lfMenuFont);
    menuFontDpi_ = dpi;
    return menuFont_;
}

bool Window::darkMenuMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) {
    switch (msg) {
        case kUahDrawMenu: {
            const auto* um = reinterpret_cast<const UahMenu*>(lp);
            RECT r = barRect(hwnd);
            const HBRUSH b = CreateSolidBrush(barColour());
            FillRect(um->dc, &r, b);
            DeleteObject(b);
            result = 0;
            return true;
        }
        case kUahDrawMenuItem: {
            const auto* it = reinterpret_cast<const UahDrawMenuItem*>(lp);
            wchar_t text[128] = {};
            MENUITEMINFOW mii = { sizeof(mii) };
            mii.fMask = MIIM_STRING;
            mii.dwTypeData = text;
            mii.cch = static_cast<UINT>(std::size(text) - 1);
            GetMenuItemInfoW(it->um.menu, static_cast<UINT>(it->umi.position), TRUE, &mii);
            const UINT state = it->dis.itemState;
            const bool open = (state & ODS_SELECTED) != 0, hot = (state & ODS_HOTLIGHT) != 0;
            const bool off = (state & (ODS_GRAYED | ODS_DISABLED | ODS_INACTIVE)) != 0;
            COLORREF bg = barColour();
            if (open) bg = cref(theme::mix(theme::kPanel, theme::kAccent, 0.32));
            else if (hot) bg = cref(theme::mix(theme::kPanel, theme::kText, 0.12));
            const HBRUSH b = CreateSolidBrush(bg);
            RECT r = it->dis.rcItem;
            FillRect(it->um.dc, &r, b);
            DeleteObject(b);
            if (menuTheme_ == nullptr) menuTheme_ = OpenThemeData(hwnd, L"Menu");
            DWORD flags = DT_CENTER | DT_SINGLELINE | DT_VCENTER;
            if ((state & ODS_NOACCEL) != 0) flags |= DT_HIDEPREFIX;   // the underlines show once Alt is pressed
            const COLORREF ink = off ? cref(theme::kDim) : open || hot ? cref(theme::bright()) : cref(theme::kText);
            if (menuTheme_ != nullptr) {
                DTTOPTS opts = { sizeof(opts) };
                opts.dwFlags = DTT_TEXTCOLOR;
                opts.crText = ink;
                DrawThemeTextEx(menuTheme_, it->um.dc, MENU_BARITEM, MBI_NORMAL, text, -1, flags, &r, &opts);
            } else {
                SetBkMode(it->um.dc, TRANSPARENT);
                SetTextColor(it->um.dc, ink);
                DrawTextW(it->um.dc, text, -1, &r, flags);
            }
            result = 0;
            return true;
        }
        case WM_MEASUREITEM: {
            auto* mis = reinterpret_cast<MEASUREITEMSTRUCT*>(lp);
            const size_t index = mis->itemData & ~kSubmenuEntry;
            if (mis->CtlType != ODT_MENU || index == 0 || index > menuTexts_.size()) return false;
            const std::wstring& t = menuTexts_[index - 1];
            const float k = static_cast<float>(GetDpiForWindow(hwnd)) / 96.0f;
            if (t.empty()) {
                mis->itemWidth = 0;
                mis->itemHeight = static_cast<UINT>(9 * k);
            } else {
                const HDC dc = GetDC(hwnd);
                const HGDIOBJ old = SelectObject(dc, menuFont());
                const size_t tab = t.find(L'\t');
                RECT a = {}, b = {};
                DrawTextW(dc, t.c_str(), static_cast<int>(tab == std::wstring::npos ? t.size() : tab), &a, DT_CALCRECT | DT_SINGLELINE);
                if (tab != std::wstring::npos) DrawTextW(dc, t.c_str() + tab + 1, -1, &b, DT_CALCRECT | DT_SINGLELINE);
                SelectObject(dc, old);
                ReleaseDC(hwnd, dc);
                mis->itemWidth = static_cast<UINT>(static_cast<float>(a.right + b.right) + (28 + 16 + (tab != std::wstring::npos ? 36 : 0)) * k);
                mis->itemHeight = static_cast<UINT>(std::max(static_cast<float>(a.bottom) + 12 * k, 26 * k));
            }
            result = TRUE;
            return true;
        }
        case WM_DRAWITEM: {
            const auto* dis = reinterpret_cast<const DRAWITEMSTRUCT*>(lp);
            const size_t index = dis->itemData & ~kSubmenuEntry;
            if (dis->CtlType != ODT_MENU || index == 0 || index > menuTexts_.size()) return false;
            const std::wstring& t = menuTexts_[index - 1];
            const float k = static_cast<float>(GetDpiForWindow(hwnd)) / 96.0f;
            const HDC dc = dis->hDC;
            RECT r = dis->rcItem;
            FillRect(dc, &r, menuBrush_);
            if (t.empty()) {   // a separator: a thin line across
                const int y = (r.top + r.bottom) / 2;
                RECT line = { r.left + static_cast<int>(8 * k), y, r.right - static_cast<int>(8 * k), y + std::max(1, static_cast<int>(k)) };
                const HBRUSH b = CreateSolidBrush(cref(theme::kLine));
                FillRect(dc, &line, b);
                DeleteObject(b);
                result = TRUE;
                return true;
            }
            const bool off = (dis->itemState & (ODS_GRAYED | ODS_DISABLED)) != 0;
            const bool hot = (dis->itemState & ODS_SELECTED) != 0 && !off;
            if (hot) {   // the highlight, inset like the context menus'
                RECT h = { r.left + static_cast<int>(4 * k), r.top + static_cast<int>(1 * k), r.right - static_cast<int>(4 * k), r.bottom - static_cast<int>(1 * k) };
                const HBRUSH b = CreateSolidBrush(cref(theme::mix(theme::kPanel, theme::kAccent, 0.32)));
                const HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
                const HGDIOBJ oldBrush = SelectObject(dc, b);
                RoundRect(dc, h.left, h.top, h.right, h.bottom, static_cast<int>(8 * k), static_cast<int>(8 * k));
                SelectObject(dc, oldBrush);
                SelectObject(dc, oldPen);
                DeleteObject(b);
            }
            if ((dis->itemState & ODS_CHECKED) != 0) {   // a tick in the first column
                const HPEN pen = CreatePen(PS_SOLID, std::max(2, static_cast<int>(1.8f * k)), cref(off ? theme::kDim : theme::kAccent));
                const HGDIOBJ oldPen = SelectObject(dc, pen);
                const int cx = r.left + static_cast<int>(14 * k), cy = (r.top + r.bottom) / 2;
                MoveToEx(dc, cx - static_cast<int>(5 * k), cy, nullptr);
                LineTo(dc, cx - static_cast<int>(1.5f * k), cy + static_cast<int>(3.5f * k));
                LineTo(dc, cx + static_cast<int>(5 * k), cy - static_cast<int>(4 * k));
                SelectObject(dc, oldPen);
                DeleteObject(pen);
            }
            const HGDIOBJ old = SelectObject(dc, menuFont());
            SetBkMode(dc, TRANSPARENT);
            const UINT hide = (dis->itemState & ODS_NOACCEL) != 0 ? DT_HIDEPREFIX : 0;
            const size_t tab = t.find(L'\t');
            RECT tr = { r.left + static_cast<int>(28 * k), r.top, r.right - static_cast<int>(16 * k), r.bottom };
            SetTextColor(dc, off ? cref(theme::mix(theme::kPanel, theme::kDim, 0.6)) : hot ? cref(theme::bright()) : cref(theme::kText));
            DrawTextW(dc, t.c_str(), static_cast<int>(tab == std::wstring::npos ? t.size() : tab), &tr, DT_SINGLELINE | DT_VCENTER | DT_LEFT | hide);
            if (tab != std::wstring::npos) {
                SetTextColor(dc, off ? cref(theme::mix(theme::kPanel, theme::kDim, 0.6)) : hot ? cref(theme::mix(theme::kText, theme::bright(), 0.5)) : cref(theme::kDim));
                DrawTextW(dc, t.c_str() + tab + 1, -1, &tr, DT_SINGLELINE | DT_VCENTER | DT_RIGHT | DT_NOPREFIX);
            }
            SelectObject(dc, old);
            if ((dis->itemData & kSubmenuEntry) != 0) {   // its own arrow; the light one Windows adds is clipped away
                const HPEN pen = CreatePen(PS_SOLID, std::max(1, static_cast<int>(1.5f * k)), cref(off ? theme::kDim : hot ? theme::kText : theme::kDim));
                const HGDIOBJ oldPen = SelectObject(dc, pen);
                const int ax = r.right - static_cast<int>(14 * k), ay = (r.top + r.bottom) / 2, s = static_cast<int>(3.5f * k);
                MoveToEx(dc, ax - s / 2, ay - s, nullptr);
                LineTo(dc, ax + s / 2, ay);
                LineTo(dc, ax - s / 2, ay + s + 1);
                SelectObject(dc, oldPen);
                DeleteObject(pen);
                ExcludeClipRect(dc, r.left, r.top, r.right, r.bottom);
            }
            result = TRUE;
            return true;
        }
        case WM_NCPAINT:
        case WM_NCACTIVATE:
            result = DefWindowProcW(hwnd, msg, wp, lp);
            paintBarLine(hwnd);
            return true;
        case WM_INITMENUPOPUP: {   // the Edit entries that cannot be used now are drawn dim and do nothing
            const HMENU m = reinterpret_cast<HMENU>(wp);
            const Editor& ed = app_.ed;
            const bool sel = !ed.selectedParts().empty() || !ed.selectedWires().empty();
            const auto set = [&](UINT id, bool on) { EnableMenuItem(m, id, MF_BYCOMMAND | (on ? MF_ENABLED : MF_GRAYED)); };
            set(kCmdUndo, ed.canUndo());
            set(kCmdRedo, ed.canRedo());
            set(kCmdCopy, sel);
            set(kCmdDuplicate, sel);
            set(kCmdRotate, sel);
            set(kCmdDelete, sel);
            set(kCmdPaste, ed.canPaste());
            set(kCmdSimCancel, app_.ui.analysesRunning);
            CheckMenuItem(m, kCmdReal, MF_BYCOMMAND | (ed.real() ? MF_CHECKED : MF_UNCHECKED));
            CheckMenuItem(m, kCmdUndockScope, MF_BYCOMMAND | (app_.ui.docks.floating(Surface::Scope) ? MF_CHECKED : MF_UNCHECKED));
            CheckMenuItem(m, kCmdUndockProps, MF_BYCOMMAND | (app_.ui.docks.floating(Surface::Props) ? MF_CHECKED : MF_UNCHECKED));
            CheckMenuItem(m, kCmdUndockPalette, MF_BYCOMMAND | (app_.ui.docks.floating(Surface::Palette) ? MF_CHECKED : MF_UNCHECKED));
            EnumThreadWindows(GetCurrentThreadId(), darkFrameOf, 0);
            return false;
        }
        case WM_ENTERIDLE:   // a menu is up: lParam is its window (a frame not yet coloured above is done now)
            if (wp == MSGF_MENU && lp != 0) darkFrameOf(reinterpret_cast<HWND>(lp), 0);
            return false;
        case WM_THEMECHANGED:
            if (menuTheme_ != nullptr) {
                CloseThemeData(menuTheme_);
                menuTheme_ = nullptr;
            }
            return false;
        default:
            return false;
    }
}

}  // namespace ohm
