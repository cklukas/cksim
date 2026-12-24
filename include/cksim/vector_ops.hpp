// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
// Four operations on long vectors of double or std::complex<double>, shared by the workers of a pool:
//   inner(pool, x, y)          sum of conj(x[i]) * y[i]
//   add_scaled(pool, a, x, y)  y += a * x
//   scale(pool, a, y)          y *= a
//   copy(pool, x, y)           y = x
// Vectors are anything contiguous: std::vector, std::span, Field::storage(). The factor a may be real for complex vectors.
// Results do not depend on the number of workers. Solvers built on these belong to CKMath or to the program.
#pragma once
#include <algorithm>
#include <complex>
#include <cstddef>
#include <ranges>
#include <span>
#include <type_traits>
#include <vector>

#include "cksim/complex.hpp"
#include "cksim/parallel.hpp"

namespace cksim {

namespace detail {
inline constexpr index_t vector_grain = 1 << 14;   // elements per chunk

template <class V>
using element_t = std::remove_cv_t<std::ranges::range_value_t<V>>;
template <class V>
concept NumberVector = std::ranges::contiguous_range<V> && std::ranges::sized_range<V> && (std::is_same_v<element_t<V>, double> || std::is_same_v<element_t<V>, std::complex<double>>);
template <class S, class V>
concept FactorOf = std::is_same_v<S, element_t<V>> || std::is_convertible_v<S, double>;

template <class X, class Y>
index_t common_length(const X& x, const Y& y) {
    if (std::ranges::size(x) != std::ranges::size(y)) throw Error(Errc::invalid_argument, "vector operation: both vectors need the same length");
    return static_cast<index_t>(std::ranges::size(x));
}

// The numbers of one chunk as real ones.
template <class T>
auto reals(T* data, const Range& r) noexcept {
    const std::span<T> v(data + r.begin, static_cast<std::size_t>(r.size()));
    if constexpr (is_complex<std::remove_cv_t<T>>) return as_real(v);
    else return v;
}

// Eight interleaved sums. The order is fixed here, so the compiler may use vector instructions without changing a bit.
struct Lanes {
    static constexpr std::size_t count = 8;
    double s[count] = {};
    double total() const noexcept { return ((s[0] + s[1]) + (s[2] + s[3])) + ((s[4] + s[5]) + (s[6] + s[7])); }
};
inline double inner_chunk(const double* x, const double* y, std::size_t n) noexcept {
    Lanes sum;
    std::size_t i = 0;
    for (; i + Lanes::count <= n; i += Lanes::count)
        for (std::size_t q = 0; q < Lanes::count; ++q) sum.s[q] += x[i + q] * y[i + q];
    for (std::size_t q = 0; i < n; ++i, ++q) sum.s[q] += x[i] * y[i];
    return sum.total();
}
inline std::complex<double> inner_chunk(const std::complex<double>* cx, const std::complex<double>* cy, std::size_t n) noexcept {
    const auto *x = reinterpret_cast<const double*>(cx), *y = reinterpret_cast<const double*>(cy);   // allowed by [complex.numbers]
    Lanes re, im;
    const auto add = [&](std::size_t q, std::size_t i) {
        re.s[q] += x[2 * i] * y[2 * i] + x[2 * i + 1] * y[2 * i + 1];
        im.s[q] += x[2 * i] * y[2 * i + 1] - x[2 * i + 1] * y[2 * i];
    };
    std::size_t i = 0;
    for (; i + Lanes::count <= n; i += Lanes::count)
        for (std::size_t q = 0; q < Lanes::count; ++q) add(q, i + q);
    for (std::size_t q = 0; i < n; ++i, ++q) add(q, i);
    return {re.total(), im.total()};
}
}  // namespace detail

// The sum is formed in the same order for every number of workers: eight interleaved sums per chunk, then the chunks one after the other.
template <detail::NumberVector X, detail::NumberVector Y>
    requires std::is_same_v<detail::element_t<X>, detail::element_t<Y>>
detail::element_t<X> inner(WorkerPool& pool, const X& x, const Y& y) {
    using T = detail::element_t<X>;
    const index_t n = detail::common_length(x, y);
    const T *px = std::ranges::data(x), *py = std::ranges::data(y);
    ReduceScratch<T> partial;
    return parallel_reduce(pool, partial, n, detail::vector_grain, T{}, [=](Range r, int) { return detail::inner_chunk(px + r.begin, py + r.begin, static_cast<std::size_t>(r.size())); },
                           [](T a, T b) { return a + b; });
}

// x and y may be the same vector, but must not overlap otherwise.
template <class S, detail::NumberVector X, detail::NumberVector Y>
    requires(std::is_same_v<detail::element_t<X>, detail::element_t<Y>> && detail::FactorOf<S, Y>)
void add_scaled(WorkerPool& pool, S a, const X& x, Y&& y) {
    using T = detail::element_t<Y>;
    const index_t n = detail::common_length(x, y);
    const T* const px = std::ranges::data(x);
    T* const py = std::ranges::data(y);
    parallel_for(pool, n, detail::vector_grain, [=](Range r, int) {
        const std::span<const double> from = detail::reals(px, r);
        const std::span<double> to = detail::reals(py, r);
        if constexpr (is_complex<S>) {
            const double p = a.real(), q = a.imag();
            for (std::size_t i = 0; i < to.size(); i += 2) {
                const double re = from[i], im = from[i + 1];
                to[i] += p * re - q * im;
                to[i + 1] += p * im + q * re;
            }
        } else {
            const double p = static_cast<double>(a);
            for (std::size_t i = 0; i < to.size(); ++i) to[i] += p * from[i];
        }
    });
}

template <class S, detail::NumberVector Y>
    requires detail::FactorOf<S, Y>
void scale(WorkerPool& pool, S a, Y&& y) {
    using T = detail::element_t<Y>;
    T* const py = std::ranges::data(y);
    parallel_for(pool, static_cast<index_t>(std::ranges::size(y)), detail::vector_grain, [=](Range r, int) {
        const std::span<double> to = detail::reals(py, r);
        if constexpr (is_complex<S>) {
            const double p = a.real(), q = a.imag();
            for (std::size_t i = 0; i < to.size(); i += 2) {
                const double re = to[i], im = to[i + 1];
                to[i] = p * re - q * im;
                to[i + 1] = p * im + q * re;
            }
        } else {
            const double p = static_cast<double>(a);
            for (double& v : to) v *= p;
        }
    });
}

// The vectors must not overlap.
template <detail::NumberVector X, detail::NumberVector Y>
    requires std::is_same_v<detail::element_t<X>, detail::element_t<Y>>
void copy(WorkerPool& pool, const X& x, Y&& y) {
    const index_t n = detail::common_length(x, y);
    const auto* const px = std::ranges::data(x);
    auto* const py = std::ranges::data(y);
    parallel_for(pool, n, detail::vector_grain, [=](Range r, int) { std::copy_n(px + r.begin, r.size(), py + r.begin); });
}

}  // namespace cksim
