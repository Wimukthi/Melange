// src/app/app_dialogs.cpp - the dialogs' windows as the App sees them (dialogs.h): opened, closed, which has the keys, and
// what becomes of one when the part or the sheet it speaks of goes.
#include "app_internal.h"
#include "dialogs.h"

namespace ohm {

bool dialogOpen(const UiState& s, const Editor& e, Surface d) {
    switch (d) {
        case Surface::Find: return s.finder.open;
        case Surface::Examples: return s.gallery.open;
        case Surface::Component: return s.component.open;
        case Surface::Settings: return s.settings.open;
        case Surface::About: return s.aboutOpen;
        case Surface::Source: return sourcePart(s, e) >= 0;
        case Surface::Explorer: return s.explorer.open;
        default: return false;
    }
}

std::string dialogTitle(const UiState& s, const Editor& e, Surface d) {
    switch (d) {
        case Surface::Find: return s.finder.part.empty() ? "Find a part or a ready-made block" : "Choose a model for " + s.finder.part;
        case Surface::Examples: return "Examples";
        case Surface::Component: return s.component.part.empty() ? "New component" : "Edit " + s.component.part + " as your own component";
        case Surface::Settings: return "Settings";
        case Surface::About: return "About Melange";
        case Surface::Source:
            if (const int i = sourcePart(s, e); i >= 0) {
                const Component& c = e.doc().parts[static_cast<size_t>(i)].comp;
                return (c.type == "V" ? "Voltage source " : "Current source ") + c.id;
            }
            return "Waveform";
        case Surface::Explorer: return "Parts explorer";
        default: return "Melange";
    }
}

const char* dialogName(Surface d) {
    switch (d) {
        case Surface::Find: return "find-window";
        case Surface::Examples: return "examples-window";
        case Surface::Component: return "component-window";
        case Surface::Settings: return "settings-window";
        case Surface::About: return "about-window";
        case Surface::Source: return "source-window";
        case Surface::Explorer: return "parts-window";
        default: return "";
    }
}

Surface dialogAt(float x) {
    const int k = x < kDialogX ? -1 : static_cast<int>((x - kDialogX) / kDialogStep);
    return k >= 0 && k < kDialogCount ? kDialogs[k] : Surface::Main;
}

Rc dialogBox(const UiState& s, Surface d) {
    const DialogPlace& p = s.dialogs.of(d);
    const float x = dialogX(d);
    return { x, 0, x + std::max(p.w, 100.0f), std::max(p.h, 80.0f) };
}

/// Before a dialog opens (its own state is set by who opens it): what is being typed or dragged ends; it gets the keys.
void FrameDesk::showDialog(App& a, Surface d) {
    UiState& u = a.ui;
    if (u.editPart >= 0) a.editCancelled();
    a.captureLost();
    u.menu.open = false;
    DialogPlace& p = u.dialogs.of(d);
    ++p.asked;
    if (u.dialogs.active != d) p.from = u.dialogs.active;
    u.dialogs.active = d;
}

void FrameDesk::closeDialog(App& a, Surface d) {
    UiState& u = a.ui;
    if (u.editPart >= 0 && surfaceAt(u, u.edit.anchor.x0, u.edit.anchor.y0) == d) a.editCancelled();
    if (u.menu.open && surfaceAt(u, u.menu.x, u.menu.y) == d) u.menu.open = false;
    switch (d) {
        case Surface::Find: u.finder = Finder{}; break;
        case Surface::Examples: u.gallery.open = u.gallery.drag = false; break;
        case Surface::Component: u.component.open = false, u.component.drag = -1; break;
        case Surface::Settings: u.settings.open = false, u.settings.drag = 0; break;
        case Surface::About: u.aboutOpen = false; break;
        case Surface::Source: u.sourceOpen = false; break;
        case Surface::Explorer: u.explorer.open = u.explorer.drag = false; break;
        default: break;
    }
    if (u.dialogs.active == d) {   // the keys go back to where it was opened from
        const Surface from = u.dialogs.of(d).from;
        u.dialogs.active = isDialog(from) && dialogOpen(u, a.ed, from) ? from : Surface::Main;
    }
    a.dirtyPicture_ = true;
}

/// Another document or sheet: what spoke of a part of the old one closes or forgets it.  The other dialogs stay.
void FrameDesk::partsGone(App& a) {
    if (a.ui.editPart >= 0) a.editCancelled();
    if (!a.ui.finder.part.empty()) closeDialog(a, Surface::Find);
    closeDialog(a, Surface::Source);
    a.ui.component.part.clear();
}

/// Every frame, before the picture: the waveform editor closes when no source is selected any more.
void FrameDesk::dialogTick(App& a) {
    if (a.ui.sourceOpen && sourcePart(a.ui, a.ed) < 0) closeDialog(a, Surface::Source);
    if (a.dirtyPicture_) a.ui.dialogs.dirty = true;
}

}  // namespace ohm
