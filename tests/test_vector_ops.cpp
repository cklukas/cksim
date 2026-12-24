// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
#include "check.hpp"
#include "cksim/field.hpp"
#include "cksim/vector_ops.hpp"

#include <cmath>
#include <cstring>

using namespace cksim;
using C = std::complex<double>;

namespace {
constexpr std::size_t lengths[] = {0, 1, 7, 8, 9, 16384, 3 * 16384 + 13};
template <class T>
T number(std::size_t i, double shift) {
    const double a = std::sin(0.37 * static_cast<double>(i) + shift), b = std::cos(0.11 * static_cast<double>(i) - shift);
    if constexpr (is_complex<T>) return {a, b};
    else return a + b;
}
template <class T>
std::vector<T> numbers(std::size_t n, double shift) {
    std::vector<T> v(n);
    for (std::size_t i = 0; i < n; ++i) v[i] = number<T>(i, shift);
    return v;
}
template <class S, class V>
concept can_scale = requires(WorkerPool& p, S a, V& v) { scale(p, a, v); };
static_assert(can_scale<double, std::vector<double>> && can_scale<double, std::vector<C>> && can_scale<C, std::vector<C>>);
static_assert(!can_scale<C, std::vector<double>> && !can_scale<double, std::vector<float>>);

template <class T, class S>
void against_plain_loops(S a) {
    for (const std::size_t n : lengths) {
        const auto x = numbers<T>(n, 0.2), y = numbers<T>(n, 1.7);
        std::vector<T> sum = y, scaled = y;
        for (std::size_t i = 0; i < n; ++i) {
            if constexpr (is_complex<S>) {
                sum[i] += T(a.real() * x[i].real() - a.imag() * x[i].imag(), a.real() * x[i].imag() + a.imag() * x[i].real());
                scaled[i] = T(a.real() * y[i].real() - a.imag() * y[i].imag(), a.real() * y[i].imag() + a.imag() * y[i].real());
            } else {
                sum[i] += a * x[i];
                scaled[i] *= a;
            }
        }
        T first{};
        for (int workers : {1, 2, 4}) {
            WorkerPool pool(workers);
            auto u = y, v = y;
            add_scaled(pool, a, x, u);
            CHECK(u == sum);
            scale(pool, a, v);
            CHECK(v == scaled);
            copy(pool, x, v);
            CHECK(v == x);
            const T product = inner(pool, x, y);
            if (workers == 1) first = product;
            CHECK(product == first);   // every bit, for every number of workers
        }
        T plain{};
        for (std::size_t i = 0; i < n; ++i) {
            if constexpr (is_complex<T>) plain += std::conj(x[i]) * y[i];
            else plain += x[i] * y[i];
        }
        CHECK(std::abs(first - plain) <= 1e-15 * static_cast<double>(n + 1));
    }
}
}  // namespace

TEST("vector operations: real and complex, against plain loops, for one, two and four workers") {
    against_plain_loops<double>(0.3);
    against_plain_loops<C>(0.3);
    against_plain_loops<C>(C(0.3, -1.1));
}

TEST("inner: exact for whole numbers, the first vector is conjugated") {
    WorkerPool pool(2);
    std::vector<double> x(50001);
    for (std::size_t i = 0; i < x.size(); ++i) x[i] = static_cast<double>(i % 1000);
    double want = 0;
    for (double v : x) want += v * v;
    CHECK(inner(pool, x, x) == want);
    const std::vector<C> a{{0, 1}}, b{{2, 0}};
    CHECK(inner(pool, a, b) == C(0, -2) && inner(pool, b, a) == C(0, 2));
}

TEST("vector operations: spans, storage of fields, one vector twice, unequal lengths refused") {
    WorkerPool pool(1);
    Field<double, 2> f(Grid<2>({4, 3}, {1, 1}, {0, 0}));
    std::vector<double> ones(12, 1.0);
    copy(pool, ones, f.storage());
    add_scaled(pool, 2, std::span<const double>(ones).first(5), f.storage().subspan(7));
    CHECK(inner(pool, ones, f.storage()) == 22);
    add_scaled(pool, 1.0, ones, ones);
    CHECK(ones == std::vector<double>(12, 2.0));
    const std::vector<double> shorter(11);
    CHECK_ERROR(invalid_argument, inner(pool, ones, shorter));
    CHECK_ERROR(invalid_argument, add_scaled(pool, 1.0, shorter, ones));
    CHECK_ERROR(invalid_argument, copy(pool, shorter, ones));
}

int main() { return test::run(); }
