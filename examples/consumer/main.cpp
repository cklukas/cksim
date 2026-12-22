// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
// Uses the header templates and the compiled parts of an installed cksim: diffusion on a ring, stopped and resumed.
#include <cksim/cksim.hpp>

#include <cmath>
#include <cstdio>
#include <iostream>
#include <vector>

namespace {
constexpr cksim::index_t cells = 100;
constexpr double rate = 0.2;

struct Ring { std::vector<double> u = std::vector<double>(cells), next = u; };

void advance(Ring& s, cksim::WorkerPool& pool) {
    const cksim::FieldView<const double, 1> u(std::span<const double>(s.u), cksim::Layout<1>({cells}));
    cksim::parallel_for(pool, cells, 16, [&](cksim::Range r, int) {
        for (auto i = r.begin; i < r.end; ++i) {
            const auto l = cksim::wrap_index(i - 1, cells), h = cksim::wrap_index(i + 1, cells);
            s.next[static_cast<std::size_t>(i)] = u(i) + rate * (u(l) - 2 * u(i) + u(h));
        }
    });
    std::swap(s.u, s.next);
}
}  // namespace

int main() {
    cksim::WorkerPool pool(2);
    const cksim::Identity id = cksim::Identity().set("model", "diffusion on a ring").set("cells", cells).set("rate", rate);
    const auto step = [&](Ring& s, const cksim::StepClock&) { advance(s, pool); };
    const char* file = "consumer.ckpt";

    Ring whole;
    whole.u[0] = 1;
    Ring part = whole;
    cksim::StepClock a(1.0), b(1.0), c(1.0);
    cksim::run_until(a, 40, whole, step);

    cksim::run_until(b, 15, part, step);
    cksim::save_checkpoint(file, id, b, [&](cksim::CheckpointWriter& w) { w.put("u", part.u); });
    Ring resumed;
    const auto record = cksim::Checkpoint::open(file, id);
    record.get("u", std::span<double>(resumed.u));
    record.restore(c);
    cksim::run_until(c, 40, resumed, step);
    std::remove(file);

    double sum = 0;
    for (double x : whole.u) sum += x;
    const bool ok = resumed.u == whole.u && c.step() == 40 && std::abs(sum - 1) < 1e-14;
    std::cout << "cksim " << cksim::version() << " revision '" << cksim::source_revision() << "' consumer " << (ok ? "ok" : "FAILED") << '\n';
    return ok ? 0 : 1;
}
