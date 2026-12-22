// Copyright (c) 2026 Dr. Christian Klukas. All rights reserved.
#include "check.hpp"
#include "cksim/iterate.hpp"
#include "cksim/stagger.hpp"

#include <algorithm>
#include <numbers>

using namespace cksim;

namespace {
constexpr double tau = 2 * std::numbers::pi;

// A smooth periodic vector field without symmetry, and its curl. Unit box.
Curl vec(double x, double y, double z) {
    return {std::sin(tau * (y + 2 * z)) + std::cos(tau * x), std::cos(tau * (z - x)) * std::sin(tau * y), std::sin(tau * (x + y)) + 0.3 * std::cos(tau * 2 * z)};
}
Curl curl_exact(double x, double y, double z) {
    return {tau * std::cos(tau * (x + y)) + tau * std::sin(tau * (z - x)) * std::sin(tau * y),
            2 * tau * std::cos(tau * (y + 2 * z)) - tau * std::cos(tau * (x + y)),
            tau * std::sin(tau * (z - x)) * std::sin(tau * y) - tau * std::cos(tau * (y + 2 * z))};
}
template <class F>
void fill(Field<double, 3>& f, F&& value) {
    auto v = f.view();
    for (int c = 0; c < 3; ++c) for_each(f.grid().interior(), [&](index_t i, index_t j, index_t k) {
        const auto x = f.position(c, {i, j, k});
        v(c, i, j, k) = value(x[0], x[1], x[2])[static_cast<std::size_t>(c)];
    });
}
Grid<3> cube(index_t n) { return Grid<3>({n, n, n}, {1.0 / static_cast<double>(n), 1.0 / static_cast<double>(n), 1.0 / static_cast<double>(n)}, {0, 0, 0}); }

double curl_error(index_t n, bool primal) {
    WorkerPool pool(2);
    const Grid<3> g = cube(n);
    Field<double, 3> in(g, primal ? edge_placement : face_placement), out(g, primal ? face_placement : edge_placement), want = out;
    fill(in, vec);
    fill(want, curl_exact);
    if (primal) curl_primal(pool, Boundary::periodic, uniform_spacing(g), std::as_const(in).view(), out.view());
    else curl_dual(pool, Boundary::periodic, uniform_spacing(g), std::as_const(in).view(), out.view());
    double e = 0;
    for (std::size_t m = 0; m < out.storage().size(); ++m) e = std::max(e, std::abs(out.storage()[m] - want.storage()[m]));
    return e;
}
double largest_divergence(const Field<double, 3>& f, bool primal, Boundary b) {
    const auto v = f.view();
    const auto n = f.grid().extents();
    double worst = 0;
    for_each(f.grid().interior(), [&](index_t i, index_t j, index_t k) {
        const double inv_h = 1 / f.grid().spacing(0);
        const double d = primal ? divergence_primal_at(v, i, j, k, map_index(b, i + 1, n[0]), map_index(b, j + 1, n[1]), map_index(b, k + 1, n[2]), inv_h)
                                : divergence_dual_at(v, i, j, k, map_index(b, i - 1, n[0]), map_index(b, j - 1, n[1]), map_index(b, k - 1, n[2]), inv_h);
        worst = std::max(worst, std::abs(d));
    });
    return worst;
}
}  // namespace

TEST("both curls converge at second order to the exact curl at the staggered positions") {
    for (bool primal : {true, false}) {
        const double a = curl_error(16, primal), b = curl_error(32, primal);
        CHECK(std::log2(a / b) > 1.8 && std::log2(a / b) < 2.2);
    }
}

TEST("the divergence of a curl vanishes, on a rectangular box too") {
    WorkerPool pool(2);
    const double h = 0.05;
    const Grid<3> g({20, 12, 7}, {h, h, h}, {0.013, -0.2, 0.4});
    Field<double, 3> edge(g, edge_placement), face(g, face_placement), b(g, face_placement), d(g, edge_placement);
    // Random numbers: the identity is algebraic and needs no smooth field.
    std::uint64_t s = 1;
    for (auto* f : {&edge, &face}) for (double& x : f->storage()) { s = s * 6364136223846793005ULL + 1442695040888963407ULL; x = static_cast<double>(s >> 11) * 0x1p-53 - 0.5; }
    curl_primal(pool, Boundary::periodic, h, std::as_const(edge).view(), b.view());
    curl_dual(pool, Boundary::periodic, h, std::as_const(face).view(), d.view());
    const double scale = 1 / (h * h);   // size of a single term
    CHECK(largest_divergence(b, true, Boundary::periodic) < 1e-14 * scale);
    CHECK(largest_divergence(d, false, Boundary::periodic) < 1e-14 * scale);

    // Negative control: one component of the curl shifted by one cell.
    Field<double, 3> shifted = b;
    for_each(g.interior(), [&](index_t i, index_t j, index_t k) { shifted.view()(1, i, j, k) = b.view()(1, wrap_index(i + 1, 20), j, k); });
    CHECK(largest_divergence(shifted, true, Boundary::periodic) > 0.1 * scale);
    Field<double, 3> shifted_d = d;
    for_each(g.interior(), [&](index_t i, index_t j, index_t k) { shifted_d.view()(2, i, j, k) = d.view()(2, i, wrap_index(j + 1, 12), k); });
    CHECK(largest_divergence(shifted_d, false, Boundary::periodic) > 0.1 * scale);
}

TEST("the two curls are adjoint: sum b . curl e = sum e . curl b on a periodic box") {
    WorkerPool pool(1);
    const Grid<3> g({6, 5, 4}, {1, 1, 1}, {0, 0, 0});
    Field<double, 3> e(g, edge_placement), b(g, face_placement), ce(g, face_placement), cb(g, edge_placement);
    std::uint64_t s = 7;
    for (auto* f : {&e, &b}) for (double& x : f->storage()) { s = s * 6364136223846793005ULL + 1442695040888963407ULL; x = static_cast<double>(s >> 44); }   // integers: exact sums
    curl_primal(pool, Boundary::periodic, 1.0, std::as_const(e).view(), ce.view());
    curl_dual(pool, Boundary::periodic, 1.0, std::as_const(b).view(), cb.view());
    double left = 0, right = 0;
    for (std::size_t m = 0; m < e.storage().size(); ++m) { left += b.storage()[m] * ce.storage()[m]; right += e.storage()[m] * cb.storage()[m]; }
    CHECK(left == right && left != 0);
}

TEST("identical bits for one, two and four workers, unequal spacing and wrong shapes refused") {
    const Grid<3> g = cube(9);
    Field<double, 3> in(g, edge_placement), a(g, face_placement), b = a;
    fill(in, vec);
    WorkerPool one(1);
    curl_primal(one, Boundary::clamp, uniform_spacing(g), std::as_const(in).view(), a.view());
    for (int w : {2, 4}) {
        WorkerPool pool(w);
        curl_primal(pool, Boundary::clamp, uniform_spacing(g), std::as_const(in).view(), b.view());
        CHECK(std::equal(a.storage().begin(), a.storage().end(), b.storage().begin()));
    }
    CHECK_ERROR(invalid_argument, uniform_spacing(Grid<3>({2, 2, 2}, {1, 1, 2}, {0, 0, 0})));
    Field<double, 3> small(cube(8), face_placement), scalar(g);
    CHECK_ERROR(invalid_argument, (curl_primal(one, Boundary::clamp, 1.0, std::as_const(in).view(), small.view()), 0));
    CHECK_ERROR(invalid_argument, (curl_primal(one, Boundary::clamp, 1.0, std::as_const(in).view(), scalar.view()), 0));
}

int main() { return test::run(); }
