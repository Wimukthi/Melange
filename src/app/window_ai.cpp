// src/app/window_ai.cpp - asks an AI service (core/service.h) on a thread of its own, when the person
// has said so, and keeps the services' keys in Windows' credential store.  A key goes from there into the request and
// nowhere else: to the host it was entered for, over https or to this computer, never on to another address.
#include "window.h"

#include "app_internal.h"
#include "render_internal.h"  // wide()
#include "window_net.h"

#include <wincred.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>

namespace ohm {

namespace {

constexpr UINT kAiNews = WM_APP + 21;       ///< lParam: an AiNews*, the window's now
constexpr const wchar_t* kFormHeaders = L"Content-Type: application/json\r\n";

std::wstring keyName(const std::string& host) { return L"Melange:" + wide(host); }

std::string keptKey(const std::string& host) {
    PCREDENTIALW c = nullptr;
    if (host.empty() || !CredReadW(keyName(host).c_str(), CRED_TYPE_GENERIC, 0, &c)) return {};
    std::string key(reinterpret_cast<const char*>(c->CredentialBlob), c->CredentialBlobSize);
    CredFree(c);
    return keyError(key).empty() ? key : std::string();
}

/// The question under way.  Stop closes its connection, which ends a wait for the service at once.
struct Talk {
    int run = 0;
    std::atomic<bool> stop{ false };
    std::mutex lock;
    HINTERNET open = nullptr;
    bool hold(HINTERNET h) {
        const std::lock_guard<std::mutex> g(lock);
        if (stop) return false;
        open = h;
        return true;
    }
    void close() {
        const std::lock_guard<std::mutex> g(lock);
        if (open != nullptr) WinHttpCloseHandle(open);
        open = nullptr;
    }
};
std::string keep(const std::string& host, const std::string& key) {
    if (host.empty()) return "There is no service to keep a key for";
    std::wstring name = keyName(host);
    if (key.empty()) {
        if (CredDeleteW(name.c_str(), CRED_TYPE_GENERIC, 0) || GetLastError() == ERROR_NOT_FOUND) return {};
        return "Windows did not forget the key";
    }
    std::wstring user = L"Melange";
    CREDENTIALW c = {};
    c.Type = CRED_TYPE_GENERIC;
    c.TargetName = name.data();
    c.UserName = user.data();
    c.CredentialBlob = reinterpret_cast<LPBYTE>(const_cast<char*>(key.data()));
    c.CredentialBlobSize = static_cast<DWORD>(key.size());
    c.Persist = CRED_PERSIST_LOCAL_MACHINE;   // this person on this computer
    return CredWriteW(&c, 0) ? std::string() : "Windows did not keep the key";
}

std::shared_ptr<Talk> gTalk;    // the window's thread only
int gRuns = 0;

/// One request; `take` gets the reply's bytes when the status is 200, `body` them when it is another.  The status, 0
/// when there was no answer.
template <class Take>
int fetch(Talk& talk, const std::string& url, const std::wstring& headers, const std::string* post, std::string& body, int& retryAfter, Take take) {
    if (!serviceUrlError(url).empty()) return 0;
    const bool local = serviceLocal(url);
    const std::wstring w = wide(url);
    wchar_t host[256] = {}, path[2048] = {};
    URL_COMPONENTS c = { sizeof(c) };
    c.lpszHostName = host;
    c.dwHostNameLength = 256;
    c.lpszUrlPath = path;
    c.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(w.c_str(), 0, 0, &c)) return 0;
    const Net session(WinHttpOpen(L"Melange", local ? WINHTTP_ACCESS_TYPE_NO_PROXY : WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (session.h == nullptr) return 0;
    WinHttpSetTimeouts(session.h, 10000, 10000, 120000, 900000);   // a model on this computer may read for minutes before its first word
    const Net connection(WinHttpConnect(session.h, host, c.nPort, 0));
    if (connection.h == nullptr) return 0;
    const HINTERNET request = WinHttpOpenRequest(connection.h, post != nullptr ? L"POST" : L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                                 c.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
    if (request == nullptr) return 0;
    if (!talk.hold(request)) {
        WinHttpCloseHandle(request);
        return 0;
    }
    int status = 0;
    DWORD never = WINHTTP_OPTION_REDIRECT_POLICY_NEVER, noCookies = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
    const bool set = WinHttpSetOption(request, WINHTTP_OPTION_REDIRECT_POLICY, &never, sizeof(never)) && WinHttpSetOption(request, WINHTTP_OPTION_DISABLE_FEATURE, &noCookies, sizeof(noCookies));
    const DWORD length = post != nullptr ? static_cast<DWORD>(post->size()) : 0;
    if (set && WinHttpSendRequest(request, headers.c_str(), static_cast<DWORD>(headers.size()), post != nullptr ? const_cast<char*>(post->data()) : WINHTTP_NO_REQUEST_DATA, length, length, 0) &&
        WinHttpReceiveResponse(request, nullptr)) {
        DWORD code = 0, size = sizeof(code);
        if (WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &size, WINHTTP_NO_HEADER_INDEX)) status = static_cast<int>(code);
        wchar_t wait[32] = {};
        size = sizeof(wait) - sizeof(wchar_t);
        if (WinHttpQueryHeaders(request, WINHTTP_QUERY_CUSTOM, L"retry-after", wait, &size, WINHTTP_NO_HEADER_INDEX)) retryAfter = std::clamp(_wtoi(wait), 0, 3600);
        char piece[16384];
        for (size_t all = 0; status != 0 && !talk.stop;) {
            DWORD there = 0, got = 0;
            if (!WinHttpQueryDataAvailable(request, &there)) break;   // reading without asking first waits for a full buffer
            if (there == 0) break;
            if (!WinHttpReadData(request, piece, std::min<DWORD>(there, sizeof(piece)), &got)) break;
            if ((all += got) > 50000000) break;   // no answer is that long
            if (status == 200) take(piece, got);
            else if (body.size() < 100000) body.append(piece, got);
        }
    }
    talk.close();
    return status;
}

void ask(HWND window, const std::shared_ptr<Talk>& talk, const AiAsk& q) {
    using Clock = std::chrono::steady_clock;
    const auto began = Clock::now();
    auto told = began;
    const auto tell = [&](AiNews n) {
        n.run = talk->run;
        n.seconds = std::chrono::duration<double>(Clock::now() - began).count();
        auto* p = new AiNews(std::move(n));
        if (!PostMessageW(window, kAiNews, 0, reinterpret_cast<LPARAM>(p))) delete p;
    };
    const auto fail = [&](const std::string& why) {
        AiNews n;
        n.done = true;
        n.error = why;
        tell(n);
    };
    const bool local = serviceLocal(q.url);
    const std::string key = keptKey(q.keyHost);
    std::wstring headers = kFormHeaders;
    if (q.claude) headers += L"anthropic-version: 2026-10-21\r\n";
    if (q.fallback) headers += L"anthropic-beta: server-side-fallback-2026-07-01\r\n";
    if (!key.empty()) headers += (q.claude ? L"x-api-key: " : L"Authorization: Bearer ") + wide(key) + L"\r\n";
    std::string model = q.model;
    int retryAfter = 0;
    if (q.list || model.empty()) {
        std::string list, body;
        const int status = fetch(*talk, modelsUrl(q.url), headers, nullptr, body, retryAfter, [&](const char* p, size_t n) { list.append(p, n); });
        if (talk->stop) return;
        if (status == 0 || status == 401) return fail(statusText(status, body, local, !key.empty()));
        if (q.list) {
            if (status != 200) return fail(statusText(status, body, local, !key.empty()));
            AiNews n;
            n.done = true;
            n.text = list;
            return tell(n);
        }
        if (const std::vector<std::string> names = modelNames(list); !names.empty()) model = names[0];   // a server without a list has one model, and takes a question without a name
    }
    const std::string post = askBody(q, model);
    for (int attempt = 0;; ++attempt) {
        AiReply r(q.claude);
        std::string body;
        retryAfter = 0;
        const int status = fetch(*talk, q.url, headers, &post, body, retryAfter, [&](const char* p, size_t n) {
            r.feed(p, n);
            if (Clock::now() - told < std::chrono::milliseconds(300)) return;
            told = Clock::now();
            AiNews n2;
            n2.letters = r.text.size();
            tell(n2);
        });
        if (talk->stop) return;
        if (status == 200) {
            r.finish();
            AiNews n;
            n.done = true;
            n.text = r.text;
            n.error = r.error;
            n.letters = r.text.size();
            n.tokensIn = r.tokensIn;
            n.tokensOut = r.tokensOut;
            return tell(n);
        }
        const int wait = retryAfter > 0 ? retryAfter : attempt == 0 ? 2 : 8;
        if (attempt >= 2 || !worthRetrying(status) || wait > 30) return fail(statusText(status, body, local, !key.empty()));
        for (int k = 0; k < wait * 10 && !talk->stop; ++k) Sleep(100);
        if (talk->stop) return;
    }
}

}  // namespace

bool Window::keyKept(const std::string& host) { return !keptKey(host).empty(); }

std::string Window::keepKey(const std::string& host, const std::string& key) { return keep(host, key); }

int Window::askAi(const AiAsk& q) {
    stopAi();
    gTalk = std::make_shared<Talk>();
    gTalk->run = ++gRuns;
    std::thread(ask, hwnd_, gTalk, q).detach();
    return gTalk->run;
}

void Window::stopAi() {
    if (gTalk == nullptr) return;
    gTalk->stop = true;
    gTalk->close();
    gTalk.reset();
}

bool Window::aiMessage(UINT msg, LPARAM lp) {
    if (msg != kAiNews) return false;
    const std::unique_ptr<AiNews> n(reinterpret_cast<AiNews*>(lp));
    FrameDesk::aiNews(app_, *n);
    app_.redraw();
    return true;
}

AiNews askAiHere(const AiAsk& q) {
    const HWND window = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
    auto talk = std::make_shared<Talk>();
    talk->run = 1;
    std::thread worker(ask, window, talk, q);
    AiNews last;
    while (!last.done) {
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 50, QS_ALLINPUT);
        for (MSG m; !last.done && PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE);)
            if (m.message == kAiNews) last = *std::unique_ptr<AiNews>(reinterpret_cast<AiNews*>(m.lParam));
    }
    worker.join();
    DestroyWindow(window);
    return last;
}

