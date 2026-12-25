// src/app/window_menu_paint.h - painting the menu bar's drop-downs without flicker: an entry drawn whole before it is
// shown, and the dark frame of a drop-down's window.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdint>

namespace ohm {

COLORREF cref(uint32_t argb);
/// The drop-down menus' background: the context menus' raised panel.
uint32_t menuColour();

/// A picture in memory to draw a rectangle of `to` in, with the same coordinates and font; it is shown in one go when
/// this ends.  Drawn on the screen itself, an entry's background would show for a moment before its text.
class MenuBuffer {
public:
    MenuBuffer(HDC to, const RECT& r);
    ~MenuBuffer();
    operator HDC() const { return dc_ != nullptr ? dc_ : to_; }
    MenuBuffer(const MenuBuffer&) = delete;
    MenuBuffer& operator=(const MenuBuffer&) = delete;
private:
    HDC to_, dc_ = nullptr;
    HBITMAP bitmap_ = nullptr;
    HGDIOBJ oldBitmap_ = nullptr, oldFont_ = nullptr;
    RECT r_;
};

/// Gives a drop-down's window its dark frame, once: a window that has it already is left alone.  Windows says a menu
/// is idle after every move of the mouse, and painting it again each time made it flicker.
void darkMenuFrame(HWND menu);
/// Every drop-down window of this thread: they exist, still hidden, when WM_INITMENUPOPUP comes.
void darkMenuFrames();

}  // namespace ohm
