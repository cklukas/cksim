// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
// Times the core loops. Prints one JSON object: median seconds of the repeats, rates, peak memory and checkpoint size.
// Usage: cksim_benchmark [cells per axis = 96] [repeats = 5] [largest worker count = 4]
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <vector>

#include "cksim/cksim.hpp"
#include "wave1d.hpp"

namespace {
template <class F>
double median_seconds(int repeats, F&& f) {
    std::vector<double> s;
    for (int r = 0; r < repeats; ++r) {
        const auto a = std::chrono::steady_clock::now();
        f();
        s.push_back(std::chrono::duration<double>(std::chrono::steady_clock::now() - a).count());
    }
    std::sort(s.begin(), s.end());
    return s[s.size() / 2];
}
}  // namespace

int main(int argc, char** argv) {
    const cksim::index_t n = argc > 1 ? std::atol(argv[1]) : 96;
    const int repeats = argc > 2 ? std::atoi(argv[2]) : 5, most = argc > 3 ? std::atoi(argv[3]) : 4;
    if (n < 4 || repeats < 1 || most < 1) {
        std::cerr << "usage: cksim_benchmark [cells >= 4] [repeats >= 1] [workers >= 1]\n";
        return 2;
    }
    std::cout << "{\n  \"cksim\": \"" << cksim::version() << "\", \"revision\": \"" << cksim::source_revision() << "\", \"compiler\": \"" << __VERSION__ << "\",\n"
              << "  \"cells_per_axis\": " << n << ", \"repeats\": " << repeats << ",\n";

    constexpr int wave_steps = 2000;
    const double wave = median_seconds(repeats, [] {
        wave1d::Wave w = wave1d::travelling_wave(10000);
        cksim::StepClock clock(0.5e-4);
        cksim::run_until(clock, wave_steps, w, [](wave1d::Wave& s, const cksim::StepClock& c) { s.step(c.dt()); });
    });
    std::cout << "  \"wave_10000_cells\": {\"seconds\": " << wave << ", \"steps_per_second\": " << wave_steps / wave << "},\n";

    // y = (edge field, face field), y' = (curl face, -curl edge). One Runge-Kutta step holds four pairs of curls.
    const cksim::Grid<3> grid({n, n, n}, {1.0, 1.0, 1.0}, {0.0, 0.0, 0.0});
    const cksim::Layout<3> layout(grid, 3);
    const auto half = static_cast<std::size_t>(layout.required_size());
    std::vector<double> y(2 * half);
    for (std::size_t m = 0; m < y.size(); ++m) y[m] = 1e-3 * static_cast<double>((m * 7919) % 1000);
    cksim::Rk4 rk4(y.size());
    std::cout << "  \"vector_wave_rk4\": [";
    constexpr int steps = 4;
    for (int workers = 1; workers <= most; workers *= 2) {
        cksim::WorkerPool pool(workers);
        const double s = median_seconds(repeats, [&] {
            for (int q = 0; q < steps; ++q)
                rk4.step(y, 0, 0.1, pool, [&](double, std::span<const double> now, std::span<double> out) {
                    cksim::curl_dual(pool, cksim::Boundary::periodic, 1.0, cksim::FieldView<const double, 3>(now.subspan(half), layout), cksim::FieldView<double, 3>(out.first(half), layout));
                    cksim::curl_primal(pool, cksim::Boundary::periodic, -1.0, cksim::FieldView<const double, 3>(now.first(half), layout), cksim::FieldView<double, 3>(out.subspan(half), layout));
                });
        });
        std::cout << (workers > 1 ? ", " : "") << "{\"workers\": " << workers << ", \"seconds\": " << s << ", \"steps_per_second\": " << steps / s << "}";
    }
    std::cout << "],\n";

    const std::filesystem::path file = "cksim_benchmark.ckpt";
    const cksim::Identity id = cksim::Identity().set("model", "benchmark").set("cells", n);
    const cksim::StepClock clock(0.1);
    const double save = median_seconds(repeats, [&] { cksim::save_checkpoint(file, id, clock, [&](cksim::CheckpointWriter& w) { w.put("y", y); }, {.durable = false, .probe = {}}); });
    const double load = median_seconds(repeats, [&] { cksim::Checkpoint::open(file, id).get("y", std::span<double>(y)); });
    std::cout << "  \"checkpoint\": {\"bytes\": " << std::filesystem::file_size(file) << ", \"save_and_validate_seconds\": " << save << ", \"load_seconds\": " << load << "},\n"
              << "  \"peak_resident_bytes\": " << cksim::peak_resident_bytes() << "\n}\n";
    std::filesystem::remove(file);
    return 0;
}