/// --ask-ai FILE.pdf MODEL|-|list ADDRESS OUT.txt [SECONDS [KEY]]: the question sent to a server on this computer and what
/// comes back, for tests of the network and the key store.  SECONDS: stopped after them (0 not); KEY: kept, used, forgotten.
int askAiNow(const std::vector<std::wstring>& args) {
    if (args.size() < 6) return 2;
    AiService s;
    s.name = "Test";
    s.url = toUtf8(args[4]);
    if (args[3] != L"-") s.model.name = toUtf8(args[3]);
    s.model.fallback = s.claude();
    const std::string host = serviceHost(s.url);
    if (!serviceLocal(s.url)) return 3;   // never one that costs money
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
    const Datasheet d = readDatasheet(args[2]);
    std::ofstream out(std::filesystem::path(args[5]), std::ios::binary);
    out << "pages=" << d.pages.size() << "\n";
    if (const std::string wrong = datasheetError(s, d); !wrong.empty()) return out << "sheet=" << wrong << "\n", 0;
    const std::string key = args.size() > 7 ? toUtf8(args[7]) : "";
    if (!key.empty()) out << "kept=" << keep(host, key) << (keptKey(host) == key ? "yes" : "no") << "\n";
    const HWND window = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
    auto talk = std::make_shared<Talk>();
    talk->run = 1;
    std::thread worker(ask, window, talk, args[3] == L"list" ? askModels(s) : aiAsk(s, "The question", d));
    const double stopAt = args.size() > 6 ? _wtof(args[6].c_str()) : 0;
    const ULONGLONG began = GetTickCount64();
    int news = 0;
    for (bool done = false; !done;) {
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 50, QS_ALLINPUT);
        for (MSG m; !done && PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE);) {
            if (m.message != kAiNews) continue;
            const std::unique_ptr<AiNews> n(reinterpret_cast<AiNews*>(m.lParam));
            ++news;
            if (n->done) done = true, out << "text=" << n->text << "\nerror=" << n->error << "\ntokens=" << n->tokensIn << " " << n->tokensOut << "\n";
        }
        if (!done && stopAt > 0 && static_cast<double>(GetTickCount64() - began) > stopAt * 1000) {
            talk->stop = true;
            talk->close();
            done = true;
        }
    }
    const ULONGLONG ended = GetTickCount64();
    worker.join();
    out << "news=" << news << "\njoined=" << GetTickCount64() - ended << " ms\n";
    if (!key.empty()) out << "forgotten=" << keep(host, "") << (keptKey(host).empty() ? "yes" : "no") << "\n";
    return 0;
}

}  // namespace ohm
