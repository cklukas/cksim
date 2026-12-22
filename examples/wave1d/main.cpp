// Copyright (c) 2026 Dr. Christian Klukas. All rights reserved.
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
    const cksim::Observer<wave1d::Wave> report{8, [](const cksim::StepClock& c, const wave1d::Wave& s) {
        std::cout << "t = " << std::setprecision(4) << c.time() << "  energy " << std::setprecision(10) << s.energy() << '\n';
    }};
    cksim::run_until<wave1d::Wave>(clock, 32, w, [](wave1d::Wave& s, const cksim::StepClock& c) { s.step(c.dt()); }, std::span(&report, 1));
    // #endregion observer
    return 0;
}
