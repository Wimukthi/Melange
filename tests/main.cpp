// Runs every test, or the ones whose name contains argv[1].  Read-only.
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <thread>
#include "check.h"
int g_failures = 0;
std::vector<TestCase>& allTests() { static std::vector<TestCase> t; return t; }
int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::thread([] { std::this_thread::sleep_for(std::chrono::seconds(90)); std::puts("  FAIL: still running after 90 s, the test named last hangs or is far too slow"); std::_Exit(3); }).detach();
    int ran = 0, bad = 0;
    for (auto& t : allTests()) {
        if (argc > 1 && !std::strstr(t.name, argv[1])) continue;
        const int before = g_failures;
        std::printf("%s\n", t.name);
        try { t.fn(); } catch (const std::exception& e) { ++g_failures; std::printf("  FAIL %s threw: %s\n", t.name, e.what()); }
        ++ran; bad += g_failures != before;
    }
    std::printf("%d tests, %d failed\n", ran, bad);
    std::fflush(stdout);
    std::_Exit(bad || !ran ? 1 : 0);
}
