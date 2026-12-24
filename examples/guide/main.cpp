// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
// The code shown in docs/guide. The pages include these regions, and the test `guide` runs them.
#include <cksim/cksim.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdio>
#include <iostream>
#include <numbers>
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

void offsets() {
    const cksim::Grid<3> grid({8, 8, 8}, {1, 1, 1}, {0, 0, 0});
    cksim::Field<double, 3> field(grid);
    const auto wave = [](auto i, auto j, auto k) { return std::cos(std::numbers::pi / 4 * static_cast<double>(i + j + 2 * k)); };
    cksim::for_each(grid.interior(), [&, v = field.view()](auto i, auto j, auto k) { v(i, j, k) = wave(i, j, k); });
    double worst = 0;
    const auto use = [&](const cksim::Cell3& c, double sum) {
        const double q = 1 + std::sqrt(2.0);   // 1 + 2 cos(pi / 4), and 1 + 2 cos(pi / 2) = 1
        worst = std::max(worst, std::abs(sum - (q * q - 1) * wave(c.i, c.j, c.k)));
    };
    // #region offsets
    // steps along x, y and z to the 26 cells that share a face, an edge or a corner
    std::vector<std::array<int, 3>> stencil;
    for (int a = -1; a <= 1; ++a)
        for (int b = -1; b <= 1; ++b)
            for (int c = -1; c <= 1; ++c)
                if (a != 0 || b != 0 || c != 0) stencil.push_back({a, b, c});

    const auto u = std::as_const(field).view();
    const auto rule = cksim::Boundary::periodic;
    for (cksim::index_t k = 0; k < grid.extent(2); ++k)
        cksim::for_each_in_plane(rule, grid.extents(), k, [&](const auto& cell) {
            double sum = 0;
            for (const auto& s : stencil)
                sum += u(cell.x(s[0]), cell.y(s[1]), cell.z(s[2]));
            use(cell, sum);
        });
    // #endregion offsets
    check(stencil.size() == 26 && worst < 1e-13, "26 neighbours by offset");
}

void complex_values() {
    using cksim::as_real;
    // #region complex
    using Complex = std::complex<double>;
    const cksim::index_t n = 256;
    const cksim::Grid<1> ring({n}, {1.0}, {0.0});
    cksim::Field<Complex, 1> psi(ring);
    const double k = 2 * std::numbers::pi * 20 / static_cast<double>(n);
    for (cksim::index_t x = 0; x < n; ++x)
        psi.view()(x) = std::polar(1.0, k * static_cast<double>(x));

    // i dpsi/dt = -(psi(x + 1) + psi(x - 1)) / 2
    const auto slope = [&](double, std::span<const Complex> now,
                           std::span<Complex> rate) {
        const cksim::FieldView<const Complex, 1> u(now, psi.layout());
        const cksim::FieldView<Complex, 1> du(rate, psi.layout());
        cksim::for_each_with_neighbours(
            cksim::Boundary::periodic, n, [&](auto x, auto left, auto right) {
                const Complex sum = u(left) + u(right);
                du(x) = {-sum.imag() / 2, sum.real() / 2};   // i sum / 2
            });
    };
    cksim::ComplexRk4 method(psi.storage().size());
    cksim::WorkerPool pool(1);
    cksim::StepClock clock(0.05);
    cksim::run_until(clock, 400, psi, [&](auto& f, const cksim::StepClock& c) {
        method.step(f.storage(), c.time(), c.dt(), pool, slope);
    });
    // #endregion complex
    double worst = 0;
    for (cksim::index_t x = 0; x < n; ++x) worst = std::max(worst, std::abs(psi.view()(x) - std::polar(1.0, k * static_cast<double>(x) + std::cos(k) * clock.time())));
    check(worst < 1e-5, "complex wave on a ring");

    const char* const file = "guide-complex.ckpt";
    const auto id = cksim::Identity().set("model", "ring");
    // #region complex-restart
    cksim::save_checkpoint(file, id, clock, [&](cksim::CheckpointWriter& out) {
        out.put("psi", psi.storage());
    });
    cksim::Field<Complex, 1> resumed(ring);
    cksim::Checkpoint::open(file, id).get("psi", resumed.storage());
    // #endregion complex-restart
    check(std::ranges::equal(psi.storage(), resumed.storage()), "complex field from a restart file");
    std::remove(file);

    double norm = 0;
    // #region as-real
    for (const double part : as_real(psi.storage())) norm += part * part;
    // #endregion as-real
    check(std::abs(norm / static_cast<double>(n) - 1) < 1e-6, "complex field as real numbers");
}

