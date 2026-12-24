// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
#include "check.hpp"
#include "cksim/field.hpp"
#include "cksim/iterate.hpp"
#include "cksim/parallel.hpp"
#include "cksim/random.hpp"
#include "cksim/sites.hpp"

#include <algorithm>
#include <random>
#include <vector>

using namespace cksim;
using Words = std::array<std::uint32_t, 4>;

// The known-answer values of the authors' own library, Random123.
static_assert(philox4x32({0, 0, 0, 0}, {0, 0}) == Words{0x6627e8d5, 0xe169c58d, 0xbc57ac4c, 0x9b00dbd8});
static_assert(philox4x32({~0U, ~0U, ~0U, ~0U}, {~0U, ~0U}) == Words{0x408f276d, 0x41c83b0e, 0xa20bc7c6, 0x6d5451fd});
static_assert(philox4x32({0x243f6a88, 0x85a308d3, 0x13198a2e, 0x03707344}, {0xa4093822, 0x299f31d0}) == Words{0xd16cfe09, 0x94fdcceb, 0x5001e420, 0x24126ea1});
// The 10000th number that C++26 requires of std::philox4x32 with its default seed.
static_assert(philox4x32({2499, 0, 0, 0}, {20111115, 0})[3] == 1955073260);
static_assert(std::uniform_random_bit_generator<RandomSequence>);

namespace {
// Correlation of f(n) and g(n) in units of its standard error, for numbers with mean 0 and variance 1.
template <class F, class G>
double correlation(index_t count, F&& f, G&& g) {
    double sum = 0;
    for (index_t n = 0; n < count; ++n) sum += f(n) * g(n);
    return sum / std::sqrt(static_cast<double>(count));
}
double standard(double uniform) { return (uniform - 0.5) * std::sqrt(12.0); }
// Squared deviation from equal filling of 256 bins, minus its mean, in units of its standard deviation.
template <class F>
double unevenness(index_t count, F&& uniform) {
    std::vector<double> bins(256);
    for (index_t n = 0; n < count; ++n) bins.at(static_cast<std::size_t>(uniform(n) * 256)) += 1;
    const double want = static_cast<double>(count) / 256;
    double chi2 = 0;
    for (double b : bins) chi2 += (b - want) * (b - want) / want;
    return (chi2 - 255) / std::sqrt(2 * 255.0);
}
}  // namespace

TEST("random: the ends of the unit interval are never reached") {
    CHECK(unit_interval(0) == 0x1p-53 && unit_interval(~std::uint64_t{0}) == 1 - 0x1p-53);
    CHECK(unit_interval(std::uint64_t{1} << 63) == 0.5 + 0x1p-53);
}

TEST("random: counter and key hold seed, site and stream without overlap") {
    const index_t site = 0x0000'1234'89ab'cdef, stream = 0x0000'5678'7654'3210;
    auto r = SiteRandom(0x1111222233334444).at(site, stream);
    for (std::uint32_t block = 0; block < 3; ++block) {
        const auto w = philox4x32({block, 0x89abcdef, 0x56781234, 0x76543210}, {0x33334444, 0x11112222});
        const auto a = r(), b = r();
        CHECK(a == (std::uint64_t{w[1]} << 32 | w[0]) && b == (std::uint64_t{w[3]} << 32 | w[2]));
    }
    const SiteRandom any(1);
    CHECK_ERROR(invalid_argument, any.at(-1));
    CHECK_ERROR(invalid_argument, any.at(0, -1));
    CHECK_ERROR(invalid_argument, any.at(SiteRandom::limit));
    CHECK_ERROR(invalid_argument, any.at(0, SiteRandom::limit));
    CHECK(any.at(SiteRandom::limit - 1, SiteRandom::limit - 1)() != any.at(SiteRandom::limit - 1, SiteRandom::limit - 2)());
}

TEST("random: a field is the same for every order and every number of workers") {
    const Grid<3> grid({13, 10, 9}, {1, 1, 1}, {0, 0, 0}, {1, 0, 2});
    const PeriodicSites<3> sites(grid.extents());
    const SiteRandom random(47);
    Field<double, 3> forward(grid);
    for_each(grid.interior(), [&, v = forward.view()](index_t i, index_t j, index_t k) {
        CHECK(grid.number({i, j, k}) == sites.site({i, j, k}));
        v(i, j, k) = random.at(grid.number({i, j, k})).normal();
    });
    Field<double, 3> backward(grid);
    for (index_t k = 9; k-- > 0;)
        for (index_t j = 10; j-- > 0;)
            for (index_t i = 13; i-- > 0;) backward.view()(i, j, k) = random.at(grid.number({i, j, k})).normal();
    CHECK(std::ranges::equal(forward.storage(), backward.storage()));
    for (int workers : {1, 2, 4}) {
        WorkerPool pool(workers);
        Field<double, 3> f(grid);
        parallel_for(pool, 9, 1, [&, v = f.view()](Range planes, int) {
            for_each(Box<3>{{0, 0, planes.begin}, {13, 10, planes.end}}, [&](index_t i, index_t j, index_t k) { v(i, j, k) = random.at(grid.number({i, j, k})).normal(); });
        });
        CHECK(std::ranges::equal(forward.storage(), f.storage()));
    }
}

