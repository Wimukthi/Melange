// src/app/window_net.h - the handles of WinHTTP, for the two files that may use the network: window_update.cpp and
// window_ai.cpp (tools/lint.py).
#pragma once
#include <windows.h>
#include <winhttp.h>

namespace ohm {

struct Net {
    HINTERNET h = nullptr;
    explicit Net(HINTERNET handle) : h(handle) {}
    ~Net() {
        if (h != nullptr) WinHttpCloseHandle(h);
    }
    Net(const Net&) = delete;
    Net& operator=(const Net&) = delete;
};

}  // namespace ohm
