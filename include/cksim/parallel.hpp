// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
// Chunked loops on a bounded set of workers. Which cells form a chunk depends only on the problem size and the
// chosen grain, never on the number of workers. Results therefore do not depend on it either, as long as a
// chunk writes only to its own cells and reductions combine chunks in index order, as parallel_reduce does.
#pragma once
#include <atomic>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

#include "cksim/grid.hpp"

namespace cksim {

// Set from any thread to stop work at the next safe point.
class CancelFlag {
public:
    void request() noexcept { flag_.store(true, std::memory_order_relaxed); }
    void reset() noexcept { flag_.store(false, std::memory_order_relaxed); }
    bool requested() const noexcept { return flag_.load(std::memory_order_relaxed); }

private:
    std::atomic<bool> flag_{false};
};

struct Range {
    index_t begin = 0, end = 0;
    index_t size() const noexcept { return end - begin; }
    friend bool operator==(const Range&, const Range&) = default;
};

// Chunks of `grain` items. The last one may be shorter.
inline index_t chunk_count(index_t items, index_t grain) {
    if (items < 0 || grain < 1) throw Error(Errc::invalid_argument, "chunk_count: items must not be negative and grain must be positive");
    return items / grain + (items % grain != 0);
}
inline Range chunk_range(index_t items, index_t grain, index_t chunk) noexcept {
    const index_t b = chunk * grain;
    return {b, items - b < grain ? items : b + grain};
}

class WorkerPool {
public:
    static constexpr int max_workers = 256;

    // The calling thread works too. A pool of one starts no thread.
    explicit WorkerPool(int workers = 1);
    ~WorkerPool();
    WorkerPool(const WorkerPool&) = delete;
    WorkerPool& operator=(const WorkerPool&) = delete;

    int workers() const noexcept { return workers_; }

    // Calls f(chunk, worker) once for every chunk in [0, chunks) and returns when all have finished.
    //  * An exception stops the distribution of further chunks. The one from the lowest failing chunk is
    //    rethrown, for every number of workers. Other chunks may or may not have run.
    //  * A cancel request is seen between chunks and ends in Error{cancelled} unless everything was already done.
    //  * A pool with several workers must not be entered from inside a chunk: Error{nested_parallel}. Pass a
    //    pool of one to code that runs inside a chunk.
    // After a failure the pool stays usable.
    template <class F>
    void run(index_t chunks, F&& f, const CancelFlag* cancel = nullptr) {
        using Fn = std::remove_reference_t<F>;
        run_erased(chunks, [](void* p, index_t chunk, int worker) { (*static_cast<Fn*>(p))(chunk, worker); },
                   const_cast<void*>(static_cast<const void*>(std::addressof(f))), cancel);
    }

private:
    using Call = void (*)(void*, index_t, int);
    void run_erased(index_t chunks, Call call, void* object, const CancelFlag* cancel);

    struct State;
    int workers_ = 1;
    std::unique_ptr<State> state_;
};

// f(range, worker) for each chunk of `grain` items.
template <class F>
void parallel_for(WorkerPool& pool, index_t items, index_t grain, F&& f, const CancelFlag* cancel = nullptr) {
    pool.run(chunk_count(items, grain), [&](index_t c, int w) { f(chunk_range(items, grain, c), w); }, cancel);
}

// Partial results of a reduction. Reuse one object inside a time loop to avoid allocating there.
template <class T>
class ReduceScratch {
public:
    ReduceScratch() = default;
    ReduceScratch(index_t items, index_t grain) { prepare(chunk_count(items, grain)); }
    std::vector<T>& prepare(index_t chunks) {
        if (static_cast<index_t>(partial_.size()) < chunks) partial_.resize(static_cast<std::size_t>(chunks));
        return partial_;
    }

private:
    std::vector<T> partial_;
};

// combine(...combine(combine(init, map(chunk 0)), map(chunk 1))...). The order is fixed, so a floating-point sum is
// the same for every number of workers. It does depend on the grain.
template <class T, class Map, class Combine>
T parallel_reduce(WorkerPool& pool, ReduceScratch<T>& scratch, index_t items, index_t grain, T init, Map&& map, Combine&& combine, const CancelFlag* cancel = nullptr) {
    const index_t n = chunk_count(items, grain);
    auto& partial = scratch.prepare(n);
    pool.run(n, [&](index_t c, int w) { partial[static_cast<std::size_t>(c)] = map(chunk_range(items, grain, c), w); }, cancel);
    for (index_t c = 0; c < n; ++c) init = combine(std::move(init), partial[static_cast<std::size_t>(c)]);
    return init;
}

}  // namespace cksim
