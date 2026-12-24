// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
#include "check.hpp"
#include "cksim/step.hpp"
#include "wave1d.hpp"

#include <algorithm>
#include <complex>
#include <type_traits>

using namespace cksim;

TEST("clock: both time rules and restore") {
    StepClock a(0.1), b(0.1, TimeRule::sum), c(0.1, TimeRule::product, 5.0);
    double sum = 0;
    for (int i = 0; i < 10; ++i) { a.advance(); b.advance(); c.advance(); sum += 0.1; }
    CHECK(a.step() == 10 && a.time() == 10 * 0.1 && b.time() == sum && b.time() != a.time() && c.time() == 5.0 + 10 * 0.1);
    StepClock d(0.1);
    d.restore(10, a.time());
    d.advance();
    a.advance();
    CHECK(d.step() == a.step() && d.time() == a.time());
    CHECK_ERROR(invalid_argument, StepClock(0.0));
    CHECK_ERROR(invalid_argument, StepClock(NAN));
    CHECK_ERROR(invalid_argument, StepClock(1.0, TimeRule::sum, INFINITY));
    CHECK_ERROR(invalid_argument, d.restore(-1, 0));
}

TEST("run_until: observers see the start and every multiple of their cadence, in order") {
    std::string log;
    int state = 0;
    StepClock clock(1.0);
    const std::vector<Observer<int>> obs{{3, [&](const StepClock& c, const int& s) { log += "a" + std::to_string(c.step()) + ":" + std::to_string(s) + " "; }},
                                         {2, [&](const StepClock& c, const int&) { log += "b" + std::to_string(c.step()) + " "; }}};
    const auto step = [](int& s, const StepClock&) { s += 10; };
    CHECK(run_until<int>(clock, 6, state, step, obs) == RunEnd::completed);
    CHECK(log == "a0:0 b0 b2 a3:30 b4 a6:60 b6 ");
    log.clear();
    CHECK(run_until<int>(clock, 8, state, step, obs, {.observe_start = false}) == RunEnd::completed);   // continue without repeating step 6
    CHECK(log == "b8 " && state == 80);
    CHECK(run_until<int>(clock, 5, state, step) == RunEnd::completed && clock.step() == 8);   // never runs backwards
    const std::vector<Observer<int>> wrong{{0, [](const StepClock&, const int&) {}}}, empty{{1, {}}};
    CHECK_ERROR(invalid_argument, run_until<int>(clock, 9, state, step, wrong));
    CHECK_ERROR(invalid_argument, run_until<int>(clock, 9, state, step, empty));
}

TEST("observers cannot write to the state") {
    static_assert(!std::is_constructible_v<decltype(Observer<int>::call), void (*)(const StepClock&, int&)>);
    CHECK(true);
}

TEST("run_until: cancel and failure leave a complete accepted step") {
    CancelFlag flag;
    int state = 0;
    StepClock clock(1.0);
    const auto step = [&](int& s, const StepClock& c) { if (c.step() == 7) throw std::runtime_error("step 7"); if (c.step() == 3) flag.request(); ++s; };
    CHECK(run_until<int>(clock, 100, state, step, {}, {.cancel = &flag}) == RunEnd::cancelled);
    CHECK(clock.step() == 4 && state == 4);
    flag.reset();
    bool thrown = false;
    try { run_until<int>(clock, 100, state, step, {}, {.cancel = &flag}); } catch (const std::runtime_error&) { thrown = true; }
    CHECK(thrown && clock.step() == 7 && state == 7);
}

TEST("wave: second-order convergence to the exact solution") {
    const double e64 = wave1d::error_at_quarter(64), e128 = wave1d::error_at_quarter(128), e256 = wave1d::error_at_quarter(256);
    std::cout << "        errors " << e64 << ' ' << e128 << ' ' << e256 << '\n';
    CHECK(e64 < 0.001);
    for (double order : {std::log2(e64 / e128), std::log2(e128 / e256)}) CHECK(order > 1.8 && order < 2.2);
    // Values of an independent Python version of this test (research work plan, section 3A), given to eight decimals.
    CHECK_NEAR(e64, 0.00084726, 6e-9);
    CHECK_NEAR(e128, 0.00021180, 6e-9);
    CHECK_NEAR(e256, 0.00005295, 6e-9);
}

TEST("wave: a start in the wrong direction is detected") {
    for (index_t n : {64, 128, 256}) CHECK_NEAR(wave1d::error_at_quarter(n, -1), 2.0, 0.01);
}

TEST("kick-drift-kick runs backwards to its start") {
    wave1d::Wave w = wave1d::travelling_wave(64);
    const std::vector<double> before(w.u.storage().begin(), w.u.storage().end());
    for (int i = 0; i < 100; ++i) w.step(0.5 / 64);
    for (double& x : w.v.storage()) x = -x;
    for (int i = 0; i < 100; ++i) w.step(0.5 / 64);
    double worst = 0;
    for (std::size_t i = 0; i < before.size(); ++i) worst = std::max(worst, std::abs(w.u.storage()[i] - before[i]));
    CHECK(worst < 1e-12);
}

