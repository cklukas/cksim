// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
#include "check.hpp"
#include "cksim/boundary.hpp"
#include "cksim/field.hpp"
#include "cksim/iterate.hpp"

#include <algorithm>
#include <complex>
#include <numbers>

using namespace cksim;

TEST("grid: coordinates, placement and boxes of a rectangular shape") {
    const Grid<3> g({5, 3, 2}, {0.5, 0.25, 2.0}, {-1.0, 10.0, 0.0}, {1, 2, 0});
    CHECK(g.coordinate(0, 0) == -1.0);
    CHECK(g.coordinate(0, 4) == 1.0);
    CHECK(g.coordinate(0, -1) == -1.5);
    CHECK(g.coordinate(1, 2, true) == 10.0 + 2 * 0.25 + 0.125);
    const auto edge = g.position({1, 1, 1}, edge_placement[0]);
    CHECK(edge[0] == -0.25 && edge[1] == 10.25 && edge[2] == 2.0);
    const auto face = g.position({1, 1, 1}, face_placement[0]);
    CHECK(face[0] == -0.5 && face[1] == 10.375 && face[2] == 3.0);
    const auto cell = g.position({0, 0, 0}, cell_placement<3>());
    CHECK(cell[0] == -0.75 && cell[1] == 10.125 && cell[2] == 1.0);
    CHECK(g.interior().size() == 30);
    CHECK(g.padded().size() == 7 * 7 * 2);
    CHECK(!g.interior().contains({5, 0, 0}) && g.padded().contains({5, -2, 1}));
}

TEST("grid: invalid geometry is refused") {
    CHECK_ERROR(invalid_argument, (Grid<1>({0}, {1.0}, {0.0})));
    CHECK_ERROR(invalid_argument, (Grid<1>({-4}, {1.0}, {0.0})));
    CHECK_ERROR(invalid_argument, (Grid<1>({4}, {1.0}, {0.0}, {-1})));
    CHECK_ERROR(invalid_argument, (Grid<2>({4, 4}, {1.0, 0.0}, {0.0, 0.0})));
    CHECK_ERROR(invalid_argument, (Grid<2>({4, 4}, {1.0, NAN}, {0.0, 0.0})));
    CHECK_ERROR(invalid_argument, (Grid<1>({4}, {1.0}, {INFINITY})));
    const index_t big = index_t{1} << 32, top = std::numeric_limits<index_t>::max();
    CHECK_ERROR(overflow, (Grid<2>({big, big}, {1.0, 1.0}, {0.0, 0.0})));
    CHECK_ERROR(overflow, (Grid<1>({top}, {1.0}, {0.0}, {1})));
    CHECK_ERROR(overflow, (Grid<1>({4}, {1.0}, {0.0}, {top})));
    CHECK_ERROR(overflow, (Layout<3>({1 << 21, 1 << 21, 1 << 20}, {}, 3)));   // 2^62 fits, three times that does not
    CHECK((Layout<3>({1 << 21, 1 << 21, 1 << 20}, {}, 1).required_size()) == index_t{1} << 62);
}

TEST("view: an existing 1D vector and an existing component-major 3D vector without a copy") {
    std::vector<double> line(7);
    const FieldView<double, 1> u(line, Layout<1>({7}));
    u(3) = 5;
    u(0, 6) = 7;
    CHECK(line[3] == 5 && line[6] == 7 && u.data() == line.data());

    const int N = 4;   // index rule of the research lattice: ((c N + k) N + j) N + i
    std::vector<double> d(3 * N * N * N);
    for (std::size_t m = 0; m < d.size(); ++m) d[m] = static_cast<double>(m);
    const FieldView<const double, 3> v(std::span<const double>(d), Layout<3>({N, N, N}, {}, 3));
    bool same = true;
    for (int c = 0; c < 3; ++c)
        for_each(Box<3>{{0, 0, 0}, {N, N, N}}, [&](index_t i, index_t j, index_t k) { same = same && v(c, i, j, k) == static_cast<double>(((c * N + k) * N + j) * N + i); });
    CHECK(same);
    CHECK(v.row(2, 1, 3)[2] == v(2, 2, 1, 3));
    CHECK(&v.component(1)(0, 0, 0) == d.data() + N * N * N);
}

