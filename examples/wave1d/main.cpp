// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
// A travelling wave at three resolutions against the exact solution.
#include <cmath>
#include <iomanip>
#include <iostream>

#include "wave1d.hpp"

int main() {
    double before = 0;
    std::cout << "cells  relative error at t = 0.25  order\n";
    for (const cksim::index_t n : {64, 128, 256}) {
        const double e = wave1d::error_at_quarter(n);
        std::cout << std::setw(5) << n << "  " << std::fixed << std::setprecision(8) << e;
        if (before > 0) std::cout << std::setw(24) << std::setprecision(3) << std::log2(before / e);
        std::cout << '\n';
        before = e;
    }

    // #region observer
    // An observer reads the state every eighth step. It cannot change it.
    wave1d::Wave w = wave1d::travelling_wave(64);
    cksim::StepClock clock(0.5 / 64);
    using wave1d::Wave;
    const auto print = [](const cksim::StepClock& c, const Wave& s) {
        std::cout << "t = " << std::setprecision(4) << c.time() << "  energy "
                  << std::setprecision(10) << s.energy() << '\n';
    };
    const auto advance = [](Wave& s, const cksim::StepClock& c) { s.step(c.dt()); };
    const cksim::Observer<Wave> report{8, print};
    cksim::run_until<Wave>(clock, 32, w, advance, std::span(&report, 1));
    // #endregion observer
    return 0;
}
