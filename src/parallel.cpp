// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
#include "cksim/parallel.hpp"

#include <condition_variable>
#include <exception>
#include <mutex>
#include <string>
#include <thread>

namespace cksim {

namespace {
// True while this thread executes a chunk of a pool with several workers.
thread_local bool inside_parallel_region = false;

struct RegionGuard {
    bool before = inside_parallel_region;
    RegionGuard() noexcept { inside_parallel_region = true; }
    ~RegionGuard() { inside_parallel_region = before; }
    RegionGuard(const RegionGuard&) = delete;
    RegionGuard& operator=(const RegionGuard&) = delete;
};
}  // namespace

struct WorkerPool::State {
    // One call of run(). Lives on the stack of the calling thread until every worker has left it.
    struct Job {
        Call call = nullptr;
        void* object = nullptr;
        const CancelFlag* cancel = nullptr;
        index_t chunks = 0;
        std::atomic<index_t> next{0}, done{0};
        std::atomic<bool> stop{false};
        std::mutex failure;
        index_t failed_chunk = -1;
        std::exception_ptr error;

        // Chunks are handed out in increasing order and a chunk that was handed out always runs. When a chunk
        // fails, all lower ones have been handed out already, so the lowest failing chunk is always found.
        void work(int worker) {
            const RegionGuard guard;
            for (;;) {
                if (stop.load(std::memory_order_relaxed) || (cancel && cancel->requested())) return;
                const index_t c = next.fetch_add(1, std::memory_order_relaxed);
                if (c >= chunks) return;
                try {
                    call(object, c, worker);
                    done.fetch_add(1, std::memory_order_relaxed);
                } catch (...) {
                    stop.store(true, std::memory_order_relaxed);
                    const std::lock_guard lock(failure);
                    if (!error || c < failed_chunk) { error = std::current_exception(); failed_chunk = c; }
                }
            }
        }
    };

    std::mutex callers;   // one run() at a time
    std::mutex mutex;
    std::condition_variable wake, idle;
    Job* job = nullptr;
    std::uint64_t generation = 0;
    int active = 0;
    bool quit = false;
    std::vector<std::thread> threads;

    void loop(int worker) {
        std::uint64_t seen = 0;
        std::unique_lock lock(mutex);
        for (;;) {
            wake.wait(lock, [&] { return quit || generation != seen; });
            if (quit) return;
            seen = generation;
            Job* const mine = job;
            lock.unlock();
            mine->work(worker);
            lock.lock();
            if (--active == 0) idle.notify_one();
        }
    }
    void shut_down() {
        {
            const std::lock_guard lock(mutex);
            quit = true;
        }
        wake.notify_all();
        for (auto& t : threads) t.join();
        threads.clear();
    }
};

WorkerPool::WorkerPool(int workers) : workers_(workers) {
    if (workers < 1 || workers > max_workers) throw Error(Errc::invalid_argument, "WorkerPool: between 1 and " + std::to_string(max_workers) + " workers are supported");
    if (workers == 1) return;
    state_ = std::make_unique<State>();
    try {
        for (int w = 1; w < workers; ++w) state_->threads.emplace_back([s = state_.get(), w] { s->loop(w); });
    } catch (...) {   // the system ran out of threads
        state_->shut_down();
        throw;
    }
}

WorkerPool::~WorkerPool() {
    if (state_) state_->shut_down();
}

void WorkerPool::run_erased(index_t chunks, Call call, void* object, const CancelFlag* cancel) {
    if (chunks < 0) throw Error(Errc::invalid_argument, "WorkerPool: the number of chunks must not be negative");
    const auto cancelled = [] { return Error(Errc::cancelled, "WorkerPool: cancelled before all chunks were done"); };
    if (workers_ == 1) {
        for (index_t c = 0; c < chunks; ++c) {
            if (cancel && cancel->requested()) throw cancelled();
            call(object, c, 0);
        }
        return;
    }
    if (inside_parallel_region) throw Error(Errc::nested_parallel, "WorkerPool: a pool with several workers was entered from inside a chunk. Pass a pool of one there");
    if (chunks == 0) return;

    State& s = *state_;
    const std::lock_guard one_caller(s.callers);
    State::Job job;
    job.call = call;
    job.object = object;
    job.cancel = cancel;
    job.chunks = chunks;
    if (chunks == 1) {   // not worth waking the others
        job.work(0);
    } else {
        {
            const std::lock_guard lock(s.mutex);
            s.job = &job;
            s.active = workers_ - 1;
            ++s.generation;
        }
        s.wake.notify_all();
        job.work(0);
        std::unique_lock lock(s.mutex);
        s.idle.wait(lock, [&] { return s.active == 0; });
        s.job = nullptr;
    }
    if (job.error) std::rethrow_exception(job.error);
    if (job.done.load(std::memory_order_relaxed) != chunks) throw cancelled();
}

}  // namespace cksim