void norm_of_a_wave() {
    // #region norm
    const double frequency = 1.0;    // the largest one that matters in the model
    const double duration = 1000;    // time to simulate
    const double loss = 1e-6;        // accepted relative loss of the squared norm
    const double dt =
        std::pow(72 * loss / (duration * std::pow(frequency, 6)), 1.0 / 5);
    // dt is 0.037
    // #endregion norm
    std::vector<std::complex<double>> psi{1.0};
    cksim::ComplexRk4 method(1);
    cksim::WorkerPool pool(1);
    const auto steps = static_cast<int>(std::ceil(duration / dt));
    for (int s = 0; s < steps; ++s)
        method.step(psi, 0, duration / steps, pool, [&](double, std::span<const std::complex<double>> now, std::span<std::complex<double>> rate) {
            rate[0] = {frequency * now[0].imag(), -frequency * now[0].real()};
        });
    const double lost = 1 - std::norm(psi[0]);
    check(std::abs(dt - 0.037) < 5e-4 && std::abs(lost / loss - 1) < 0.01, "step chosen for a given loss of norm");
}

void random_field() {
    cksim::WorkerPool pool(4), one(1);
    const cksim::Grid<3> grid({32, 32, 32}, {1, 1, 1}, {0, 0, 0});
    const auto fill = [&](cksim::WorkerPool& workers) {
        cksim::Field<double, 3> noise(grid);
        const auto v = noise.view();
        // #region random
        const cksim::SiteRandom random(47108);   // the seed
        const auto n = grid.extents();
        cksim::parallel_for(workers, n[2], 1, [&](cksim::Range planes, int) {
            for (auto k = planes.begin; k < planes.end; ++k)
                for (cksim::index_t j = 0; j < n[1]; ++j)
                    for (cksim::index_t i = 0; i < n[0]; ++i) {
                        auto r = random.at(grid.number({i, j, k}));
                        v(i, j, k) = 0.1 * r.normal();
                    }
        });
        // #endregion random
        return noise;
    };
    const auto a = fill(pool), b = fill(one);
    double sum = 0;
    for (const double x : a.storage()) sum += x * x;
    check(std::ranges::equal(a.storage(), b.storage()) && std::abs(sum / 32768 - 0.01) < 5e-4, "random field, same with one and four workers");

    cksim::Field<double, 3> rows(grid);
    {
        const auto v = rows.view();
        const auto n = grid.extents();
        const auto length = static_cast<std::size_t>(n[0]);
        // #region fill-random
        const cksim::SiteRandom random(47108);
        cksim::parallel_for(pool, n[2], 1, [&](cksim::Range planes, int) {
            for (auto k = planes.begin; k < planes.end; ++k)
                for (cksim::index_t j = 0; j < n[1]; ++j) {
                    const std::span<double> row(v.row(0, j, k), length);
                    random.fill_normal(grid.number({0, j, k}), 0, row);
                    for (double& x : row) x *= 0.1;
                }
        });
        // #endregion fill-random
    }
    check(std::ranges::equal(a.storage(), rows.storage()), "random field, whole rows at once");

    const cksim::StepClock clock(0.1);
    const cksim::index_t site = 5;
    // #region stream
    const cksim::SiteRandom random(47108);
    // stream 0 is the noise above, so the kicks of step n use stream n + 1
    auto r = random.at(site, clock.step() + 1);
    const double kick = r.normal();
    const bool accepted = r.uniform() < 0.5;
    // #endregion stream
    auto again = random.at(site, 1);
    check(kick == again.normal() && accepted == (again.uniform() < 0.5) && kick != random.at(site).normal(), "one stream per step");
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

void runge_kutta_by_plane() {
    cksim::WorkerPool pool(2);
    const cksim::index_t n = 32;
    const double k = 2 * std::numbers::pi / static_cast<double>(n);
    // #region by-plane
    // a wave in three dimensions: component 0 is u, component 1 is du/dt
    const cksim::Grid<3> grid({n, n, n}, {1.0, 1.0, 1.0}, {0.0, 0.0, 0.0});
    const cksim::Layout<3> layout(grid, 2);
    std::vector<double> y(static_cast<std::size_t>(layout.required_size()));
    const cksim::FieldView<double, 3> wave(y, layout);
    cksim::for_each(grid.interior(), [&](auto i, auto j, auto l) {
        wave(0, i, j, l) = std::cos(k * static_cast<double>(i + j + l));
    });

    // fills the slopes of one plane. slope(c, i, j) belongs to cell (i, j, plane)
    const auto rhs = [&](double, const auto& u, cksim::index_t plane, const auto& slope) {
        cksim::for_each_in_plane(
            cksim::Boundary::periodic, grid.extents(), plane, [&](const cksim::Cell3& c) {
                const auto [i, j, l, im, jm, lm, ip, jp, lp] = c;
                slope(0, i, j) = u(1, i, j, l);
                slope(1, i, j) = u(0, im, j, l) + u(0, ip, j, l) + u(0, i, jm, l) +
                                 u(0, i, jp, l) + u(0, i, j, lm) + u(0, i, j, lp) -
                                 6 * u(0, i, j, l);
            });
    };
    cksim::Rk4 method(y.size());
    cksim::StepClock clock(0.1);
    cksim::run_until(clock, 100, y, [&](auto& state, const cksim::StepClock& c) {
        method.step_by_plane(std::span(state), layout, c.time(), c.dt(), pool, rhs);
    });
    // #endregion by-plane
    const double frequency = std::sqrt(6 - 6 * std::cos(k));
    check(std::abs(wave(0, 0, 0, 0) - std::cos(frequency * clock.time())) < 1e-6, "Runge-Kutta by plane");
}

void vectors() {
    // #region vectors
    cksim::WorkerPool pool(4);
    std::vector<std::complex<double>> a(100000), b(a.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        a[i] = {1.0, 0.0};
        b[i] = std::polar(1.0, 1e-5 * static_cast<double>(i));
    }
    // a gets length 1, then b loses its part along a
    cksim::scale(pool, 1 / std::sqrt(cksim::inner(pool, a, a).real()), a);
    cksim::add_scaled(pool, -cksim::inner(pool, a, b), a, b);
    // #endregion vectors
    check(std::abs(cksim::inner(pool, a, b)) < 1e-10 && cksim::inner(pool, b, b).real() > 1000, "vectors at right angles");
}

void random_points() {
    // #region points
    cksim::WorkerPool pool(4);
    const cksim::SiteRandom random(47108);
    // 40 x 40 cells, one mark for every point
    cksim::RandomPoints<2> stars({{0, 0}, {40, 40}}, 1);
    // on average 1.5 points per cell
    stars.draw(pool, random, 1.5);

    const auto x = stars.x(0), y = stars.x(1), mass = stars.mark(0);
    // #endregion points
    check(stars.size() > 2100 && stars.size() < 2700, "points: 2400 expected");

    // #region near-points
    // mass within distance 1 of point p
    const auto mass_near = [&](std::size_t p) {
        const auto i = static_cast<cksim::index_t>(std::floor(x[p]));
        const auto j = static_cast<cksim::index_t>(std::floor(y[p]));
        double sum = 0;
        for (int dj = -1; dj <= 1; ++dj)
            for (int di = -1; di <= 1; ++di) {
                const cksim::Index<2> at{cksim::wrap_index(i + di, 40),
                                         cksim::wrap_index(j + dj, 40)};
                const cksim::Range points = stars.in_cell(stars.cell(at));
                for (auto n = points.begin; n < points.end; ++n) {
                    const auto q = static_cast<std::size_t>(n);
                    const double u = std::remainder(x[q] - x[p], 40.0);
                    const double v = std::remainder(y[q] - y[p], 40.0);
                    if (u * u + v * v < 1) sum += mass[q];
                }
            }
        return sum;
    };
    // #endregion near-points
    double near = 0, all = 0;
    for (std::size_t p = 0; p < x.size(); ++p) {
        near += mass_near(p);
        for (std::size_t q = 0; q < x.size(); ++q) all += std::hypot(std::remainder(x[q] - x[p], 40.0), std::remainder(y[q] - y[p], 40.0)) < 1 ? mass[q] : 0;
    }
    check(std::abs(near - all) < 1e-9 * all, "points: the search by cells finds the same as a comparison of all pairs");

    // #region keep-points
    // only the cells that touch a disc of radius 8
    cksim::RandomPoints<2> disc({{-8, -8}, {8, 8}});
    disc.draw(pool, random, 1.5, 0, [](const cksim::Index<2>& i) {
        const auto a = std::max(i[0], -i[0] - 1), b = std::max(i[1], -i[1] - 1);
        return a * a + b * b < 64;
    });
    // #endregion keep-points
    check(disc.in_cell(disc.cell({-8, -8})).size() == 0 && disc.in_cell(disc.cell({5, 3})).size() == stars.in_cell(stars.cell({5, 3})).size(), "points: the same in another box, none outside the disc");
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
    // #region position
    std::vector<double> slice(8);   // sums over the planes along the last axis
    for (int s = 0; s < sites.count(); ++s) {
        const auto x = sites.position(s);
        slice[static_cast<std::size_t>(x[3])] += phi[static_cast<std::size_t>(s)];
    }
    // #endregion position
    check(std::abs(slice[3] - 108 * (0.1 + odd)) < 1e-12 && sites.site({5, 4, 3, 2}) == 5 + 6 * (4 + 6 * (3 + 6 * 2)), "sums over time slices");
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
    offsets();
    complex_values();
    norm_of_a_wave();
    random_field();
    cksim::WorkerPool one(1), four(4);
    const double sum = sum_of_squares(four, 100001);
    check(sum == sum_of_squares(one, 100001) && std::abs(sum / 100001 - (0.5 - std::sin(2.0) / 4)) < 1e-4, "same sum with one and four workers");
    runge_kutta();
    runge_kutta_by_plane();
    vectors();
    random_points();
    cancel();
    staggered();
    lattice();
    restart();
    return failures ? 1 : 0;
}