TEST("view: rectangular shape with halo reaches every element exactly once") {
    const Grid<3> g({5, 3, 2}, {1, 1, 1}, {0, 0, 0}, {2, 1, 3});
    Field<int, 3> f(g, edge_placement);
    CHECK(static_cast<index_t>(f.storage().size()) == 3 * 9 * 5 * 8);
    auto v = f.view();
    for (int c = 0; c < 3; ++c) for_each(g.padded(), [&](index_t i, index_t j, index_t k) { v(c, i, j, k) += 1; });
    bool once = true;
    for (int x : f.storage()) once = once && x == 1;
    CHECK(once);
    CHECK_ERROR(invalid_argument, (v.at(0, {7, 0, 0})));
    CHECK_ERROR(invalid_argument, (v.at(3, {0, 0, 0})));
    CHECK_ERROR(invalid_argument, (v.component(3)));
    CHECK((v.at(2, {-2, 3, 4}) == 1));
}

TEST("view: explicit strides skip padding, and overlapping strides are refused") {
    std::vector<int> pad(200, -1);
    const Layout<2> l({3, 4}, {0, 0}, 2, {1, 8}, 50);   // rows of 3 every 8 elements, components every 50
    CHECK(l.required_size() == 50 + 3 * 8 + 3);
    const FieldView<int, 2> v(pad, l);
    for (int c = 0; c < 2; ++c) for_each(Box<2>{{0, 0}, {3, 4}}, [&](index_t i, index_t j) { v(c, i, j) = c; });
    CHECK(pad[2] == 0 && pad[3] == -1 && pad[8] == 0 && pad[50] == 1 && pad[53] == -1);
    int touched = 0;
    for (int x : pad) touched += x >= 0;
    CHECK(touched == 24);
    CHECK_ERROR(invalid_argument, (Layout<2>({3, 4}, {0, 0}, 1, {1, 2}, 0)));     // rows overlap
    CHECK_ERROR(invalid_argument, (Layout<2>({3, 4}, {0, 0}, 2, {1, 3}, 11)));    // components overlap
    CHECK_ERROR(invalid_argument, (Layout<2>({3, 4}, {0, 0}, 1, {2, 8}, 0)));     // first axis not contiguous
    CHECK_ERROR(invalid_argument, (Layout<2>({3, 4}, {0, 0}, 0)));
}

TEST("view: short storage is refused") {
    std::vector<double> s(23);
    CHECK_ERROR(storage_too_small, (FieldView<double, 2>(s, Layout<2>({6, 4}))));
    s.resize(24);
    CHECK((FieldView<double, 2>(s, Layout<2>({6, 4})).extent(1) == 4));
}

TEST("boundary: wrapping in both directions, far beyond one period") {
    for (index_t n : {1, 2, 5}) for (index_t i = -13; i <= 13; ++i) {
        const index_t w = wrap_index(i, n);
        CHECK(w >= 0 && w < n && (i - w) % n == 0);
    }
    CHECK(map_index(Boundary::clamp, -3, 5) == 0 && map_index(Boundary::clamp, 9, 5) == 4 && map_index(Boundary::clamp, 2, 5) == 2);
    for (const Boundary b : {Boundary::periodic, Boundary::clamp}) for (index_t n : {1, 2, 3, 7}) {
        index_t next = 0;
        bool ok = true;
        for_each_with_neighbours(b, n, [&](index_t i, index_t im, index_t ip) { ok = ok && i == next++ && im == map_index(b, i - 1, n) && ip == map_index(b, i + 1, n); });
        CHECK(ok && next == n);
    }
}

TEST("planes: every cell once with its mapped neighbours") {
    const Index<3> n{4, 1, 3};
    for (const Boundary b : {Boundary::periodic, Boundary::clamp}) {
        index_t count = 0;
        bool ok = true;
        for (index_t plane = 0; plane < n[2]; ++plane)
            for_each_in_plane(b, n, plane, [&](const Cell3& c) {
                ok = ok && c.i + n[0] * (c.j + n[1] * c.k) == count++ && c.k == plane;
                ok = ok && c.im == map_index(b, c.i - 1, n[0]) && c.ip == map_index(b, c.i + 1, n[0]) && c.jm == map_index(b, c.j - 1, n[1]) && c.jp == map_index(b, c.j + 1, n[1]) && c.km == map_index(b, c.k - 1, n[2]) && c.kp == map_index(b, c.k + 1, n[2]);
            });
        CHECK(ok && count == 12);
    }
    static_assert(cell_in_halo_field(4, 5, 6).x(-1) == 3 && cell_in_halo_field(4, 5, 6).y(0) == 5 && cell_in_halo_field(4, 5, 6).z(1) == 7);
    const Cell3 h = cell_in_halo_field(0, 5, 2);
    CHECK(h.im == -1 && h.jp == 6 && h.km == 1);
}