TEST("rk4: fourth order on an oscillator with a driven term, identical for one, two and four workers") {
    // y'' = -y + cos(2 t) as a first-order system, many copies to span several chunks.
    constexpr std::size_t n = 3 * static_cast<std::size_t>(Rk4::grain) + 11;
    const auto rhs = [](double t, std::span<const double> y, std::span<double> k) {
        for (std::size_t i = 0; i < n; ++i) { k[i] = y[n + i]; k[n + i] = -y[i] + std::cos(2 * t); }
    };
    const auto solve = [&](int steps, int workers) {
        WorkerPool pool(workers);
        std::vector<double> y(2 * n, 0.0);
        Rk4 rk(2 * n);
        const double dt = 2.0 / steps;
        for (int s = 0; s < steps; ++s) rk.step(y, s * dt, dt, pool, rhs);
        return y;
    };
    // y = (cos t - cos 2t) / 3. At t = 2 the leading error of y alone happens to cancel, so take both components.
    const auto error = [](const std::vector<double>& y) { return std::hypot(y[0] - (std::cos(2.0) - std::cos(4.0)) / 3, y[n] - (2 * std::sin(4.0) - std::sin(2.0)) / 3); };
    const auto coarse = solve(10, 1), fine = solve(20, 1);
    const double order = std::log2(error(coarse) / error(fine));
    CHECK(order > 3.8 && order < 4.2);
    CHECK(fine[0] == fine[n - 1]);
    for (int workers : {2, 4}) CHECK(solve(20, workers) == fine);
    WorkerPool pool(1);
    volatile std::size_t length = 3;   // volatile, or GCC 13 warns about the call that is refused
    std::vector<double> y(length);
    Rk4 rk(length + 1);
    CHECK_ERROR(invalid_argument, rk.step(y, 0, 1, pool, [](double, std::span<const double>, std::span<double>) {}));
}

TEST("complex Runge-Kutta: the same bits as real and imaginary parts in a real vector, for every number of workers") {
    using C = std::complex<double>;
    constexpr std::size_t n = 40001;   // more than one chunk
    const auto start = [](std::size_t m) { return C(std::sin(0.1 * static_cast<double>(m)), std::cos(0.3 * static_cast<double>(m))); };
    std::vector<double> pairs(2 * n);
    for (std::size_t m = 0; m < n; ++m) { pairs[2 * m] = start(m).real(); pairs[2 * m + 1] = start(m).imag(); }
    WorkerPool one(1);
    Rk4 real(2 * n);
    for (int s = 0; s < 5; ++s)   // du/dt = i u(x + 1)
        real.step(pairs, 0, 0.1, one, [](double, std::span<const double> y, std::span<double> out) {
            for (std::size_t m = 0; m < n; ++m) { const std::size_t q = 2 * ((m + 1) % n); out[2 * m] = -y[q + 1]; out[2 * m + 1] = y[q]; }
        });
    for (int workers : {1, 4}) {
        WorkerPool pool(workers);
        std::vector<C> u(n);
        for (std::size_t m = 0; m < n; ++m) u[m] = start(m);
        ComplexRk4 method(n);
        for (int s = 0; s < 5; ++s)
            method.step(u, 0, 0.1, pool, [](double, std::span<const C> y, std::span<C> out) {
                for (std::size_t m = 0; m < n; ++m) { const C v = y[(m + 1) % n]; out[m] = C(-v.imag(), v.real()); }
            });
        CHECK(std::ranges::equal(as_real(std::span(u)), pairs));
        CHECK_ERROR(invalid_argument, method.step(std::span(u).first(n - 1), 0, 0.1, pool, [](double, std::span<const C>, std::span<C>) {}));
    }
}

TEST("Runge-Kutta: norm and phase of a wave change by the documented amounts") {
    using C = std::complex<double>;
    WorkerPool pool(1);
    for (double angle : {0.05, 0.1, 0.2}) {   // frequency times step
        std::vector<C> u{1.0};
        ComplexRk4 method(1);
        constexpr int steps = 1000;
        for (int s = 0; s < steps; ++s) method.step(u, 0, angle, pool, [](double, std::span<const C> y, std::span<C> out) { out[0] = C(-y[0].imag(), y[0].real()); });
        CHECK_NEAR((1 - std::norm(u[0])) / (steps * std::pow(angle, 6) / 72), 1.0, 0.02);
        const double phase = std::arg(u[0] * std::polar(1.0, -steps * angle));
        CHECK_NEAR(-phase / (steps * std::pow(angle, 5) / 120), 1.0, 0.02);
    }
    for (double angle : {2.8, 2.86}) {   // on both sides of the limit 2 sqrt(2) = 2.828
        std::vector<C> u{1.0};
        ComplexRk4 method(1);
        for (int s = 0; s < 1000; ++s) method.step(u, 0, angle, pool, [](double, std::span<const C> y, std::span<C> out) { out[0] = C(-y[0].imag(), y[0].real()); });
        CHECK((std::norm(u[0]) < 1) == (angle < 2 * std::sqrt(2.0)));
    }
}

