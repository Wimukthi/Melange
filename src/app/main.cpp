// src/app/main.cpp - wWinMain: per-monitor DPI awareness; --screenshot renders one frame
// offscreen, --smoke drives a hidden window (both in window_smoke.cpp and the screenshot
// module); a plain start opens the window, and a file argument opens that file at startup.
#include <windows.h>
#include <shellapi.h>

#include <string>
#include <vector>

#include "ui.h"
#include "window.h"

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    // Per-monitor DPI awareness v2; the manifest requests it too.
    const BOOL aware = SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    (void)aware;

    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::vector<std::wstring> args;
    std::wstring file;
    if (argv != nullptr) {
        for (int i = 0; i < argc; ++i) {
            const std::wstring a = argv[i];
            args.push_back(a);  // args[0] is the program; the modes parse the options from there
            if (i == 0) continue;
            if (!a.empty() && (a[0] == L'-' || a[0] == L'/')) continue;  // an option, not a file
            if (file.empty()) file = a;
        }
        LocalFree(argv);
    }

    for (const std::wstring& a : args) {
        if (a == L"--look-for-updates" && args.size() >= 4) return ohm::lookForUpdatesNow(args[2], args[3]);
        if (a == L"--ask-ai") return ohm::askAiNow(args);
        if (a == L"--screenshot") return ohm::runScreenshot(args);
        if (a == L"--window-shot") {
            ohm::Window w(instance, false);
            return w.windowShot(args);
        }
        if (a == L"--smoke") {
            ohm::Window w(instance, false);
            return w.smoke(args);
        }
    }

    for (size_t i = 1; i < args.size(); ++i)
        if (args[i].rfind(L"--", 0) == 0) return 2;   // an option it does not know: no window

    ohm::Window window(instance);
    return window.run(ohm::toUtf8(file));
}