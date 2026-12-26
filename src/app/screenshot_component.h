// src/app/screenshot_component.h - the component editor as --screenshot --component shows it.
#pragma once
#include <functional>
#include <string>
#include "editor.h"
#include "ui.h"

namespace ohm {

/// A file with a model, "new" (empty), "drawing" (from the last sheet), "ask" (the page for an AI chat), or that page with
/// a service: "ask-claude", "ask-send" (before it sends), "ask-busy", "ask-failed", "ask-local".
void showComponent(UiState& ui, const Editor& ed, const std::wstring& what);

/// The parts explorer with a text, or at the group of this name.
void showParts(UiState& ui, const Editor& ed, const std::string& text);

/// The providers for the settings' page AI; "AI models": with a list of models.
void showProviders(UiState& ui, const std::wstring& page);

/// The program editor on the microcontroller `id` of the circuit, after `seconds` of simulation and these steps:
/// "go:LINE:COLUMN", "type:TEXT", "key:tab|down|esc", "act:side1" (a button, CodeDesk::act), "with:FILE" (its text).
int showCode(const Schematic& circuit, const std::string& id, const std::vector<std::string>& steps, double seconds, int mouseX, int mouseY, int w, int h, double scale, const std::wstring& path);

/// Anything drawn into a PNG file, or one frame of the main window; 0, or 1 after a message on stderr.  COM must have been started.
int savePicture(int w, int h, double scale, const std::wstring& path, const std::function<bool(ID2D1RenderTarget&)>& draw);
/// One frame into a PNG file; 0, or 1 after a message on stderr.  COM must have been started.
int savePng(const UiState& ui, const UiLayout& l, const Editor& ed, const Engine& g, const std::vector<SimRun>& runs, int w, int h, double scale, const std::wstring& path);

}  // namespace ohm
