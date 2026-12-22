// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
// The code shown in docs/guide. The pages include these regions, and the test `guide` runs them.
#include <cksim/cksim.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <span>
#include <vector>

#include "wave1d.hpp"

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    std::cout << (ok ? "ok      " : "FAILED  ") << what << '\n';
    failures += !ok;
}

void grid_and_field() {
    // #region field
    // extents, spacing, origin
    const cksim::Grid<3> grid({32, 32, 48}, {0.1, 0.1, 0.1}, {-1.6, -1.6, -2.4});
    // three components on the cell edges
    cksim::Field<double, 3> e(grid, cksim::edge_placement);
    const auto v = e.view();
    for (int c = 0; c < 3; ++c)
        cksim::for_each(grid.interior(), [&](auto i, auto j, auto k) {
            // includes the half-cell shift of component c
            const auto x = e.position(c, {i, j, k});
            v(c, i, j, k) = std::exp(-(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]));
        });
    // #endregion field
    check(std::abs(e.position(0, {16, 16, 24})[0] - 0.05) < 1e-12 && std::abs(v(0, 16, 16, 24) - std::exp(-0.0025)) < 1e-12, "field on the edges");
}

void existing_storage() {
    // #region view
    std::vector<double> storage(3 * 16 * 16 * 16);   // allocated somewhere else
    const cksim::Layout<3> layout({16, 16, 16}, {}, 3);   // no halo, three components
    const cksim::FieldView<double, 3> f(std::span<double>(storage), layout);
    f(1, 4, 5, 6) = 2.0;   // component 1 at (4, 5, 6)
    // contiguous along the first axis
    const double* const row = f.row(1, 5, 6);
    // #endregion view
    check(row[4] == 2.0 && storage[4 + 16 * (5 + 16 * (6 + 16 * 1))] == 2.0, "view of existing storage");
}

void halo() {
    // #region halo
    // the last argument adds one halo cell on every side
    const cksim::Grid<2> grid({8, 8}, {1.0, 1.0}, {0.0, 0.0}, {1, 1});
    cksim::Field<double, 2> u(grid);
    const auto v = u.view();
    cksim::for_each(grid.interior(), [&](auto i, auto j) {
        v(i, j) = static_cast<double>(i + 10 * j);
    });
    using cksim::Boundary;
    cksim::fill_halo<double, 2>(v, {Boundary::periodic, Boundary::clamp});
    // v(-1, 3) is now v(7, 3), and v(4, -1) is v(4, 0)
    // #endregion halo
    check(v(-1, 3) == v(7, 3) && v(4, -1) == v(4, 0) && v(8, 8) == v(0, 7), "halo");
}

double sum_of_squares(cksim::WorkerPool& pool, cksim::index_t n) {
    // #region parallel
    const cksim::Grid<1> grid({n}, {1.0 / static_cast<double>(n)}, {0.0});
    cksim::Field<double, 1> field(grid);
    const auto u = field.view();
    cksim::parallel_for(pool, n, 1024, [&](cksim::Range r, int /* worker */) {
        for (auto i = r.begin; i < r.end; ++i)
            u(i) = std::sin(grid.coordinate(0, i));
    });

    // keep this outside a time loop to avoid allocating there
    cksim::ReduceScratch<double> scratch;
    const double sum = cksim::parallel_reduce(
        pool, scratch, n, 1024, 0.0,
        [&](cksim::Range r, int) {
            double s = 0;
            for (auto i = r.begin; i < r.end; ++i) s += u(i) * u(i);
            return s;
        },
        [](double a, double b) { return a + b; });
    // #endregion parallel
    return sum;
}

void runge_kutta() {
    // #region rk4
    std::vector<double> y{1.0, 0.0};   // position and velocity of an oscillator
    cksim::Rk4 method(y.size());
    cksim::WorkerPool pool(1);
    cksim::StepClock clock(0.01);
    const auto slope = [](double /* time */, std::span<const double> now,
                          std::span<double> rate) {
        rate[0] = now[1];
        rate[1] = -now[0];
    };
    cksim::run_until(clock, 100, y, [&](auto& state, const cksim::StepClock& c) {
        method.step(state, c.time(), c.dt(), pool, slope);
    });
    // #endregion rk4
    check(std::abs(y[0] - std::cos(1.0)) < 1e-9 && std::abs(y[1] + std::sin(1.0)) < 1e-9, "Runge-Kutta");
}

void cancel() {
    auto w = wave1d::travelling_wave(64);
    cksim::StepClock clock(0.5 / 64);
    // #region cancel
    // may be set from another thread or a signal handler
    cksim::CancelFlag stop;
    const auto advance = [&](wave1d::Wave& s, const cksim::StepClock& c) {
        s.step(c.dt());
        if (c.step() == 9) stop.request();
    };
    const auto end =
        cksim::run_until(clock, 1000, w, advance, {}, {.cancel = &stop});
    // end is RunEnd::cancelled, and w is the complete state after 10 steps
    // #endregion cancel
    check(end == cksim::RunEnd::cancelled && clock.step() == 10, "cancelled between two steps");
}

