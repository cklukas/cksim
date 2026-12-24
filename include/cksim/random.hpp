// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
// Random numbers that depend only on a seed, a site and a stream number. The order in which sites are visited and
// the number of workers do not matter, and a restart file needs no generator state.
// The generator is Philox 4x32 with 10 rounds, written from its description in J. K. Salmon, M. A. Moraes, R. O. Dror,
// D. E. Shaw, "Parallel random numbers: as easy as 1, 2, 3", SC 2011. It is not meant for cryptography.
#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <span>

#include "cksim/grid.hpp"

namespace cksim {

// Four random words for a counter and a key. Different counters give different blocks.
constexpr std::array<std::uint32_t, 4> philox4x32(std::array<std::uint32_t, 4> counter, std::array<std::uint32_t, 2> key) noexcept {
    for (int round = 0; round < 10; ++round) {
        const std::uint64_t a = std::uint64_t{0xD2511F53U} * counter[0], b = std::uint64_t{0xCD9E8D57U} * counter[2];
        counter = {static_cast<std::uint32_t>(b >> 32) ^ counter[1] ^ key[0], static_cast<std::uint32_t>(b),
                   static_cast<std::uint32_t>(a >> 32) ^ counter[3] ^ key[1], static_cast<std::uint32_t>(a)};
        key[0] += 0x9E3779B9U;
        key[1] += 0xBB67AE85U;
    }
    return counter;
}

// The upper 52 bits as the centre of one of 2^52 equal parts of (0, 1). Never 0 and never 1.
constexpr double unit_interval(std::uint64_t bits) noexcept { return (static_cast<double>(bits >> 12) + 0.5) * 0x1p-52; }

namespace detail {
// Box and Muller: two uniform numbers give two normal ones.
void normal_pairs(const double* u, const double* v, double* first, double* second, std::size_t n) noexcept;
}  // namespace detail

// The random numbers of one site, one after the other. Also a generator for std::shuffle and the like.
class RandomSequence {
public:
    using result_type = std::uint64_t;
    static constexpr result_type min() noexcept { return 0; }
    static constexpr result_type max() noexcept { return std::numeric_limits<result_type>::max(); }

    result_type operator()() {   // 64 random bits
        if (half_ == 2) {
            if (next_ > std::numeric_limits<std::uint32_t>::max()) throw Error(Errc::overflow, "RandomSequence: more than 2^33 numbers for one site and stream");
            counter_[0] = static_cast<std::uint32_t>(next_++);
            block_ = philox4x32(counter_, key_);
            half_ = 0;
        }
        const std::size_t w = 2 * half_++;
        return std::uint64_t{block_[w]} | std::uint64_t{block_[w + 1]} << 32;
    }
    double uniform() { return unit_interval((*this)()); }   // in (0, 1), both ends excluded

    // Mean 0 and variance 1 (Box and Muller). Two results use two uniform numbers. The largest possible value is 8.6.
    // Bits and uniform numbers are the same on every machine. This one uses log, sin and cos of the system's library.
    double normal() {
        if (has_second_) {
            has_second_ = false;
            return second_;
        }
        const double u = uniform(), v = uniform();
        double first;
        detail::normal_pairs(&u, &v, &first, &second_, 1);
        has_second_ = true;
        return first;
    }

private:
    friend class SiteRandom;
    RandomSequence(std::array<std::uint32_t, 4> counter, std::array<std::uint32_t, 2> key) noexcept : counter_(counter), block_{}, key_(key) {}

    std::array<std::uint32_t, 4> counter_, block_;
    std::array<std::uint32_t, 2> key_;
    std::uint64_t next_ = 0;
    std::size_t half_ = 2;
    double second_ = 0;
    bool has_second_ = false;
};

class SiteRandom {
public:
    static constexpr index_t limit = index_t{1} << 48;   // sites and streams are smaller than this

    explicit SiteRandom(std::uint64_t seed) noexcept : key_{static_cast<std::uint32_t>(seed), static_cast<std::uint32_t>(seed >> 32)} {}

    // The same arguments always give the same sequence, and different ones never share a block. `site` is for example
    // Grid::number or a site of PeriodicSites. `stream` separates several uses of one seed: a step, a sweep, a purpose.
    RandomSequence at(index_t site, index_t stream = 0) const {
        if (site < 0 || site >= limit || stream < 0 || stream >= limit) throw Error(Errc::invalid_argument, "SiteRandom: site and stream must lie in [0, 2^48)");
        const auto s = static_cast<std::uint64_t>(site), t = static_cast<std::uint64_t>(stream);
        return {{0, static_cast<std::uint32_t>(s), static_cast<std::uint32_t>(s >> 32) | static_cast<std::uint32_t>(t >> 32) << 16, static_cast<std::uint32_t>(t)}, key_};
    }

    // out[i] = at(first_site + i, stream).uniform() or .normal(), with the same bits and several times as fast.
    // If `second` is given, second[i] is the next number of the same site.
    void fill_uniform(index_t first_site, index_t stream, std::span<double> out, std::span<double> second = {}) const { fill(false, first_site, stream, out, second); }
    void fill_normal(index_t first_site, index_t stream, std::span<double> out, std::span<double> second = {}) const { fill(true, first_site, stream, out, second); }

private:
    void fill(bool normal, index_t first_site, index_t stream, std::span<double> out, std::span<double> second) const;
    std::array<std::uint32_t, 2> key_;
};

}  // namespace cksim
