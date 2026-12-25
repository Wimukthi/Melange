// src/app/own_component.cpp - reads and writes the person's own components (own_component.h).
#include "own_component.h"

#include "../core/component.h"
#include "render_internal.h"  // wide()

#include <windows.h>

#include <algorithm>
#include <fstream>

namespace ohm {

namespace {
namespace fs = std::filesystem;
const char kOwnHead[] = "* Made with Melange's component editor";

std::string utf8Of(const std::wstring& w) {
    const int size = static_cast<int>(w.size()), n = WideCharToMultiByte(CP_UTF8, 0, w.data(), size, nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(std::max(n, 0)), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), size, s.data(), n, nullptr, nullptr);
    return s;
}
}  // namespace

std::string readModelText(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::string s(1 << 20, '\0');
    in.read(s.data(), static_cast<std::streamsize>(s.size()));
    s.resize(static_cast<size_t>(in.gcount()));
    if (s.size() >= 2 && s[0] == '\xFF' && s[1] == '\xFE') {   // UTF-16, as LTspice writes some
        std::wstring w((s.size() - 2) / 2, L'\0');
        memcpy(w.data(), s.data() + 2, w.size() * 2);
        return utf8Of(w);
    }
    const int n = static_cast<int>(s.size());
    if (n > 0 && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), n, nullptr, 0) == 0) {   // an older Windows file
        std::wstring w(static_cast<size_t>(MultiByteToWideChar(1252, 0, s.data(), n, nullptr, 0)), L'\0');
        MultiByteToWideChar(1252, 0, s.data(), n, w.data(), static_cast<int>(w.size()));
        return utf8Of(w);
    }
    return s;
}

std::string ownComponent(const fs::path& folder, const std::string& name) {
    if (!componentNameError(name).empty()) return {};
    const std::string text = readModelText(folder / (wide(name) + L".lib"));
    return text.rfind(kOwnHead, 0) == 0 ? text : std::string();
}

std::string keepComponent(const fs::path& folder, const std::string& name, const std::string& text) {
    if (const std::string wrong = componentNameError(name); !wrong.empty()) return wrong;
    const fs::path file = folder / (wide(name) + L".lib");
    std::error_code ec;
    fs::create_directories(folder, ec);
    if (fs::exists(file, ec)) {
        if (readModelText(file).rfind(kOwnHead, 0) != 0) return "Your Libraries folder has a file " + name + ".lib that was not made here. Choose another name.";
        fs::path old = file;
        old.replace_extension(L".lib.old");
        fs::copy_file(file, old, fs::copy_options::overwrite_existing, ec);
        if (ec) return "Cannot keep a copy of the " + name + " that is there, so it was not replaced";
    }
    fs::path tmp = file;
    tmp += L".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out << text;
        out.close();
        if (!out) return "Cannot write into Documents\\Melange\\Libraries";
    }
    fs::rename(tmp, file, ec);
    if (ec) return "Cannot write " + name + ".lib into Documents\\Melange\\Libraries";
    return {};
}

std::string keepTip(const fs::path& folder, const std::string& name, const std::string& text) {
    const fs::path file = folder / (wide(name) + L".txt");
    std::error_code ec;
    fs::create_directories(folder, ec);
    if (fs::exists(file, ec)) return "Your Hints folder has a tip called " + name + " already. Ask for another name.";
    std::ofstream out(file, std::ios::binary);
    out << text;
    out.close();
    return out ? std::string() : "Cannot write into Documents\\Melange\\Hints";
}

}  // namespace ohm