void staggered() {
    cksim::WorkerPool pool(2);
    // #region stagger
    const double h = 1.0 / 24;
    const auto rule = cksim::Boundary::periodic;
    const cksim::Grid<3> grid({24, 24, 24}, {h, h, h}, {0.0, 0.0, 0.0});
    cksim::Field<double, 3> a(grid, cksim::edge_placement);
    cksim::Field<double, 3> b(grid, cksim::face_placement);
    for (int c = 0; c < 3; ++c)
        cksim::for_each(grid.interior(), [&, w = a.view()](auto i, auto j, auto k) {
            const auto x = a.position(c, {i, j, k});
            const double phase = x[0] + 2 * x[1] - x[2] + 0.1 * c;
            w(c, i, j, k) = std::sin(2 * std::numbers::pi * phase);
        });
    // edge field to face field
    cksim::curl_primal(pool, rule, h, a.view(), b.view());

    double worst = 0;
    const auto v = b.view();
    for (cksim::index_t k = 0; k < grid.extent(2); ++k)
        cksim::for_each_in_plane(rule, grid.extents(), k, [&](const auto& cell) {
            const double d = cksim::divergence_primal_at(v, cell, 1 / h);
            worst = std::max(worst, std::abs(d));
        });
    // worst is about 1e-12: the divergence of a curl vanishes up to rounding
    // #endregion stagger
    check(worst < 1e-11 && std::abs(b.view()(0, 3, 4, 5)) > 0.1, "divergence of a curl");
}

void lattice() {
    const auto relax = [](double sum) { return 0.1 + sum / 10; };
    // #region sites
    const cksim::PeriodicSites<4> sites({6, 6, 6, 8});
    std::vector<double> phi(static_cast<std::size_t>(sites.count()));
    // all even sites, then all odd ones
    for (const auto s : sites.two_colour_order()) {
        double sum = 0;
        for (const auto q : sites.neighbours(s))
            sum += phi[static_cast<std::size_t>(q)];
        phi[static_cast<std::size_t>(s)] = relax(sum);
    }
    // #endregion sites
    const double odd = phi[static_cast<std::size_t>(sites.site({1, 0, 0, 0}))];
    check(sites.count() == 1728 && phi[0] == 0.1 && std::abs(odd - 0.18) < 1e-15, "two-colour update");
}

void restart() {
    const char* const file = "guide.ckpt";
    const char* const build_key = "digest of all sources, the compiler and its flags";
    const auto advance = [](wave1d::Wave& s, const cksim::StepClock& c) { s.step(c.dt()); };
    auto whole = wave1d::travelling_wave(64);
    cksim::StepClock whole_clock(0.5 / 64);
    cksim::run_until(whole_clock, 64, whole, advance);

    auto w = wave1d::travelling_wave(64);
    cksim::StepClock clock(0.5 / 64);
    cksim::run_until(clock, 20, w, advance);
    // #region save
    const auto id = cksim::Identity()
                        .set("model", "1D wave")
                        .set("cells", 64)
                        .set("dt", clock.dt())
                        .set("build", build_key);
    cksim::save_checkpoint(file, id, clock, [&](cksim::CheckpointWriter& out) {
        out.put("u", w.u.storage());
        out.put("v", w.v.storage());
        out.put("a", w.a.storage());
    });
    // #endregion save

    // #region load
    wave1d::Wave resumed(64, 1.0, 1.0);
    cksim::StepClock resumed_clock(0.5 / 64);
    // length, checksum and identity are tested here
    const auto record = cksim::Checkpoint::open(file, id);
    record.get("u", resumed.u.storage());
    record.get("v", resumed.v.storage());
    record.get("a", resumed.a.storage());
    record.restore(resumed_clock);
    cksim::run_until(resumed_clock, 64, resumed, advance, {},
                     {.observe_start = false});
    // #endregion load
    check(std::ranges::equal(resumed.u.storage(), whole.u.storage()) && resumed_clock.time() == whole_clock.time(), "restart equals the whole run");

    bool refused = false;
    // #region refuse
    const auto other = cksim::Identity()
                           .set("model", "1D wave")
                           .set("cells", 128)   // the file says 64
                           .set("dt", clock.dt())
                           .set("build", build_key);
    try {
        cksim::Checkpoint::open(file, other);
    } catch (const cksim::Error& e) {
        // e.what() names the key: cells
        refused = e.code() == cksim::Errc::identity_mismatch;
    }
    // #endregion refuse
    check(refused, "restart with another grid refused");

    // #region chain
    const std::int64_t updates = 1200;   // completed updates of this chain
    std::vector<std::uint64_t> generator{1, 2, 3, 4};
    std::vector<double> unfinished_block{0.7167, 0.7171};
    const auto chain = cksim::Identity().set("chain", 3).set("seed", 47108);
    cksim::save_checkpoint(file, chain, updates, [&](cksim::CheckpointWriter& out) {
        out.put("generator", generator);
        out.put("block", unfinished_block);
    });
    // #endregion chain
    check(cksim::Checkpoint::inspect(file).step() == updates, "chain counts updates");
    std::remove(file);
}
}  // namespace

int main() {
    grid_and_field();
    existing_storage();
    halo();
    cksim::WorkerPool one(1), four(4);
    const double sum = sum_of_squares(four, 100001);
    check(sum == sum_of_squares(one, 100001) && std::abs(sum / 100001 - (0.5 - std::sin(2.0) / 4)) < 1e-4, "same sum with one and four workers");
    runge_kutta();
    cancel();
    staggered();
    lattice();
    restart();
    return failures ? 1 : 0;
}
