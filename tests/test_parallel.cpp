// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
#include "check.hpp"
#include "cksim/parallel.hpp"

#include <chrono>
#include <cstring>
#include <mutex>
#include <set>
#include <stdexcept>
#include <thread>

using namespace cksim;

TEST("chunks cover every item once, for sizes that do not divide") {
    for (index_t n : {0, 1, 2, 7, 64, 101}) for (index_t grain : {1, 3, 7, 64, 1000}) {
        index_t next = 0;
        const index_t m = chunk_count(n, grain);
        for (index_t c = 0; c < m; ++c) {
            const Range r = chunk_range(n, grain, c);
            CHECK(r.begin == next && r.size() >= 1 && r.size() <= grain);
            next = r.end;
        }
        CHECK(next == n);
    }
    CHECK_ERROR(invalid_argument, chunk_count(5, 0));
    CHECK_ERROR(invalid_argument, chunk_count(-1, 1));
    const index_t top = std::numeric_limits<index_t>::max();
    CHECK(chunk_range(top, top - 1, 1).end == top);   // no overflow at the last chunk
}

TEST("every chunk runs once with one, two and four workers, also with fewer chunks than workers") {
    for (int workers : {1, 2, 4}) {
        WorkerPool pool(workers);
        CHECK(pool.workers() == workers);
        for (index_t chunks : {0, 1, 2, 3, 5, 257}) {
            std::vector<std::atomic<int>> hits(static_cast<std::size_t>(chunks));
            std::atomic<bool> known{true};
            pool.run(chunks, [&](index_t c, int w) {
                hits[static_cast<std::size_t>(c)]++;
                if (w < 0 || w >= workers) known = false;
            });
            bool once = known;
            for (auto& h : hits) once = once && h == 1;
            CHECK(once);
        }
        CHECK_ERROR(invalid_argument, pool.run(-1, [](index_t, int) {}));
    }
    CHECK_ERROR(invalid_argument, WorkerPool(0));
    CHECK_ERROR(invalid_argument, WorkerPool(WorkerPool::max_workers + 1));
}

TEST("a reduction gives identical bits for one, two and four workers") {
    // Terms of very different size, so that another order of summation changes the last bits.
    const index_t n = 100003;
    const auto term = [](index_t i) { return std::sin(static_cast<double>(i)) * std::pow(10.0, static_cast<double>(i % 17) - 8.0); };
    for (index_t grain : {1, 7, 1000, 200000}) {
        double first = 0;
        for (int workers : {1, 2, 4}) for (int repeat = 0; repeat < 5; ++repeat) {
            WorkerPool pool(workers);
            ReduceScratch<double> scratch(n, grain);
            const double s = parallel_reduce(pool, scratch, n, grain, 0.0, [&](Range r, int) { double q = 0; for (index_t i = r.begin; i < r.end; ++i) q += term(i); return q; }, [](double a, double b) { return a + b; });
            if (workers == 1 && repeat == 0) first = s;
            CHECK(std::memcmp(&s, &first, sizeof s) == 0);
        }
    }
    WorkerPool pool(2);
    ReduceScratch<int> scratch;
    CHECK(parallel_reduce(pool, scratch, 0, 4, 42, [](Range, int) { return 1; }, [](int a, int b) { return a + b; }) == 42);
}

TEST("the lowest failing chunk is reported for every number of workers, and the pool survives") {
    for (int workers : {1, 2, 4}) {
        WorkerPool pool(workers);
        for (int repeat = 0; repeat < 200; ++repeat) {
            std::string got;
            try {
                pool.run(64, [&](index_t c, int) {
                    if (c == 13) std::this_thread::yield();   // give higher failing chunks a chance to be first
                    if (c == 13 || c == 14 || c == 15 || c == 40) throw std::runtime_error("chunk " + std::to_string(c));
                });
            } catch (const std::runtime_error& e) { got = e.what(); }
            if (got != "chunk 13") CHECK(got == "chunk 13");
        }
        std::atomic<int> sum{0};
        pool.run(10, [&](index_t c, int) { sum += static_cast<int>(c); });
        CHECK(sum == 45);
    }
}

TEST("cancel stops between chunks and is reported") {
    for (int workers : {1, 2, 4}) {
        WorkerPool pool(workers);
        CancelFlag flag;
        std::atomic<int> ran{0};
        CHECK_ERROR(cancelled, pool.run(100000, [&](index_t c, int) { ++ran; if (c == 5) flag.request(); }, &flag));
        CHECK(ran >= 1 && ran < 100000);
        flag.reset();
        ran = 0;
        pool.run(50, [&](index_t, int) { ++ran; }, &flag);
        CHECK(ran == 50);
        pool.run(1, [&](index_t, int) { flag.request(); }, &flag);   // everything was done, so this is not a cancellation
        CHECK_ERROR(cancelled, pool.run(1, [&](index_t, int) {}, &flag));
    }
}

TEST("nested parallel regions are refused, a pool of one inside a chunk is allowed") {
    WorkerPool outer(2), other(2), serial(1);
    CHECK_ERROR(nested_parallel, outer.run(4, [&](index_t, int) { other.run(2, [](index_t, int) {}); }));
    CHECK_ERROR(nested_parallel, outer.run(4, [&](index_t, int) { outer.run(2, [](index_t, int) {}); }));
    std::atomic<int> n{0};
    outer.run(4, [&](index_t, int) { serial.run(3, [&](index_t, int) { ++n; }); });
    CHECK(n == 12);
    serial.run(1, [&](index_t, int) { outer.run(5, [&](index_t, int) { ++n; }); });   // still a single parallel level
    CHECK(n == 17);
}

TEST("a single chunk runs on the calling thread, under the same rules") {
    WorkerPool pool(4);
    const auto here = std::this_thread::get_id();
    for (int q = 0; q < 100; ++q) pool.run(1, [&](index_t c, int w) { CHECK(c == 0 && w == 0 && std::this_thread::get_id() == here); });
    CHECK_ERROR(nested_parallel, pool.run(1, [&](index_t, int) { pool.run(1, [](index_t, int) {}); }));
    CHECK_ERROR(io, pool.run(1, [](index_t, int) { throw Error(Errc::io, "test"); }));
    std::atomic<int> n{0};
    pool.run(9, [&](index_t, int) { ++n; });
    CHECK(n == 9);
}

TEST("two threads may share a pool, one after the other") {
    WorkerPool pool(3);
    std::atomic<int> n{0};
    std::thread a([&] { for (int i = 0; i < 200; ++i) pool.run(7, [&](index_t, int) { ++n; }); });
    for (int i = 0; i < 200; ++i) pool.run(7, [&](index_t, int) { ++n; });
    a.join();
    CHECK(n == 2 * 200 * 7);
}

int main() { return test::run(); }
