// src/core/sim_jobs.cpp - JobPool and JobState (jobs.h).
#include "jobs.h"

#include <algorithm>

namespace ohm {

void JobState::finish() {
    {
        std::lock_guard lock(m);
        done = true;
    }
    cv.notify_all();
}

JobPool::JobPool(int threads) {
    if (threads <= 0) threads = std::max(1, static_cast<int>(std::thread::hardware_concurrency()) - 1);
    for (int k = 0; k < threads; ++k) workers_.emplace_back([this] { loop(); });
}

JobPool::~JobPool() {
    std::deque<Item> left;
    {
        std::lock_guard lock(m_);
        stop_ = true;
        left.swap(queue_);
        for (const auto& st : running_) st->cancel = true;
    }
    cv_.notify_all();
    for (Item& it : left) {
        it.state->cancelled = true;
        it.state->error = Cancelled().what();
        it.state->finish();
    }
    for (std::thread& t : workers_) t.join();
}

void JobPool::post(std::shared_ptr<JobState> state, std::function<void()> work) {
    {
        std::lock_guard lock(m_);
        queue_.push_back({ std::move(state), std::move(work) });
    }
    cv_.notify_one();
}

void JobPool::loop() {
    for (;;) {
        Item it;
        {
            std::unique_lock lock(m_);
            cv_.wait(lock, [&] { return stop_ || !queue_.empty(); });
            if (stop_) return;
            it = std::move(queue_.front());
            queue_.pop_front();
            running_.push_back(it.state);
        }
        it.work();   // never throws: submit() catches everything
        std::lock_guard lock(m_);
        running_.erase(std::find(running_.begin(), running_.end(), it.state));
    }
}

}  // namespace ohm
