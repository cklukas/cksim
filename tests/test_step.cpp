// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
#include "check.hpp"
#include "cksim/step.hpp"
#include "wave1d.hpp"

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
    std::vector<double> y(3);
    Rk4 rk(4);
    CHECK_ERROR(invalid_argument, rk.step(y, 0, 1, pool, rhs));
}

int main() { return test::run(); }
