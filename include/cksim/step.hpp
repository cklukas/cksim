// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
// Fixed-step evolution: a clock, a loop with read-only observers, and two field update schedules.
// General ODE integration with error control belongs to CKMath.
#pragma once
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

#include "cksim/complex.hpp"
#include "cksim/field.hpp"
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
// A wave of frequency w loses the fraction (w dt)^6 / 72 of its squared norm per step, see docs/guide/time-stepping.md.
// Use it as Rk4 or ComplexRk4. A complex state gives the same bits as its real and imaginary parts would in Rk4.
template <class T>
class BasicRk4 {
    static_assert(std::is_same_v<T, double> || std::is_same_v<T, std::complex<double>>);

public:
    static constexpr index_t grain = 1 << 15;   // real numbers per chunk in the vector updates

    explicit BasicRk4(std::size_t size) : start_(size), sum_(size), slope_(size) {}
    std::size_t size() const noexcept { return start_.size(); }

    // rhs(t, y, dydt) with y a read-only span and dydt a span to fill completely. It may use the same pool.
    template <class Rhs>
    void step(std::span<T> y, double t, double dt, WorkerPool& pool, Rhs&& rhs) {
        if (y.size() != size()) throw Error(Errc::invalid_argument, "Rk4: the state has the wrong length");
        const std::span<const T> now(y);
        const std::span<T> k(slope_);
        const std::span<double> state = real(y);
        const auto each = [&](auto&& f) {
            parallel_for(pool, static_cast<index_t>(state.size()), grain, [&](Range r, int) {
                for (auto m = static_cast<std::size_t>(r.begin); m < static_cast<std::size_t>(r.end); ++m) f(m);
            });
        };
        double* const u = state.data();
        double* const u0 = real(start_).data();
        double* const acc = real(sum_).data();
        const double* const s = real(slope_).data();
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

    // The same step with the same bits for a field without halo, with less traffic between memory and cache.
    // rhs(t, now, k, slope) fills the slopes of plane k, the cells whose last index is k. `now` is a FieldView<const T, Rank>
    // of the whole state, `slope` a FieldView<T, Rank - 1>: slope(c, i, j) belongs to cell (i, j, k). Every plane is updated
    // while its slopes are in the cache. rhs runs inside a chunk, so it may read `now` anywhere, but must not use `pool`.
    template <int Rank, class Rhs>
    void step_by_plane(std::span<T> y, const Layout<Rank>& layout, double t, double dt, WorkerPool& pool, Rhs&& rhs) {
        static_assert(Rank >= 2, "a plane needs at least one axis besides the last");
        constexpr auto last = static_cast<std::size_t>(Rank - 1);
        Index<Rank - 1> flat{};
        index_t cells = 1;
        for (std::size_t a = 0; a < last; ++a) cells *= flat[a] = layout.extents()[a];
        const index_t planes = layout.extents()[last], components = layout.components();
        if (y.size() != size() || layout.required_size() != static_cast<index_t>(size()) || cells * planes * components != layout.required_size() || layout.halo() != Index<Rank>{})
            throw Error(Errc::invalid_argument, "Rk4: step_by_plane needs a state and a layout of the right length, without halo or padding");
        const Layout<Rank - 1> plane(flat, {}, static_cast<int>(components));
        if (plane_slope_.size() < static_cast<std::size_t>(pool.workers())) plane_slope_.resize(static_cast<std::size_t>(pool.workers()));
        for (auto& s : plane_slope_) s.resize(static_cast<std::size_t>(cells * components));

        // update(m, s, n): n slopes s of the real numbers m ... m + n - 1 of the state
        constexpr index_t reals = is_complex<T> ? 2 : 1;
        const index_t planes_per_chunk = std::max<index_t>(1, 4096 / (reals * cells * components));
        const auto stage = [&](double at, std::span<const T> from, auto&& update) {
            const FieldView<const T, Rank> now(from, layout);
            parallel_for(pool, planes, planes_per_chunk, [&](Range r, int worker) {
                const std::span<T> own(plane_slope_[static_cast<std::size_t>(worker)]);
                const FieldView<T, Rank - 1> slope(own, plane);
                for (index_t k = r.begin; k < r.end; ++k) {
                    rhs(at, now, k, slope);
                    for (index_t c = 0; c < components; ++c) update(reals * cells * (k + planes * c), real(own).data() + reals * cells * c, reals * cells);
                }
            });
        };
        double* const u = real(y).data();
        double* const one = real(start_).data();   // the stages read y, one, two and one
        double* const two = real(slope_).data();
        double* const acc = real(sum_).data();
        const double half = 0.5 * dt, sixth = dt / 6.0, third = dt / 3.0;
        const auto middle = [=](double* to, double h) {
            return [=](index_t m, const double* __restrict s, index_t n) {
                const double* __restrict u0 = u + m;
                double *__restrict a = acc + m, *__restrict next = to + m;
                for (index_t q = 0; q < n; ++q) { a[q] += third * s[q]; next[q] = u0[q] + h * s[q]; }
            };
        };
        stage(t, y, [=](index_t m, const double* __restrict s, index_t n) {
            const double* __restrict u0 = u + m;
            double *__restrict a = acc + m, *__restrict next = one + m;
            for (index_t q = 0; q < n; ++q) { a[q] = u0[q] + sixth * s[q]; next[q] = u0[q] + half * s[q]; }
        });
        stage(t + half, start_, middle(two, half));
        stage(t + half, slope_, middle(one, dt));
        stage(t + dt, start_, [=](index_t m, const double* __restrict s, index_t n) {
            const double* __restrict a = acc + m;
            double* __restrict to = u + m;
            for (index_t q = 0; q < n; ++q) to[q] = a[q] + sixth * s[q];
        });
    }

private:
    static std::span<double> real(std::span<T> v) noexcept {
        if constexpr (is_complex<T>) return as_real(v);
        else return v;
    }
    std::vector<T> start_, sum_, slope_;
    std::vector<std::vector<T>> plane_slope_;   // one per worker, allocated by the first step_by_plane
};
using Rk4 = BasicRk4<double>;
using ComplexRk4 = BasicRk4<std::complex<double>>;

}  // namespace cksim
