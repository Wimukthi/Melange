// src/core/jobs.h - running analyses on worker threads: a pool of threads, jobs with progress, cancel and their
// result or error, and a slot that keeps only the newest of a kind of job.  No Windows headers.
#pragma once
#include <atomic>
#include <condition_variable>
#include <deque>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>
#include "analysis.h"

namespace ohm {

/// What a job shares with whoever started it.  `done` is set last, after the result or the error.
struct JobState {
    std::atomic<bool> cancel{ false };
    std::atomic<double> progress{ 0 };
    std::atomic<bool> done{ false };
    std::string error;              ///< "" when it worked
    bool cancelled = false;         ///< it stopped because it was cancelled (error then says so)
    std::mutex m;
    std::condition_variable cv;
    RunControl control() { return { &cancel, &progress }; }
    void finish();                  ///< done, and every wait() returns
};

/// Worker threads that run posted work in the order it came.  The destructor cancels the work not yet started (it is
/// done and cancelled, its callback never runs), sets the cancel flag of the running work and waits for it.
class JobPool {
public:
    explicit JobPool(int threads = 0);   ///< 0: one less than the processor's threads, at least one
    ~JobPool();
    JobPool(const JobPool&) = delete;
    JobPool& operator=(const JobPool&) = delete;
    int threads() const { return static_cast<int>(workers_.size()); }
    void post(std::shared_ptr<JobState> state, std::function<void()> work);

private:
    struct Item {
        std::shared_ptr<JobState> state;
        std::function<void()> work;
    };
    void loop();
    std::mutex m_;
    std::condition_variable cv_;
    std::deque<Item> queue_;
    std::vector<std::shared_ptr<JobState>> running_;
    bool stop_ = false;
    std::vector<std::thread> workers_;
};

/// A job that gives an R.  Copies share the job.  An empty Job (default) is never done.
template <class R>
class Job {
public:
    struct State : JobState {
        std::optional<R> value;
    };
    Job() = default;
    explicit Job(std::shared_ptr<State> s) : s_(std::move(s)) {}
    bool valid() const { return s_ != nullptr; }
    bool done() const { return s_ && s_->done.load(); }
    double progress() const { return s_ ? s_->progress.load() : 0.0; }
    void cancel() const {
        if (s_) s_->cancel = true;
    }
    void wait() const {
        if (!s_) return;
        std::unique_lock lock(s_->m);
        s_->cv.wait(lock, [&] { return s_->done.load(); });
    }
    bool ok() const { return done() && s_->value.has_value(); }   ///< done with a result
    bool cancelled() const { return done() && s_->cancelled; }
    const std::string& error() const { return s_->error; }        ///< after done: "" or the sentence for the user
    R& result() const { return *s_->value; }                       ///< only when ok()

private:
    std::shared_ptr<State> s_;
};

/// Starts fn(control) on the pool.  CircuitError, Cancelled and any other exception become the job's error;
/// `finished` (optional) runs on the worker thread after the job is done, also when it failed.
template <class R>
Job<R> submit(JobPool& pool, std::function<R(const RunControl&)> fn, std::function<void()> finished = {}) {
    auto st = std::make_shared<typename Job<R>::State>();
    pool.post(st, [st, fn = std::move(fn), finished = std::move(finished)] {
        try {
            st->value.emplace(fn(st->control()));
        } catch (const Cancelled& e) {
            st->cancelled = true;
            st->error = e.what();
        } catch (const std::exception& e) {
            st->error = *e.what() ? e.what() : "The analysis failed";
        } catch (...) {
            st->error = "The analysis failed";
        }
        st->finish();
        if (finished) finished();
    });
    return Job<R>(st);
}

/// The newest job of one kind: starting another cancels the one before, and only the newest result is taken.
template <class R>
class JobSlot {
public:
    void start(JobPool& pool, std::function<R(const RunControl&)> fn, std::function<void()> finished = {}) {
        job_.cancel();
        job_ = submit<R>(pool, std::move(fn), std::move(finished));
    }
    bool busy() const { return job_.valid() && !job_.done(); }
    /// The newest job once it is done, exactly once; nothing while it runs or after it was taken.
    std::optional<Job<R>> take() {
        if (!job_.done()) return std::nullopt;
        Job<R> j = job_;
        job_ = {};
        return j;
    }
    void wait() const { job_.wait(); }
    void cancel() const { job_.cancel(); }

private:
    Job<R> job_;
};

}  // namespace ohm