TEST("halo: boxes cover the padded shell exactly once") {
    const Index<3> n{4, 3, 5}, h{1, 2, 3};
    const Grid<3> g(n, {1, 1, 1}, {0, 0, 0}, h);
    Field<int, 3> f(g);
    auto v = f.view();
    for (const auto& b : halo_boxes<3>(n, h)) for_each(b, [&](auto... i) { v(i...) += 1; });
    bool ok = true;
    for_each(g.padded(), [&](index_t i, index_t j, index_t k) { ok = ok && v(i, j, k) == (g.interior().contains({i, j, k}) ? 0 : 1); });
    CHECK(ok);
}

TEST("halo: filled values equal the mapped interior values, corners included") {
    for (const Boundary bx : {Boundary::periodic, Boundary::clamp}) for (const Boundary by : {Boundary::periodic, Boundary::clamp}) {
        const Grid<2> g({3, 2}, {1, 1}, {0, 0}, {4, 5});   // halo wider than the domain
        Field<double, 2> f(g, std::vector<Placement<2>>(2));
        auto v = f.view();
        for (int c = 0; c < 2; ++c) for_each(g.interior(), [&](index_t i, index_t j) { v(c, i, j) = 100 * c + 10 * static_cast<double>(j) + static_cast<double>(i) + 1; });
        fill_halo(v, {bx, by});
        bool ok = true;
        for (int c = 0; c < 2; ++c) for_each(g.padded(), [&](index_t i, index_t j) { ok = ok && v(c, i, j) == v(c, map_index(bx, i, 3), map_index(by, j, 2)); });
        CHECK(ok);
    }
}

TEST("rank 4: neighbours on a small periodic lattice") {
    const Grid<4> g({4, 4, 4, 6}, {1, 1, 1, 1}, {0, 0, 0, 0}, {1, 1, 1, 1});
    Field<double, 4> f(g);
    auto v = f.view();
    for_each(g.interior(), [&](index_t x, index_t y, index_t z, index_t t) { v(x, y, z, t) = static_cast<double>(x + 4 * (y + 4 * (z + 4 * t))); });
    fill_halo(v, {Boundary::periodic, Boundary::periodic, Boundary::periodic, Boundary::periodic});
    CHECK(v(-1, 0, 0, 0) == 3 && v(0, 0, 0, 6) == 0 && v(4, 4, 4, 6) == 0 && v(-1, -1, -1, -1) == 4 * 4 * 4 * 6 - 1);
}

TEST("neighbours by offset: 26 neighbours of a complex plane wave on a periodic grid") {
    using C = std::complex<double>;
    const Grid<3> grid({6, 8, 5}, {1, 1, 1}, {0, 0, 0});
    const std::array<double, 3> k{2 * std::numbers::pi / 6, 4 * std::numbers::pi / 8, 2 * std::numbers::pi / 5};
    Field<C, 3> u(grid);
    const auto v = u.view();
    for_each(grid.interior(), [&](index_t x, index_t y, index_t z) { v(x, y, z) = std::polar(1.0, k[0] * static_cast<double>(x) + k[1] * static_cast<double>(y) + k[2] * static_cast<double>(z)); });
    const double factor = (1 + 2 * std::cos(k[0])) * (1 + 2 * std::cos(k[1])) * (1 + 2 * std::cos(k[2])) - 1;
    double worst = 0;
    for (index_t plane = 0; plane < 5; ++plane)
        for_each_in_plane(Boundary::periodic, grid.extents(), plane, [&](const Cell3& c) {
            C sum = 0;
            for (int a = -1; a <= 1; ++a)
                for (int b = -1; b <= 1; ++b)
                    for (int d = -1; d <= 1; ++d) {
                        CHECK(c.x(a) == wrap_index(c.i + a, 6) && c.y(b) == wrap_index(c.j + b, 8) && c.z(d) == wrap_index(c.k + d, 5));
                        if (a || b || d) sum += v(c.x(a), c.y(b), c.z(d));
                    }
            worst = std::max(worst, std::abs(sum - factor * v(c.i, c.j, c.k)));
        });
    CHECK(worst < 1e-13);
}

TEST("cell numbers: first axis fastest, without the halo") {
    const Grid<3> grid({4, 3, 2}, {1, 1, 1}, {0, 0, 0}, {2, 1, 0});
    index_t next = 0;
    for_each(grid.interior(), [&](index_t i, index_t j, index_t k) { CHECK(grid.number({i, j, k}) == next++); });
    CHECK(next == 24);
}

int main() { return test::run(); }
