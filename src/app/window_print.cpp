// src/app/window_print.cpp - File > Print: the Windows print dialog, then one page of vectors.
#include "window.h"

#include "picture.h"

#include <commdlg.h>

namespace ohm {

Host::Printed Window::print(const Picture& picture) {
    PRINTDLGW dlg = {};
    dlg.lStructSize = sizeof dlg;
    const Modal modal(*this);
    dlg.hwndOwner = modal.owner;
    // The usual printer's settings, with the paper turned as the picture is.
    dlg.Flags = PD_RETURNDEFAULT;
    if (PrintDlgW(&dlg) && dlg.hDevMode != nullptr) {
        if (auto* mode = static_cast<DEVMODEW*>(GlobalLock(dlg.hDevMode)); mode != nullptr) {
            mode->dmOrientation = picture.w > picture.h ? DMORIENT_LANDSCAPE : DMORIENT_PORTRAIT;
            mode->dmFields |= DM_ORIENTATION;
            GlobalUnlock(dlg.hDevMode);
        }
    }
    dlg.Flags = PD_RETURNDC | PD_NOSELECTION | PD_NOPAGENUMS | PD_USEDEVMODECOPIESANDCOLLATE;
    Printed result = Printed::Cancelled;
    if (PrintDlgW(&dlg) && dlg.hDC != nullptr) {
        SetLastError(0);
        if (printPicture(dlg.hDC, picture)) result = Printed::Done;
        else if (GetLastError() != ERROR_CANCELLED) result = Printed::Failed;   // a printer that makes files asks for a name, which can be cancelled
    } else if (CommDlgExtendedError() != 0) {
        result = Printed::Failed;
    }
    if (dlg.hDC != nullptr) DeleteDC(dlg.hDC);
    if (dlg.hDevMode != nullptr) GlobalFree(dlg.hDevMode);
    if (dlg.hDevNames != nullptr) GlobalFree(dlg.hDevNames);
    return result;
}

}  // namespace ohm
