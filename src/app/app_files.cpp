// src/app/app_files.cpp - new, open, save and save as.
#include "app_internal.h"

#include <fstream>
#include <sstream>
#include <utility>

namespace ohm {

namespace {

/// The name to suggest for a save dialog.
std::string suggestName(const std::string& name) {
    if (name.empty()) return "circuit.ohm";
    if (name.size() > 4 && name.compare(name.size() - 4, 4, ".ohm") == 0) return name;
    return name + ".ohm";
}

/// Read a whole file in binary.  False when it cannot be opened or read.
bool readFile(const std::string& path, std::string& out) {
    std::ifstream in(fromUtf8(path), std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    if (in.bad()) return false;
    out = ss.str();
    return true;
}

/// Write the document with the chosen time base: a temporary file beside the target, the stream
/// checked, then a rename over the target.  The temporary file goes away when the save failed.
/// True when it worked; the error message is set otherwise.
bool writeCircuit(App& a, const std::string& target) {
    namespace fs = std::filesystem;
    Schematic s = a.ed.whole();
    s.secondsPerDiv = a.eng.secondsPerDiv();  // the document keeps the chosen time base
    const std::string text = saveSchematic(s);
    const std::string tmpPath = target + ".tmp";
    const fs::path tmp = fromUtf8(tmpPath);
    bool ok = false;
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (out) {
            out.write(text.data(), static_cast<std::streamsize>(text.size()));
            out.close();
            ok = out.good();
        }
    }
    if (ok && a.ui.prefs.backup != 0) {
        std::error_code ec;   // the first save has nothing to keep
        fs::copy_file(fromUtf8(target), fromUtf8(target + ".bak"), fs::copy_options::overwrite_existing, ec);
    }
    if (ok) {
        std::error_code ec;
        fs::rename(tmp, fromUtf8(target), ec);
        ok = !ec;
    }
    if (!ok) {
        std::error_code ec;
        fs::remove(tmp, ec);
        a.ui.message = "Cannot save " + target;
        a.ui.messageIsError = true;
        messageAge = 0;
        return false;
    }
    a.ed.markSaved();
    return true;
}

}  // namespace

void App::newFile() {
    if (!askFirst()) return;
    Schematic s;
    s.dt = ui.prefs.newStep;
    s.secondsPerDiv = ui.prefs.newDiv;
    setDocument(std::move(s), "", "");
}

void App::openFile() {
    if (!askFirst()) return;
    const std::string path = host_.askOpen();
    if (!path.empty()) load(path);
}

void App::openExample(const std::string& key) {
    for (const Example& e : examples())
        if (e.key == key) {
            if (!askFirst()) return;
            setDocument(e.schematic, "", e.name);
            return;
        }
    note(LogEntry::Kind::Error, "File", "There is no example named " + key);
}

bool App::load(const std::string& path) {
    std::string text;
    if (!readFile(path, text)) {
        note(LogEntry::Kind::Error, "File", "Cannot read " + path);
        return false;
    }
    Schematic s;
    try {
        s = loadSchematic(text);
    } catch (const CircuitError& e) {
        note(LogEntry::Kind::Error, "File", baseNameOf(path) + ": " + e.what());
        return false;
    }
    setDocument(s, path, baseNameOf(path));
    return true;
}

bool App::save() {
    std::string target = path_;
    if (target.empty()) {
        target = host_.askSaveAs(suggestName(name_));
        if (target.empty()) return false;  // cancelled
    }
    const std::string oldPath = path_;
    const std::string oldName = name_;
    path_ = target;
    name_ = baseNameOf(target);
    if (!writeCircuit(*this, target)) {
        path_ = oldPath;
        name_ = oldName;
        dirtyPicture_ = true;
        return false;
    }
    dirtyPicture_ = true;
    return true;
}

bool App::saveAs() {
    const std::string target = host_.askSaveAs(suggestName(name_));
    if (target.empty()) return false;
    const std::string oldPath = path_;
    const std::string oldName = name_;
    path_ = target;
    name_ = baseNameOf(target);
    if (!save()) {  // save() writes to path_ and keeps it; on failure both are restored
        path_ = oldPath;
        name_ = oldName;
        return false;
    }
    return true;
}

bool App::mayClose() { return askFirst(); }

}  // namespace ohm
