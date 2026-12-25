// src/app/own_component.h - the files of the person's own components: one NAME.lib each, in one folder.
#pragma once
#include <filesystem>
#include <string>

namespace ohm {

/// A text file as UTF-8, whatever it was written in; at most a megabyte, "" when it cannot be read.
std::string readModelText(const std::filesystem::path& file);
/// The text of a component the editor saved there; "" when there is none, or a file of that name from elsewhere.
std::string ownComponent(const std::filesystem::path& folder, const std::string& name);
/// Writes NAME.lib, whole or not at all; one that was there stays as NAME.lib.old.  "" when done, else why not: also when
/// the file there was not made by the editor.
std::string keepComponent(const std::filesystem::path& folder, const std::string& name, const std::string& text);
/// Writes a new rule of the drawing assistant as NAME.txt; one that is there stays as it is.  "" done, else why not.
std::string keepTip(const std::filesystem::path& folder, const std::string& name, const std::string& text);

}  // namespace ohm
