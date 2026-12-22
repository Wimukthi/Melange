// src/app/screenshot_component.h - the component editor as --screenshot --component shows it.
#pragma once
#include <string>
#include "editor.h"
#include "ui.h"

namespace ohm {

/// A file with a model, "new" (empty), "drawing" (from the last sheet), "ask" (the page for an AI chat), or that page with
/// a service: "ask-claude", "ask-send" (before it sends), "ask-busy", "ask-failed", "ask-local".
void showComponent(UiState& ui, const Editor& ed, const std::wstring& what);

/// The providers for the settings' page AI; "AI models": with a list of models.
void showProviders(UiState& ui, const std::wstring& page);

}  // namespace ohm