namespace {
// dy/dt = difference to the neighbours along every axis, with a mixing of two components and a dependence on time.
template <class T, int Rank, class Out>
void coupled(double t, const FieldView<const T, Rank>& y, const Index<Rank>& i, Out&& out) {
    const Index<Rank>& n = y.layout().extents();
    T sum[2]{};
    for (std::size_t a = 0; a < static_cast<std::size_t>(Rank); ++a) {
        auto up = i, down = i;
        up[a] = wrap_index(i[a] + 1, n[a]);
        down[a] = wrap_index(i[a] - 1, n[a]);
        for (int c = 0; c < 2; ++c) sum[c] += y.at(c, up) - y.at(1 - c, down);
    }
    out(0, sum[0] + std::cos(t) * y.at(1, i));
    out(1, sum[1] - std::cos(t) * y.at(0, i));
}
template <class T, int Rank>
void plane_against_whole(const Index<Rank>& n) {
    const Layout<Rank> layout(n, {}, 2);
    const auto size = static_cast<std::size_t>(layout.required_size());
    std::vector<T> start(size);
    for (std::size_t m = 0; m < size; ++m) {
        if constexpr (is_complex<T>) start[m] = {std::sin(0.7 * static_cast<double>(m)), std::cos(0.3 * static_cast<double>(m))};
        else start[m] = std::sin(0.7 * static_cast<double>(m));
    }
    WorkerPool one(1);
    BasicRk4<T> whole(size);
    auto want = start;
    for (int s = 0; s < 3; ++s)
        whole.step(want, 0.1 * s, 0.1, one, [&](double t, std::span<const T> now, std::span<T> k) {
            const FieldView<const T, Rank> y(now, layout);
            const FieldView<T, Rank> slope(k, layout);
            for_each(Box<Rank>{{}, n}, [&](auto... i) { coupled<T, Rank>(t, y, {i...}, [&](int c, T v) { slope(c, i...) = v; }); });
        });
    for (int workers : {1, 2, 4}) {
        WorkerPool pool(workers);
        BasicRk4<T> method(size);
        auto y = start;
        for (int s = 0; s < 3; ++s)
            method.step_by_plane(std::span<T>(y), layout, 0.1 * s, 0.1, pool, [&](double t, const FieldView<const T, Rank>& now, index_t k, const FieldView<T, Rank - 1>& slope) {
                Box<Rank - 1> cells;
                std::copy_n(n.begin(), Rank - 1, cells.hi.begin());
                for_each(cells, [&](auto... i) { coupled<T, Rank>(t, now, {i..., k}, [&](int c, T v) { slope(c, i...) = v; }); });
            });
        CHECK(y == want);
    }
}
}  // namespace

TEST("Runge-Kutta by plane: the same bits as the whole step, for two to four axes, real and complex, one to four workers") {
    plane_against_whole<double, 2>({5, 90});
    plane_against_whole<double, 3>({7, 5, 6});
    plane_against_whole<double, 3>({40, 30, 3});
    plane_against_whole<double, 4>({4, 3, 5, 2});
    plane_against_whole<std::complex<double>, 2>({70, 9});
    plane_against_whole<std::complex<double>, 3>({6, 1, 7});
}

TEST("Runge-Kutta by plane: other layouts are refused, and a failure before the last stage leaves the state alone") {
    WorkerPool pool(2);
    std::vector<double> y(2 * 4 * 4 * 4, 1.0);
    const auto start = y;
    Rk4 method(y.size());
    const auto nothing = [](double, const FieldView<const double, 3>&, index_t, const FieldView<double, 2>&) {};
    const auto step = [&](const Layout<3>& layout, auto&& rhs) { method.step_by_plane(std::span<double>(y), layout, 0, 0.1, pool, rhs); };
    CHECK_ERROR(invalid_argument, step(Layout<3>({4, 4, 4}, {}, 1), nothing));             // too short
    CHECK_ERROR(invalid_argument, step(Layout<3>({2, 2, 6}, {1, 1, 1}, 1), nothing));      // the right length, but with a halo
    CHECK_ERROR(invalid_argument, step(Layout<3>({4, 4, 4}, {}, 1, {1, 8, 32}, 0), nothing));   // padded rows
    CHECK_ERROR(io, step(Layout<3>({4, 4, 4}, {}, 2), [](double t, const FieldView<const double, 3>&, index_t k, const FieldView<double, 2>& slope) {
                    for_each(Box<2>{{}, {4, 4}}, [&](index_t i, index_t j) { slope(0, i, j) = slope(1, i, j) = 1; });
                    if (t > 0 && k == 2) throw Error(Errc::io, "test");
                }));
    CHECK(y == start);
}

int main() { return test::run(); }
