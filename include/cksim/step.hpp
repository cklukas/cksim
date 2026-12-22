// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
// Fixed-step evolution: a clock, a loop with read-only observers, and two field update schedules.
// General ODE integration with error control belongs to CKMath.
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <utility>
#include <vector>

#include "cksim/parallel.hpp"

namespace cksim {

enum class TimeRule {
    product,   // time = start + step * dt
    sum        // time = previous time + dt. Rounds differently. Kept for programs that already count this way
};

// Counts complete accepted steps.
class StepClock {
public:
    explicit StepClock(double dt, TimeRule rule = TimeRule::product, double start = 0) : dt_(dt), start_(start), time_(start), rule_(rule) {
        if (!(std::isfinite(dt) && dt > 0)) throw Error(Errc::invalid_argument, "StepClock: dt must be finite and positive");
        if (!std::isfinite(start)) throw Error(Errc::invalid_argument, "StepClock: start must be finite");
    }
    std::int64_t step() const noexcept { return step_; }
    double time() const noexcept { return time_; }
    double dt() const noexcept { return dt_; }

    void advance() noexcept {
        ++step_;
        time_ = rule_ == TimeRule::product ? start_ + static_cast<double>(step_) * dt_ : time_ + dt_;
    }
    // Continue from a checkpoint.
    void restore(std::int64_t step, double time) {
        if (step < 0 || !std::isfinite(time)) throw Error(Errc::invalid_argument, "StepClock: a restored step must not be negative and its time must be finite");
        step_ = step;
        time_ = time;
    }

private:
    double dt_, start_, time_;
    std::int64_t step_ = 0;
    TimeRule rule_;
};

// Called with the state after complete steps. The state is const: observers read, they do not steer.
template <class State>
struct Observer {
    std::int64_t every = 1;                                      // called when the step count is a multiple of this
    std::function<void(const StepClock&, const State&)> call;
};

enum class RunEnd { completed, cancelled };

struct RunOptions {
    bool observe_start = true;             // false when continuing from a checkpoint written after its observers ran
    const CancelFlag* cancel = nullptr;    // tested between steps, so the state stays a complete accepted step
};

// Calls advance(state, clock) until clock.step() == last_step. Observers see the starting state and every state reached
// afterwards, in the order listed. If advance throws, the clock keeps the last accepted step and the exception leaves.
template <class State, class Advance>
RunEnd run_until(StepClock& clock, std::int64_t last_step, State& state, Advance&& advance, std::span<const Observer<State>> observers = {}, const RunOptions& options = {}) {
    for (const auto& o : observers)
        if (o.every < 1 || !o.call) throw Error(Errc::invalid_argument, "run_until: an observer needs a positive cadence and a callback");
    const auto observe = [&] {
        for (const auto& o : observers)
            if (clock.step() % o.every == 0) o.call(std::as_const(clock), std::as_const(state));
    };
    if (options.observe_start) observe();
    while (clock.step() < last_step) {
        if (options.cancel && options.cancel->requested()) return RunEnd::cancelled;
        advance(state, std::as_const(clock));
        clock.advance();
        observe();
    }
    return RunEnd::completed;
}

// Second-order symplectic step for u'' = force(u). On entry the force must belong to the current u, and it does again on exit.
// kick(h): velocity += h * force. drift(h): position += h * velocity. force(): recompute the force.
template <class Kick, class Drift, class Force>
void kick_drift_kick(double dt, Kick&& kick, Drift&& drift, Force&& force) {
    kick(dt / 2);
    drift(dt);
    force();
    kick(dt / 2);
}

// Classical fourth-order Runge-Kutta step on one flat state vector. All work arrays are allocated once.
class Rk4 {
public:
    static constexpr index_t grain = 1 << 15;   // elements per chunk in the vector updates

    explicit Rk4(std::size_t size) : start_(size), sum_(size), slope_(size) {}
    std::size_t size() const noexcept { return start_.size(); }

    // rhs(t, y, dydt) with y a read-only span and dydt a span to fill completely. It may use the same pool.
    template <class Rhs>
    void step(std::span<double> y, double t, double dt, WorkerPool& pool, Rhs&& rhs) {
        if (y.size() != size()) throw Error(Errc::invalid_argument, "Rk4: the state has the wrong length");
        const std::span<const double> now(y);
        const std::span<double> k(slope_);
        const auto each = [&](auto&& f) {
            parallel_for(pool, static_cast<index_t>(y.size()), grain, [&](Range r, int) {
                for (auto m = static_cast<std::size_t>(r.begin); m < static_cast<std::size_t>(r.end); ++m) f(m);
            });
        };
        double* const u = y.data();
        double* const u0 = start_.data();
        double* const acc = sum_.data();
        const double* const s = slope_.data();
        const double half = 0.5 * dt, sixth = dt / 6.0, third = dt / 3.0;

        rhs(t, now, k);
        each([=](std::size_t m) { u0[m] = u[m]; acc[m] = u[m] + sixth * s[m]; u[m] = u0[m] + half * s[m]; });
        rhs(t + half, now, k);
        each([=](std::size_t m) { acc[m] += third * s[m]; u[m] = u0[m] + half * s[m]; });
        rhs(t + half, now, k);
        each([=](std::size_t m) { acc[m] += third * s[m]; u[m] = u0[m] + dt * s[m]; });
        rhs(t + dt, now, k);
        each([=](std::size_t m) { u[m] = acc[m] + sixth * s[m]; });
    }

private:
    std::vector<double> start_, sum_, slope_;
};

}  // namespace cksim
