// src/app/window_input.cpp - the mouse and the keys of the main window and of the detached panels' windows, passed on
// to the App.  A detached panel's window adds its panel's offset (ui_parts.h kScopeFloatX and on) to x, so the App
// sees one coordinate space.
#include "window.h"

#include "dialogs.h"

#include <cstdlib>

namespace ohm {

namespace {

/// A client coordinate from a message's lParam, in pixels.
int coordX(LPARAM lp) { return static_cast<int>(static_cast<short>(LOWORD(lp))); }
int coordY(LPARAM lp) { return static_cast<int>(static_cast<short>(HIWORD(lp))); }

/// The cursor a Cursor becomes.
HCURSOR cursorFor(Cursor c) {
    switch (c) {
        case Cursor::Cross: return LoadCursorW(nullptr, IDC_CROSS);
        case Cursor::Hand: return LoadCursorW(nullptr, IDC_HAND);
        case Cursor::Move: return LoadCursorW(nullptr, IDC_SIZEALL);
        case Cursor::SizeNS: return LoadCursorW(nullptr, IDC_SIZENS);
        case Cursor::SizeWE: return LoadCursorW(nullptr, IDC_SIZEWE);
        case Cursor::Arrow: break;
    }
    return LoadCursorW(nullptr, IDC_ARROW);
}

/// The App key code a virtual-key code stands for, or -1 for the keys the App does not know.
int appKeyOf(int vk) {
    if (vk >= 'A' && vk <= 'Z') return vk;
    if (vk >= '0' && vk <= '9') return vk;
    switch (vk) {
        case VK_ESCAPE: return App::kEscape;
        case VK_RETURN: return App::kEnter;
        case VK_SPACE: return App::kSpace;
        case VK_DELETE: return App::kDelete;
        case VK_BACK: return App::kBackspace;
        case VK_LEFT: return App::kLeft;
        case VK_RIGHT: return App::kRight;
        case VK_UP: return App::kUp;
        case VK_DOWN: return App::kDown;
        case VK_OEM_PLUS:
        case VK_ADD: return App::kPlus;
        case VK_OEM_MINUS:
        case VK_SUBTRACT: return App::kMinus;
        case VK_F5: return App::kF5;
        case VK_APPS: return App::kMenu;
        case VK_TAB: return App::kTab;
        case VK_OEM_PERIOD: return App::kDot;
        case VK_OEM_COMMA: return App::kComma;
    }
    return -1;
}

MouseButton buttonOf(UINT msg) {
    if (msg == WM_RBUTTONDOWN || msg == WM_RBUTTONUP || msg == WM_RBUTTONDBLCLK) return MouseButton::Right;
    if (msg == WM_MBUTTONDOWN || msg == WM_MBUTTONUP || msg == WM_MBUTTONDBLCLK) return MouseButton::Middle;
    return MouseButton::Left;
}

}  // namespace

bool Window::secondOfClosed(HWND hwnd, POINT at) {
    const Click was = lastClick_;
    ClientToScreen(hwnd, &at);
    lastClick_ = { hwnd, GetMessageTime(), at };
    return was.hwnd != nullptr && was.hwnd != hwnd && !IsWindow(was.hwnd) && static_cast<UINT>(lastClick_.time - was.time) <= GetDoubleClickTime() &&
           std::abs(lastClick_.at.x - was.at.x) <= GetSystemMetrics(SM_CXDOUBLECLK) && std::abs(lastClick_.at.y - was.at.y) <= GetSystemMetrics(SM_CYDOUBLECLK);
}

bool Window::inputMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, float ox, LRESULT& result) {
    const float s = static_cast<float>(GetDpiForWindow(hwnd)) / 96.0f;
    const float x = static_cast<float>(coordX(lp)) / s + ox, y = static_cast<float>(coordY(lp)) / s;
    const Surface own = dialogAt(ox);   // the dialog this window is, or Main
    const unsigned bit = isDialog(own) ? 32u << dialogIndex(own) : ox >= kTabsFloatX ? 16u : ox >= kPaletteFloatX ? 8u : ox >= kPropsFloatX ? 4u : ox >= kScopeFloatX ? 2u : 1u;   // which window tracks the leave
    if (msg == WM_KEYDOWN || msg == WM_CHAR || msg == WM_SYSKEYDOWN) app_.ui.dialogs.active = own;   // the keys are its
    result = 0;
    switch (msg) {
        case WM_SETCURSOR:
            if (LOWORD(lp) != HTCLIENT) return false;
            SetCursor(cursorFor(app_.cursor()));
            result = TRUE;
            return true;
        case WM_MOUSEMOVE:
            if ((tracking_ & bit) == 0) {
                TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, hwnd, 0};
                TrackMouseEvent(&t);
                tracking_ |= bit;
            }
            app_.mouseMove(x, y, mods());
            return true;
        case WM_MOUSELEAVE:
            tracking_ &= ~bit;
            app_.mouseLeave();
            return true;
        case WM_LBUTTONDOWN:
            if (secondOfClosed(hwnd, { coordX(lp), coordY(lp) })) return true;
            [[fallthrough]];
        case WM_RBUTTONDOWN:
        case WM_MBUTTONDOWN:
        case WM_RBUTTONDBLCLK:
        case WM_MBUTTONDBLCLK:
            // An open edit box loses the focus and takes its text over, unless the click is on its card.
            if (!onEditCard(app_.ui, x, y)) SetFocus(hwnd);
            SetCapture(hwnd);
            selfReleased_ = false;
            app_.mouseDown(buttonOf(msg), x, y, mods());
            return true;
        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
        case WM_MBUTTONUP:
            app_.mouseUp(buttonOf(msg), x, y, mods());
            if ((wp & (MK_LBUTTON | MK_RBUTTON | MK_MBUTTON)) == 0 && GetCapture() == hwnd) {
                selfReleased_ = true;
                ReleaseCapture();
                selfReleased_ = false;
            }
            return true;
        case WM_LBUTTONDBLCLK:
            if (!onEditCard(app_.ui, x, y)) SetFocus(hwnd);
            SetCapture(hwnd);
            selfReleased_ = false;
            app_.doubleClick(x, y, mods());
            return true;
        case WM_CAPTURECHANGED:
            // A drag the window did not release itself is cancelled.
            if (!selfReleased_) app_.captureLost();
            return true;
        case WM_MOUSEWHEEL: {
            // High-resolution wheels: fractions of WHEEL_DELTA.
            const double notches = static_cast<short>(HIWORD(wp)) / static_cast<double>(WHEEL_DELTA);
            POINT at = {coordX(lp), coordY(lp)};  // this message has screen positions, unlike the others
            ScreenToClient(hwnd, &at);
            app_.wheel(static_cast<float>(at.x) / s + ox, static_cast<float>(at.y) / s, notches, mods());
            return true;
        }
        case WM_KEYDOWN: {  // Alt and F10 stay with Windows: the menu, Alt+F4
            const int code = appKeyOf(static_cast<int>(wp));
            if (code >= 0) app_.key(code, mods(), (lp & (1 << 30)) != 0);  // bit 30: the key was already down
            return true;
        }
        case WM_SYSKEYDOWN:   // Shift+F10 is the menu key; Alt and F10 alone stay with Windows
            if (wp != VK_F10 || (GetKeyState(VK_SHIFT) & 0x8000) == 0) return false;
            app_.key(App::kMenu, mods(), false);
            return true;
        case WM_CHAR:
            app_.character(static_cast<unsigned>(wp));
            return true;
        case WM_KEYUP:
            if (wp == VK_SPACE) app_.keyUp(App::kSpace);
            return true;
        case WM_CTLCOLOREDIT:
            result = editColours(reinterpret_cast<HDC>(wp));
            return true;
        default:
            return false;
    }
}

}  // namespace ohm
