// src/app/window_loop.cpp - the message loop: when the circuit moves on, when a frame is drawn, when to wait.
#include "window.h"

#include <d2d1.h>

#include <algorithm>
#include <string>

namespace ohm {

namespace {

/// The wall clock in seconds, from QueryPerformanceCounter.
double qpcSeconds() {
    static const double kFreq = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return static_cast<double>(f.QuadPart);
    }();
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return static_cast<double>(t.QuadPart) / kFreq;
}

/// The shortest time between two frames of the running circuit.  A little below 1/60 s, so that a 60 Hz display
/// sets the pace itself and no refresh is missed.
constexpr double kFrame = 0.014;

}  // namespace

/// Waits for the time or the next message.  The ordinary timeouts are too coarse for this (15.6 ms).
void Window::waitFor(double seconds) {
    if (frameTimer_ == nullptr)
        frameTimer_ = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    LARGE_INTEGER due;
    due.QuadPart = -std::max<LONGLONG>(static_cast<LONGLONG>(seconds * 1e7), 1);  // relative, in units of 100 ns
    if (frameTimer_ != nullptr && SetWaitableTimer(frameTimer_, &due, 0, nullptr, nullptr, FALSE))
        MsgWaitForMultipleObjectsEx(1, &frameTimer_, 100, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    else
        MsgWaitForMultipleObjectsEx(0, nullptr, 10, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
}

int Window::run(const std::string& file) {
    if (hwnd_ == nullptr) return 1;
    if (!file.empty()) app_.load(file);
    else if (app_.ui.prefs.startWith == 2) app_.newFile();
    else if (app_.ui.prefs.startWith == 1 && !app_.ui.prefs.lastFile.empty()) app_.load(app_.ui.prefs.lastFile);
    else if (app_.ui.prefs.runOnOpen == 0) app_.command(Act::Run);   // the example was opened before the settings were read
    updatesAtStart();
    app_.eng.setThreaded(true);   // the live run on its own thread: it may use a whole core while the window draws
    SetTimer(hwnd_, 1, 100, nullptr);  // wakes the loop so that messages can expire
    double last = qpcSeconds(), lastPaint = last;
    int code = 0;
    bool quit = false;
    while (!quit) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                quit = true;
                code = static_cast<int>(msg.wParam);
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (quit) break;
        if (IsIconic(hwnd_)) {
            // Minimised: no picture and no CPU; wake on any message.
            MsgWaitForMultipleObjectsEx(0, nullptr, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            last = qpcSeconds();
            continue;
        }
        const double now = qpcSeconds();
        // The running circuit moves about 60 times a second, whatever the display can do; what the user does in
        // between is drawn at once.  tick(0) tells whether there is something, without moving the circuit.
        const double rest = lastPaint + kFrame - now;
        if (rest > 0 && app_.eng.running() && app_.eng.error().empty()) {
            if (app_.tick(0)) paint();
            else waitFor(rest);
            codeFrame(0);
            setTitle();
            continue;
        }
        const double wall = now - last;
        last = now;
        // A frame drawn while the display is off never arrives: draw again until one does.
        codeFrame(wall);
        const bool lost = target_ != nullptr && (target_->CheckWindowState() & D2D1_WINDOW_STATE_OCCLUDED) != 0;
        const bool again = lost && now - lastPaint >= 0.5;
        if (app_.tick(wall) || again) {
            lastPaint = now;
            paint();  // EndDraw waits for the display's refresh: the frame rate is its
            // Behind other windows or on a switched-off display EndDraw does not wait: slow down here.
            if (target_ != nullptr && (target_->CheckWindowState() & D2D1_WINDOW_STATE_OCCLUDED) != 0)
                MsgWaitForMultipleObjectsEx(0, nullptr, 50, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        } else {
            // Nothing changes: wait for a message or the timer; use no CPU.
            MsgWaitForMultipleObjectsEx(0, nullptr, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        }
        setTitle();
    }
    KillTimer(hwnd_, 1);
    return code;
}

}  // namespace ohm
