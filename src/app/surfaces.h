// src/app/surfaces.h - what the picture is drawn on: the main window, the panels' windows and the dialogs' windows, all in
// one coordinate space.
#pragma once

namespace ohm {

/// The surfaces the picture is drawn on: the main window, and the scope, the properties and the part palette when each
/// is in a window of its own.  All of them share one coordinate space: a detached panel lies far to the right of any
/// main window (at kScopeFloatX, kPropsFloatX or kPaletteFloatX, from y 0), so its window adds that offset to its mouse
/// positions and draws shifted back, and the layout, the clicks and the menus need nothing else.
/// Tabs: the second tabbed panel, of the tabs moved out of the scope panel (Docks::moved); there only while it has one.
/// From Find on: the dialogs, each always in a window of its own (window_dialog.cpp), further right by the same rule.
enum class Surface { Main, Scope, Props, Palette, Tabs, Find, Examples, Component, Settings, About, Source, Explorer };
inline constexpr float kScopeFloatX = 100000, kPropsFloatX = 200000, kPaletteFloatX = 300000, kTabsFloatX = 400000;
inline constexpr float kDialogX = 430000, kDialogStep = 10000;   ///< of the first dialog, and from one to the next
/// Positions computed from values are kept within this, so that a huge one cannot upset the drawing: beyond every panel.
inline constexpr float kFarPx = 600000;
inline constexpr Surface kPanels[4] = { Surface::Palette, Surface::Scope, Surface::Props, Surface::Tabs };
inline constexpr Surface kDialogs[] = { Surface::Find, Surface::Examples, Surface::Component, Surface::Settings, Surface::About, Surface::Source, Surface::Explorer };
inline constexpr int kDialogCount = static_cast<int>(sizeof(kDialogs) / sizeof(kDialogs[0]));
static_assert(kFarPx > kTabsFloatX + 100000 && kFarPx > kDialogX + kDialogStep * (kDialogCount + 1));

inline constexpr bool isDialog(Surface s) { return s >= Surface::Find; }
inline constexpr int dialogIndex(Surface s) { return static_cast<int>(s) - static_cast<int>(Surface::Find); }
inline constexpr float dialogX(Surface s) { return kDialogX + kDialogStep * static_cast<float>(dialogIndex(s)); }

/// A dialog's window: its client area now, the smallest it may be (the same as the first: it cannot be resized).
struct DialogPlace {
    float w = 0, h = 0, minW = 0, minH = 0;
    int asked = 0;                              ///< counts the times it was opened or asked for again: its window comes to the front
    Surface from = Surface::Main;               ///< the surface that had the keys when it opened: they go back there
};
/// UiState::dialogs: all of them, and which surface has the keys.
struct DialogPlaces {
    DialogPlace at[kDialogCount] = { { 620, 470, 420, 250 }, { 1180, 800, 640, 430 }, { 1080, 680, 780, 450 }, { 880, 570, 720, 500 }, { 560, 300, 560, 300 }, { 760, 420, 680, 420 }, { 1240, 780, 980, 480 } };
    Surface active = Surface::Main;
    bool toMain = false;                        ///< the main window is to get the focus while the dialog stays: a part is to be placed
    bool dirty = true;                          ///< something changed since their windows were drawn
    DialogPlace& of(Surface s) { return at[dialogIndex(s)]; }
    const DialogPlace& of(Surface s) const { return at[dialogIndex(s)]; }
};

}  // namespace ohm
