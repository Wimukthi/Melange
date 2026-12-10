// tests/test_jobs.cpp - the job pool (jobs.h): results, errors, cancel, progress, the slot that keeps the newest job,
// and a pool destroyed with work still waiting.
#include <chrono>
#include <thread>
#include "check.h"
#include "../src/core/jobs.h"

using namespace ohm;

namespace {

/// A transient of an RC that takes a long time: ten million steps.
Dataset longRun(const RunControl& rc) {
    Circuit c;
    Component v;
    v.id = "V1";
    v.type = "V";
    v.nodes = { "a", "0" };
    v.setWave({ Wave::Type::Sine, 0, 1, 1e3, 0, 0.5 });
    Component r;
    r.id = "R1";
    r.type = "R";
    r.nodes = { "a", "b" };
    Component cap;
    cap.id = "C1";
    cap.type = "C";
    cap.nodes = { "b", "0" };
    c.components = { v, r, cap };
    Analysis a;
    a.type = Analysis::Type::Tran;
    a.tstep = 1e-7;
    a.tstop = 1.0;
    a.save = { "V(b)" };
    return run(c, a, rc);
}

double seconds(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

}  // namespace

TEST(jobs_results_and_errors) {
    JobPool pool(4);
    CHECK(pool.threads() == 4);
    std::vector<Job<int>> jobs;
    for (int k = 0; k < 50; ++k) jobs.push_back(submit<int>(pool, [k](const RunControl&) { return k * k; }));
    for (int k = 0; k < 50; ++k) {
        jobs[static_cast<size_t>(k)].wait();
        CHECK(jobs[static_cast<size_t>(k)].ok() && jobs[static_cast<size_t>(k)].result() == k * k);
    }
    Job<int> bad = submit<int>(pool, [](const RunControl&) -> int { throw CircuitError("no such node"); });
    bad.wait();
    CHECK(bad.done() && !bad.ok() && !bad.cancelled() && bad.error() == "no such node");
    Job<int> worse = submit<int>(pool, [](const RunControl&) -> int { throw 5; });
    worse.wait();
    CHECK(!worse.ok() && !worse.error().empty());
    CHECK(!Job<int>().done() && JobPool().threads() >= 1);
}

TEST(jobs_cancel_and_progress) {
    JobPool pool(1);
    std::atomic<int> called{ 0 };
    Job<Dataset> j = submit<Dataset>(pool, longRun, [&] { ++called; });
    const auto t0 = std::chrono::steady_clock::now();
    while (j.progress() <= 0 && seconds(t0) < 20) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    CHECK(j.progress() > 0 && j.progress() < 1 && !j.done());
    const auto t1 = std::chrono::steady_clock::now();
    j.cancel();
    j.wait();
    CHECK_MSG(seconds(t1) < 0.5, "cancel took " + std::to_string(seconds(t1)) + " s");
    CHECK(j.cancelled() && !j.ok() && called == 1);
}

TEST(jobs_slot_keeps_the_newest) {
    JobPool pool(2);
    JobSlot<Dataset> slot;
    CHECK(!slot.take() && !slot.busy());
    slot.start(pool, longRun);
    slot.start(pool, [](const RunControl&) { return Dataset{}; });   // the long one is cancelled
    slot.wait();
    const auto got = slot.take();
    CHECK(got && got->ok() && got->result().signals.empty());
    CHECK(!slot.take() && !slot.busy());
}

TEST(jobs_pool_destroyed_with_work_waiting) {
    std::atomic<int> called{ 0 };
    std::vector<Job<Dataset>> waiting;
    Job<Dataset> running;
    const auto t0 = std::chrono::steady_clock::now();
    {
        JobPool pool(1);
        running = submit<Dataset>(pool, longRun, [&] { ++called; });
        for (int k = 0; k < 3; ++k) waiting.push_back(submit<Dataset>(pool, longRun, [&] { ++called; }));
        while (running.progress() <= 0 && seconds(t0) < 20) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK(seconds(t0) < 20);
    CHECK(running.cancelled() && called == 1);   // only the running one finished and called back
    for (const auto& w : waiting) CHECK(w.done() && w.cancelled());
}
