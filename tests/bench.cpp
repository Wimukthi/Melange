// tests/bench.cpp - how fast each example simulates: circuit time through the engine, as the app runs it.
// melange_bench [filter|all] [screens] [--profile] [--ghosts] [--bode] [--frames]   (--ghosts: every example in Real mode with its ghosts)
//   prints the wall time per screen, the engine steps and the time per step.  --profile samples the running thread
//   every millisecond and prints where the time went, by function (needs a build with debug information).
#include "../src/app/engine.h"
#include "../src/core/schematic.h"
#include "../src/core/sch_analysis.h"
#include "../src/app/editor_internal.h"
#include "../src/core/library.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <map>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dbghelp.h>
#include <timeapi.h>
#pragma comment(lib, "dbghelp.lib")

namespace {
struct Sampler {
    std::vector<DWORD64> pcs;
    std::atomic<bool> stop{ false };
    std::thread t;
    void start(HANDLE target) {
        t = std::thread([this, target] {
            timeBeginPeriod(1);
            while (!stop) {
                if (SuspendThread(target) != static_cast<DWORD>(-1)) {
                    CONTEXT c{};
                    c.ContextFlags = CONTEXT_CONTROL;
                    if (GetThreadContext(target, &c)) pcs.push_back(c.Rip);
                    ResumeThread(target);
                }
                Sleep(1);
            }
            timeEndPeriod(1);
        });
    }
    void finish() {
        stop = true;
        t.join();
    }
    void report() const {
        HANDLE proc = GetCurrentProcess();
        SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
        SymInitialize(proc, nullptr, TRUE);
        std::map<std::string, int> by;
        alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 512];
        for (DWORD64 pc : pcs) {
            auto* s = reinterpret_cast<SYMBOL_INFO*>(buf);
            std::memset(buf, 0, sizeof(buf));
            s->SizeOfStruct = sizeof(SYMBOL_INFO);
            s->MaxNameLen = 511;
            DWORD64 off = 0;
            by[SymFromAddr(proc, pc, &off, s) ? std::string(s->Name, s->NameLen) : "?"]++;
        }
        std::vector<std::pair<int, std::string>> top;
        for (auto& [k, v] : by) top.push_back({ v, k });
        std::sort(top.rbegin(), top.rend());
        std::printf("%zu samples\n", pcs.size());
        for (size_t i = 0; i < top.size() && i < 40; ++i)
            std::printf("%6.1f %%  %s\n", 100.0 * top[i].first / pcs.size(), top[i].second.substr(0, 150).c_str());
    }
};
}  // namespace
#endif

int main(int argc, char** argv) {
    std::vector<std::string> args;
    bool profile = false, ghosts = false, bode = false, frames = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--profile") == 0) profile = true;
        else if (std::strcmp(argv[i], "--ghosts") == 0) ghosts = true;
        else if (std::strcmp(argv[i], "--bode") == 0) bode = true;
        else if (std::strcmp(argv[i], "--frames") == 0) frames = true;
        else args.push_back(argv[i]);
    }
    const std::string filter = !args.empty() && args[0] != "all" ? args[0] : "";
    const double screens = args.size() > 1 ? std::atof(args[1].c_str()) : 20;
#ifdef _WIN32
    Sampler sampler;
    HANDLE self = nullptr;
    if (profile) {
        DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &self, 0, FALSE, DUPLICATE_SAME_ACCESS);
        sampler.start(self);
    }
#endif
    double total = 0;
    std::printf("%-34s %10s %10s %9s\n", "example", "ms/screen", "steps", "us/step");
    for (const ohm::Example& e : ohm::examples()) {
        if (!filter.empty() && e.key.find(filter) == std::string::npos) continue;
        ohm::Engine g;
        ohm::Schematic s = e.schematic;
        if (ghosts) {
            s.real = true;
            s.ghosts = true;
            ohm::ed::refreshRealKinds(s, ohm::standardLibrary());
        }
        if (bode) {   // the AC sweep (Bode plot) instead
            const auto b0 = std::chrono::steady_clock::now();
            std::string error;
            try { ohm::runSchematic(s, ohm::defaultAnalysis(ohm::Analysis::Type::AC, s)); } catch (const ohm::CircuitError& x) { error = x.what(); }
            const double ms = std::chrono::duration<double>(std::chrono::steady_clock::now() - b0).count() * 1000;
            total += ms / 1000;
            std::printf("%-34s %10.2f ms bode%s\n", e.key.c_str(), ms, error.empty() ? "" : ("  " + error).c_str());
            continue;
        }
        if (frames) {   // as the window runs it: 2 s of frames at 60 a second, each drawing for 4 ms with the engine held
            double got[2] = { 0, 0 };
            s.secondsPerDiv *= screens;   // here: that many times the circuit time per frame, to load the PC evenly
            for (int threaded = 0; threaded < 2; ++threaded) {
                ohm::Engine w;
                w.setThreaded(threaded == 1);
                w.restart(s);
                w.setRunning(true);
                const auto f0 = std::chrono::steady_clock::now();
                auto last = f0;
                for (int f = 1; std::chrono::steady_clock::now() - f0 < std::chrono::seconds(2); ++f) {
                    const auto now = std::chrono::steady_clock::now();
                    w.advance(std::chrono::duration<double>(now - last).count());   // the time since the last frame, as the window gives it
                    last = now;
                    {
                        const ohm::Engine::Hold h(w);
                        const auto d0 = std::chrono::steady_clock::now();
                        while (std::chrono::steady_clock::now() - d0 < std::chrono::milliseconds(4)) {}
                    }
                    std::this_thread::sleep_until(f0 + std::chrono::microseconds(16667 * f));
                }
                const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - f0).count();
                got[threaded] = w.time() / (10 * s.secondsPerDiv) * 2.0 / wall;   // screens per 2 s of wall time
            }
            std::printf("%-34s %8.3f screens on the window's thread, %8.3f on its own (%.2fx; real time is 1)\n", e.key.c_str(), got[0], got[1], got[0] > 0 ? got[1] / got[0] : 0.0);
            continue;
        }
        const auto t0 = std::chrono::steady_clock::now();
        g.restart(s);
        g.simulate(e.schematic.secondsPerDiv * 10 * screens);
        const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        const long long steps = std::llround(g.time() / e.schematic.dt);   // the engine steps (each may take smaller ones inside)
        total += wall;
        std::printf("%-34s %10.2f %10lld %9.2f%s\n", e.key.c_str(), wall * 1000 / screens, steps, steps ? wall * 1e6 / steps : 0.0,
                    g.error().empty() ? "" : ("  " + g.error()).c_str());
    }
    std::printf("total %.3f s\n", total);
#ifdef _WIN32
    if (profile) {
        sampler.finish();
        sampler.report();
    }
#endif
}
