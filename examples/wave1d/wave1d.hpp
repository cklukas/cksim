// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
// The wave equation u'' = c^2 u_xx on a periodic interval: second differences in space, kick-drift-kick in time.
// The model owns its equation. cksim supplies the grid, storage, boundary rule, clock and step order.
#pragma once
#include <cmath>
#include <numbers>

#include "cksim/boundary.hpp"
#include "cksim/field.hpp"
#include "cksim/step.hpp"

namespace wave1d {

struct Wave {
    double speed = 1;
    cksim::Field<double, 1> u, v, a;   // displacement, velocity, acceleration

    Wave(cksim::index_t cells, double length, double c) : speed(c), u(cksim::Grid<1>({cells}, {length / static_cast<double>(cells)}, {0.0})), v(u.grid()), a(u.grid()) {}

    // #region step
    void accelerate() {
        const double h = u.grid().spacing(0), k = speed * speed / (h * h);
        const double* const x = u.view().data();
        double* const y = a.view().data();
        cksim::for_each_with_neighbours(
            cksim::Boundary::periodic, u.grid().extent(0),
            [=](cksim::index_t i, cksim::index_t im, cksim::index_t ip) {
                y[i] = k * (x[ip] - 2 * x[i] + x[im]);
            });
    }
    void step(double dt) {
        using Line = cksim::Field<double, 1>;
        const auto add = [](Line& to, double factor, const Line& from) {
            for (std::size_t i = 0; i < to.storage().size(); ++i)
                to.storage()[i] += factor * from.storage()[i];
        };
        cksim::kick_drift_kick(
            dt,
            [&](double t) { add(v, t, a); },    // kick
            [&](double t) { add(u, t, v); },    // drift
            [&] { accelerate(); });             // new force
    }
    // #endregion step
    double energy() const {
        const auto n = u.storage().size();
        const double h = u.grid().spacing(0);
        double e = 0;
        for (std::size_t i = 0; i < n; ++i) {
            const double d = (u.storage()[(i + 1) % n] - u.storage()[i]) / h;
            e += 0.5 * h * (v.storage()[i] * v.storage()[i] + speed * speed * d * d);
        }
        return e;
    }
};

// Exact solution sin(2 pi (x - t)) on the unit interval at speed 1.
inline double exact(double x, double t) { return std::sin(2 * std::numbers::pi * (x - t)); }
inline double exact_velocity(double x, double t) { return -2 * std::numbers::pi * std::cos(2 * std::numbers::pi * (x - t)); }

// `sign` = -1 starts the wave in the wrong direction.
inline Wave travelling_wave(cksim::index_t cells, double sign = 1) {
    Wave w(cells, 1.0, 1.0);
    for (cksim::index_t i = 0; i < cells; ++i) {
        const double x = w.u.grid().coordinate(0, i);
        w.u.view()(i) = exact(x, 0);
        w.v.view()(i) = sign * exact_velocity(x, 0);
    }
    w.accelerate();
    return w;
}

inline double relative_error(const Wave& w, double t) {
    double e = 0, n = 0;
    for (cksim::index_t i = 0; i < w.u.grid().extent(0); ++i) {
        const double x = exact(w.u.grid().coordinate(0, i), t), d = w.u.view()(i) - x;
        e += d * d;
        n += x * x;
    }
    return std::sqrt(e / n);
}

// Relative L2 displacement error at t = 0.25 with dt = h / 2.
inline double error_at_quarter(cksim::index_t cells, double sign = 1) {
    Wave w = travelling_wave(cells, sign);
    cksim::StepClock clock(0.5 / static_cast<double>(cells));
    cksim::run_until(clock, cells / 2, w, [](Wave& s, const cksim::StepClock& c) { s.step(c.dt()); });
    return relative_error(w, clock.time());
}

}  // namespace wave1d