TEST("random: uniform and normal numbers have the right distribution") {
    constexpr index_t count = 1 << 19;
    const SiteRandom random(2026);
    CHECK(std::abs(unevenness(count, [&](index_t n) { return random.at(n).uniform(); })) < 5);              // across sites
    CHECK(std::abs(unevenness(count, [r = random.at(7)](index_t) mutable { return r.uniform(); })) < 5);    // along one sequence
    double m1 = 0, m2 = 0, m3 = 0, m4 = 0, beyond = 0;
    for (index_t n = 0; n < count / 2; ++n) {
        auto r = random.at(n, 1);
        for (int q = 0; q < 2; ++q) {
            const double x = r.normal();
            m1 += x; m2 += x * x; m3 += x * x * x; m4 += x * x * x * x;
            beyond += std::abs(x) > 2;
        }
    }
    const double n = static_cast<double>(count), error = 5 / std::sqrt(n);
    CHECK_NEAR(m1 / n, 0.0, error);
    CHECK_NEAR(m2 / n, 1.0, error * std::sqrt(2.0));
    CHECK_NEAR(m3 / n, 0.0, error * std::sqrt(15.0));
    CHECK_NEAR(m4 / n, 3.0, error * std::sqrt(96.0));
    CHECK_NEAR(beyond / n, std::erfc(std::sqrt(2.0)), error * std::sqrt(0.0455 * 0.9545));
}

TEST("random: neighbouring sites, streams, seeds and draws are not correlated, and a poor generator is caught") {
    constexpr index_t count = 1 << 18;
    const SiteRandom random(1), next(2);
    const auto here = [&](index_t n) { return standard(random.at(n).uniform()); };
    CHECK(std::abs(correlation(count, here, [&](index_t n) { return standard(random.at(n + 1).uniform()); })) < 5);
    CHECK(std::abs(correlation(count, here, [&](index_t n) { return standard(random.at(n, 1).uniform()); })) < 5);
    CHECK(std::abs(correlation(count, here, [&](index_t n) { return standard(next.at(n).uniform()); })) < 5);
    CHECK(std::abs(correlation(count, here, [&](index_t n) { auto r = random.at(n); r.uniform(); return standard(r.uniform()); })) < 5);
    // Multiples of an odd constant fill the interval evenly but are far from independent.
    const auto poor = [](index_t n) { return standard(unit_interval(static_cast<std::uint64_t>(n) * 0x9e3779b97f4a7c15U)); };
    CHECK(std::abs(correlation(count, poor, [&](index_t n) { return poor(n + 1); })) > 50);
    CHECK(std::abs(unevenness(count, [&](index_t n) { const double u = random.at(n).uniform(); return u * u; })) > 50);
}

TEST("random: many sites at once give the same bits as one site after the other") {
    const SiteRandom random(0x1111222233334444);
    const index_t last = SiteRandom::limit - 1;
    for (const index_t first : {index_t{0}, index_t{77}, (index_t{1} << 32) - 40, last - 300})
        for (const index_t stream : {index_t{0}, index_t{0x0000'5678'7654'3210}, last})
            for (const std::size_t n : {0u, 1u, 63u, 64u, 65u, 200u, 301u}) {
                std::vector<double> want_u(n), want_v(n), want_p(n), want_q(n);
                for (std::size_t i = 0; i < n; ++i) {
                    auto r = random.at(first + static_cast<index_t>(i), stream), g = r;
                    want_u[i] = r.uniform();
                    want_v[i] = r.uniform();
                    want_p[i] = g.normal();
                    want_q[i] = g.normal();
                }
                std::vector<double> u(n), v(n), alone(n);
                random.fill_uniform(first, stream, u, v);
                random.fill_uniform(first, stream, alone);
                CHECK(u == want_u && v == want_v && alone == want_u);
                random.fill_normal(first, stream, u, v);
                random.fill_normal(first, stream, alone);
                CHECK(u == want_p && v == want_q && alone == want_p);
            }
    std::vector<double> two(2), three(3);
    random.fill_uniform(last - 1, 0, two);
    CHECK_ERROR(invalid_argument, random.fill_uniform(last, 0, two));
    CHECK_ERROR(invalid_argument, random.fill_uniform(-1, 0, two));
    CHECK_ERROR(invalid_argument, random.fill_uniform(0, last + 1, two));
    CHECK_ERROR(invalid_argument, random.fill_normal(0, -1, two));
    CHECK_ERROR(invalid_argument, random.fill_normal(0, 0, two, three));
}

int main() { return test::run(); }
