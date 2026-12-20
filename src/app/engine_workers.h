// src/app/engine_workers.h - a few threads that run the same task for indices 0 .. count-1 while the caller works on
// something else: the engine steps its tolerance ghosts on them, beside the main run.  Own header.
#pragma once
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace ohm {

class Workers {
public:
    /// threads 0: the processor's threads less two (the window and the analyses have theirs), at most 8, at least 1.
    /// Below 0: none, wait() runs every task on the calling thread.
    explicit Workers(int threads = 0) {
        if (threads == 0) threads = std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 2, 1, 8);
        for (int k = 0; k < threads; ++k) pool_.emplace_back([this] { loop(); });
    }
    ~Workers() {
        {
            std::lock_guard lock(m_);
            stop_ = true;
        }
        wake_.notify_all();
        for (std::thread& t : pool_) t.join();
    }
    Workers(const Workers&) = delete;
    Workers& operator=(const Workers&) = delete;
    int threads() const { return static_cast<int>(pool_.size()); }

    /// Starts fn(i) for every i in 0 .. count-1 on the workers and returns at once; wait() returns when all are done.
    /// fn must stay alive until then.  One batch at a time.
    void start(int count, const std::function<void(int)>* fn) {
        {
            std::lock_guard lock(m_);
            fn_ = fn;
            count_ = count;
            next_.store(0);
            left_ = count;
            ++batch_;
        }
        wake_.notify_all();
    }
    /// Takes the tasks no worker has taken yet on this thread, then waits for the rest.
    void wait() {
        run();
        std::unique_lock lock(m_);
        done_.wait(lock, [this] { return left_ == 0; });
    }

private:
    void run() {
        for (;;) {
            const int i = next_.fetch_add(1);
            if (i >= count_) return;
            (*fn_)(i);
            std::lock_guard lock(m_);
            if (--left_ == 0) done_.notify_all();
        }
    }
    void loop() {
        long long seen = 0;
        for (;;) {
            {
                std::unique_lock lock(m_);
                wake_.wait(lock, [&] { return stop_ || batch_ != seen; });
                if (stop_) return;
                seen = batch_;
            }
            run();
        }
    }

    std::vector<std::thread> pool_;
    std::mutex m_;
    std::condition_variable wake_, done_;
    const std::function<void(int)>* fn_ = nullptr;
    int count_ = 0, left_ = 0;
    std::atomic<int> next_{ 0 };
    long long batch_ = 0;
    bool stop_ = false;
};

}  // namespace ohm
