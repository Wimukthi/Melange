// src/app/window_update.cpp - updates over the network: asks GitHub for the newest release on a thread of its own,
// downloads its installer when the person says so, and runs it once its SHA-256 is the one the release gives.  Nothing
// about the person or the machine is sent.  The only file that may use the network (tools/lint.py).
#include "window.h"

#include "render_internal.h"  // wide()
#include "update.h"
#include "version.h"

#include <shellapi.h>
#include <shlobj.h>
#include <winhttp.h>

#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>

namespace ohm {

namespace {

constexpr UINT kAnswered = WM_APP + 20;     ///< lParam: a Reply*, the window's now
constexpr size_t kMost = 300u << 20;        ///< no download is larger

struct Reply {
    bool download = false, automatic = false, newer = false;
    Release release;
    std::string text;                        ///< for the Updates page
    std::filesystem::path file;              ///< the installer
};

struct Net {
    HINTERNET h = nullptr;
    explicit Net(HINTERNET handle) : h(handle) {}
    ~Net() {
        if (h != nullptr) WinHttpCloseHandle(h);
    }
    Net(const Net&) = delete;
    Net& operator=(const Net&) = delete;
};

/// The HTTP status, 0 when there was no answer (no network).  Only https, also after a redirect.
DWORD get(const std::string& url, std::string& body) {
    const std::wstring w = wide(url);
    wchar_t host[256] = {}, path[4096] = {};
    URL_COMPONENTS c = { sizeof(c) };
    c.lpszHostName = host;
    c.dwHostNameLength = 256;
    c.lpszUrlPath = path;
    c.dwUrlPathLength = 4096;
    if (!WinHttpCrackUrl(w.c_str(), 0, 0, &c) || c.nScheme != INTERNET_SCHEME_HTTPS) return 0;
    const Net session(WinHttpOpen(L"Melange", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (session.h == nullptr) return 0;
    WinHttpSetTimeouts(session.h, 10000, 10000, 20000, 20000);
    const Net connection(WinHttpConnect(session.h, host, c.nPort, 0));
    if (connection.h == nullptr) return 0;
    const Net request(WinHttpOpenRequest(connection.h, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
    if (request.h == nullptr) return 0;
    DWORD redirect = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    WinHttpSetOption(request.h, WINHTTP_OPTION_REDIRECT_POLICY, &redirect, sizeof(redirect));
    if (!WinHttpSendRequest(request.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) || !WinHttpReceiveResponse(request.h, nullptr)) return 0;
    DWORD status = 0, size = sizeof(status);
    if (!WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX)) return 0;
    body.clear();
    for (;;) {
        DWORD there = 0, got = 0;
        if (!WinHttpQueryDataAvailable(request.h, &there)) return 0;
        if (there == 0) return status;
        if (body.size() + there > kMost) return 0;
        const size_t at = body.size();
        body.resize(at + there);
        if (!WinHttpReadData(request.h, body.data() + at, there, &got)) return 0;
        body.resize(at + got);
    }
}

Reply look(const std::string& repository) {
    Reply a;
    if (!validRepository(repository)) {
        a.text = "\"" + repository + "\" is not a GitHub repository: it needs an owner and a name, with / between them.";
        return a;
    }
    std::string body;
    const DWORD status = get("https://api.github.com/repos/" + repository + "/releases/latest", body);
    if (status == 0) a.text = "GitHub cannot be reached.";
    else if (status == 404) a.text = repository + " has no release that everyone can see: it is private, or nothing has been released yet.";
    else if (status == 403 || status == 429) a.text = "GitHub has been asked too often; try again in an hour.";
    else if (status != 200) a.text = "GitHub answered with error " + std::to_string(status) + ".";
    else if (readRelease(body, repository, MELANGE_VERSION, a.release, a.text)) a.newer = true, a.text = "Version " + a.release.version + " is there; this is " MELANGE_VERSION ".";
    else if (a.text.empty()) a.text = "This is the newest version (" MELANGE_VERSION ").";
    return a;
}

Reply download(const Release& release) {
    Reply a;
    a.download = true;
    a.release = release;
    std::string body;
    if (get(release.url, body) != 200) {
        a.text = "The download did not work.";
        return a;
    }
    if (!digestFits(body, release.digest)) {
        a.text = "The download is not the file of the release (its SHA-256 differs); it was not run.";
        return a;
    }
    wchar_t temp[MAX_PATH + 1] = {};
    GetTempPathW(MAX_PATH, temp);
    const std::filesystem::path folder = std::filesystem::path(temp) / L"Melange-update";
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    a.file = folder / wide(release.file);
    std::ofstream out(a.file, std::ios::binary | std::ios::trunc);
    out.write(body.data(), static_cast<std::streamsize>(body.size()));
    out.close();
    if (!out) a.file.clear(), a.text = "The download cannot be written to " + toUtf8(folder.wstring()) + ".";
    return a;
}

/// On a thread of its own; the window gets the answer as a message, unless it is gone by then.
template <class Work>
void inBackground(HWND window, Work work) {
    std::thread([window, work] {
        auto* a = new Reply(work());
        if (!PostMessageW(window, kAnswered, 0, reinterpret_cast<LPARAM>(a))) delete a;
    }).detach();
}

Release gReady;   // the release that Install installs

}  // namespace

void Window::lookForUpdates(bool automatic) {
    UpdateState& u = app_.ui.update;
    if (u.busy) return;
    u.busy = true;
    u.text = "Asking GitHub...";
    inBackground(hwnd_, [automatic, repository = app_.ui.prefs.repository] {
        Reply a = look(repository);
        a.automatic = automatic;
        return a;
    });
}

void Window::checkUpdates() { lookForUpdates(false); }

/// At the start: when it is wanted and the last look is long enough ago.
void Window::updatesAtStart() {
    const Settings& s = app_.ui.prefs;
    if (!keepLayout_ || s.checkUpdates == 0) return;
    const double now = static_cast<double>(std::time(nullptr));
    if (now - s.updateLast >= s.updateDays * 86400 || now < s.updateLast) lookForUpdates(true);
}

void Window::installUpdate() {
    UpdateState& u = app_.ui.update;
    if (u.busy || u.version.empty()) return;
    u.busy = true;
    u.text = "Downloading version " + gReady.version + "...";
    inBackground(hwnd_, [release = gReady] { return download(release); });
}

bool Window::updateMessage(UINT msg, LPARAM lp) {
    if (msg != kAnswered) return false;
    const std::unique_ptr<Reply> a(reinterpret_cast<Reply*>(lp));
    UpdateState& u = app_.ui.update;
    u.busy = false;
    u.text = a->text;
    app_.redraw();
    if (!a->download) {
        u.version = a->newer ? a->release.version : std::string();
        gReady = a->release;
        app_.ui.prefs.updateLast = static_cast<double>(std::time(nullptr));
        if (a->newer && a->automatic) app_.note(LogEntry::Kind::Info, "Update", a->text + "  Settings, Updates installs it.");
        saveSettings();
        return true;
    }
    if (a->file.empty()) return true;
    if (!app_.mayClose()) {
        u.text = "Version " + a->release.version + " is downloaded; Install again when the circuit may close.";
        return true;
    }
    // The file is in a folder that other programs can write: it is checked again, and held open against writing while
    // Windows starts it.
    const HANDLE hold = CreateFileW(a->file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    std::ifstream in(a->file, std::ios::binary);
    std::ostringstream bytes;
    bytes << in.rdbuf();
    const bool same = hold != INVALID_HANDLE_VALUE && digestFits(bytes.str(), a->release.digest);
    const bool started = same && reinterpret_cast<INT_PTR>(ShellExecuteW(hwnd_, L"open", a->file.c_str(), L"/SILENT", nullptr, SW_SHOWNORMAL)) > 32;
    if (hold != INVALID_HANDLE_VALUE) CloseHandle(hold);
    if (!started) {
        u.text = same ? "The installer could not be started." : "The download changed on the disk; it was not run.";
        return true;
    }
    saveSettings();
    DestroyWindow(hwnd_);   // the installer starts the new version
    return true;
}

void Window::openLink(const std::string& url) {
    if (url.rfind("https://github.com/", 0) == 0) ShellExecuteW(hwnd_, L"open", wide(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

/// --look-for-updates REPOSITORY FILE: what the Updates page would say, into a file (for tests of the network).
int lookForUpdatesNow(const std::wstring& repository, const std::wstring& file) {
    const Reply a = look(toUtf8(repository));
    std::ofstream out(std::filesystem::path(file), std::ios::binary);
    out << a.text << "\n";
    return out ? 0 : 1;
}

}  // namespace ohm
