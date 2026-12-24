// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
#include "cksim/random.hpp"

#include <algorithm>

namespace cksim {

namespace detail {
// Not inlined, and always both values: a compiler that drops an unused sine may take another cosine, which rounds differently.
[[gnu::noinline]] void normal_pairs(const double* u, const double* v, double* first, double* second, std::size_t n) noexcept {
    for (std::size_t i = 0; i < n; ++i) {
        const double radius = std::sqrt(-2.0 * std::log(u[i])), angle = 2.0 * std::numbers::pi * v[i];
        second[i] = radius * std::sin(angle);
        first[i] = radius * std::cos(angle);
    }
}
}  // namespace detail

namespace {
constexpr std::size_t lanes = 64;   // sites computed side by side

// The four words of philox4x32 for all lanes. In one struct, so that the compiler knows they do not overlap.
struct Counters {
    std::uint32_t a[lanes], b[lanes], c[lanes], d[lanes];
};

// A function of its own: inlined into the loop over the rounds, GCC finds no vector instructions for it at -O3.
[[gnu::noinline]] void one_round(Counters& w, std::uint32_t k0, std::uint32_t k1) noexcept {
    for (std::size_t i = 0; i < lanes; ++i) {
        const std::uint64_t x = std::uint64_t{0xD2511F53U} * w.a[i], y = std::uint64_t{0xCD9E8D57U} * w.c[i];
        const std::uint32_t next_a = static_cast<std::uint32_t>(y >> 32) ^ w.b[i] ^ k0, next_c = static_cast<std::uint32_t>(x >> 32) ^ w.d[i] ^ k1;
        w.b[i] = static_cast<std::uint32_t>(y);
        w.d[i] = static_cast<std::uint32_t>(x);
        w.a[i] = next_a;
        w.c[i] = next_c;
    }
}

// The first block of `lanes` consecutive sites as two uniform numbers each.
void first_uniforms(std::array<std::uint32_t, 2> key, std::uint64_t site, std::uint64_t stream, double* first, double* second) noexcept {
    Counters w;
    for (std::size_t i = 0; i < lanes; ++i) {
        const std::uint64_t s = site + i;
        w.a[i] = 0;
        w.b[i] = static_cast<std::uint32_t>(s);
        w.c[i] = static_cast<std::uint32_t>(s >> 32) | static_cast<std::uint32_t>(stream >> 32) << 16;
        w.d[i] = static_cast<std::uint32_t>(stream);
    }
    for (int round = 0; round < 10; ++round) {
        one_round(w, key[0], key[1]);
        key[0] += 0x9E3779B9U;
        key[1] += 0xBB67AE85U;
    }
    for (std::size_t i = 0; i < lanes; ++i) first[i] = unit_interval(std::uint64_t{w.a[i]} | std::uint64_t{w.b[i]} << 32);
    for (std::size_t i = 0; i < lanes; ++i) second[i] = unit_interval(std::uint64_t{w.c[i]} | std::uint64_t{w.d[i]} << 32);
}
}  // namespace

void SiteRandom::fill(bool normal, index_t first_site, index_t stream, std::span<double> out, std::span<double> second) const {
    if (!second.empty() && second.size() != out.size()) throw Error(Errc::invalid_argument, "SiteRandom: both outputs need the same length");
    if (first_site < 0 || stream < 0 || stream >= limit || first_site > limit || out.size() > static_cast<std::size_t>(limit - first_site))
        throw Error(Errc::invalid_argument, "SiteRandom: sites and stream must lie in [0, 2^48)");
    double u[lanes], v[lanes], p[lanes], q[lanes];
    for (std::size_t at = 0; at < out.size(); at += lanes) {
        const std::size_t n = std::min(lanes, out.size() - at);
        // Sites beyond the end may exceed 2^48 here. Their numbers are dropped.
        first_uniforms(key_, static_cast<std::uint64_t>(first_site) + at, static_cast<std::uint64_t>(stream), u, v);
        const double *x = u, *y = v;
        if (normal) {
            detail::normal_pairs(u, v, p, q, n);
            x = p;
            y = q;
        }
        std::copy_n(x, n, out.data() + at);
        if (!second.empty()) std::copy_n(y, n, second.data() + at);
    }
}

}  // namespace cksim
