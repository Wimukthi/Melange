// src/app/window_edit.cpp - the edit control laid over the text box being typed into.  Its frame and the card beside
// it are drawn with the rest of the picture (render_help.cpp).
#include "window.h"

#include "app_internal.h"
#include "render_internal.h"
#include "theme.h"

#include <string>

namespace ohm {

/// The edit box subclass: Enter and Escape end the edit, Tab goes to the next box, losing the focus commits it.
/// A friend of Window (window.h), in namespace ohm so that the friend declaration names it.
LRESULT CALLBACK editSubclassProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR refData) {
    auto* self = reinterpret_cast<Window*>(refData);
    if (self != nullptr) {
        if (msg == WM_KEYDOWN) {
            if (wp == VK_RETURN) {
                self->finishEdit(true, true);
                return 0;
            }
            if (wp == VK_TAB) {
                self->finishEdit(true, true, (GetKeyState(VK_SHIFT) & 0x8000) != 0 ? -1 : 1);
                return 0;
            }
            if (wp == VK_ESCAPE) {
                self->finishEdit(false);
                return 0;
            }
        } else if (msg == WM_CHAR && (wp == L'\r' || wp == L'\t' || wp == 27)) {
            return 0;  // no beep
        } else if (msg == WM_KILLFOCUS && !self->editHandled_) {
            self->finishEdit(true);  // losing the focus commits, exactly once
        }
    }
    const LRESULT result = DefSubclassProc(h, msg, wp, lp);
    if (self != nullptr && !self->editHandled_ && !self->editSecret_ && (msg == WM_CHAR || msg == WM_KEYDOWN || msg == WM_PASTE || msg == WM_CUT || msg == WM_UNDO || msg == EM_REPLACESEL)) {
        std::wstring buf(static_cast<size_t>(GetWindowTextLengthW(h)) + 1, L'\0');   // what it would do, while it is typed
        const int n = GetWindowTextW(h, buf.data(), static_cast<int>(buf.size()));
        buf.resize(static_cast<size_t>(n > 0 ? n : 0));
        FrameDesk::assistTyping(self->app_, toUtf8(buf));
    }
    return result;
}

void Window::finishEdit(bool commit, bool stay, int tab) {
    if (edit_ == nullptr || editHandled_) return;
    editHandled_ = true;
    std::wstring buf(static_cast<size_t>(GetWindowTextLengthW(edit_)) + 1, L'\0');
    const int n = GetWindowTextW(edit_, buf.data(), static_cast<int>(buf.size()));
    buf.resize(static_cast<size_t>(n > 0 ? n : 0));
    const std::string text = toUtf8(buf);
    if (!commit) app_.editCancelled();
    else if (tab != 0) app_.editTab(text, tab);
    else app_.editDone(text, stay);
    // The App hides the edit box through hideEdit(); editHandled_ keeps this from firing twice.
}

void Window::showEdit(const Rc& rIn, const std::string& text) {
    // The box may be in a detached panel's window: the control goes there, at its place in that window.
    syncDialogs(true);   // a dialog just opened has its window now
    const Surface where = surfaceAt(app_.ui, rIn.x0, rIn.y0);
    const HWND parent = surfaceWindow(where);
    const Rc area = parent == hwnd_ ? Rc{} : surfaceRect(app_.ui, where);
    const Rc r = {rIn.x0 - area.x0, rIn.y0 - area.y0, rIn.x1 - area.x0, rIn.y1 - area.y0};
    if (edit_ != nullptr && GetParent(edit_) != parent) SetParent(edit_, parent);
    if (edit_ == nullptr) {
        edit_ = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_CLIPSIBLINGS | ES_AUTOHSCROLL, 0, 0, 0, 0, parent, nullptr, instance_, nullptr);
        if (edit_ == nullptr) return;
        SetWindowSubclass(edit_, editSubclassProc, 1, reinterpret_cast<DWORD_PTR>(this));
    }
    const float s = static_cast<float>(GetDpiForWindow(parent)) / 96.0f;
    if (editFont_ != nullptr) DeleteObject(editFont_);
    // The size the renderer draws the values at.
    editFont_ = CreateFontW(-static_cast<int>(theme::kFont * s + 0.5f), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                            CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    if (editFont_ != nullptr) SendMessageW(edit_, WM_SETFONT, reinterpret_cast<WPARAM>(editFont_), TRUE);
    editHandled_ = false;
    // Inside the drawn frame; as high as the text, in the middle.
    const float h = theme::kFont * 1.5f, y = r.y0 + (r.h() - h) / 2;
    editSecret_ = app_.ui.editKey == "aiKey";   // also when it opens again after a mistake
    SendMessageW(edit_, EM_SETPASSWORDCHAR, editSecret_ ? 0x25CF : 0, 0);
    SetWindowTextW(edit_, wide(text).c_str());
    SetWindowPos(edit_, HWND_TOP, static_cast<int>((r.x0 + 6) * s), static_cast<int>(y * s), static_cast<int>((r.w() - 12) * s), static_cast<int>(h * s),
                 SWP_SHOWWINDOW);
    SetFocus(edit_);
    SendMessageW(edit_, EM_SETSEL, 0, -1);  // all text selected, with the focus
    SendMessageW(edit_, EM_SCROLLCARET, 0, 0);
}

void Window::typeEdit(const std::string& text, bool all) {
    if (edit_ == nullptr || editHandled_) return;
    if (all) SendMessageW(edit_, EM_SETSEL, 0, -1);
    SendMessageW(edit_, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(wide(text).c_str()));
    SetFocus(edit_);
}

void Window::hideEdit() {
    hideText();
    if (edit_ == nullptr) return;
    editHandled_ = true;  // hiding takes the focus away; that must not count as a second end
    if (GetFocus() == edit_) SetFocus(GetParent(edit_));
    ShowWindow(edit_, SW_HIDE);
    if (editSecret_) SetWindowTextW(edit_, L"");
}

LRESULT Window::editColours(HDC hdc) {
    const auto ref = [](uint32_t c) { return RGB((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF); };
    const COLORREF box = ref(boxColour());
    SetTextColor(hdc, ref(theme::bright()));
    SetBkColor(hdc, box);
    if (editBrush_ != nullptr) DeleteObject(editBrush_);   // the scheme may have changed
    editBrush_ = CreateSolidBrush(box);
    return reinterpret_cast<LRESULT>(editBrush_);
}

}  // namespace ohm
