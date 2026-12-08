// src/app/main.cpp - wWinMain: per-monitor DPI awareness; with --screenshot it renders one frame
// offscreen and returns its code, otherwise it returns 0 (the window comes in a later task).
#include <windows.h>
#include <shellapi.h>

#include <string>
#include <vector>

#include "ui.h"

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    // Per-monitor DPI awareness v2; the manifest requests it too.
    const BOOL aware = SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    (void)aware;

    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::vector<std::wstring> args;
    if (argv != nullptr) {
        for (int i = 0; i < argc; ++i) args.emplace_back(argv[i]);
        LocalFree(argv);
    }

    for (const std::wstring& a : args)
        if (a == L"--screenshot") return ohm::runScreenshot(args);

    return 0;
}