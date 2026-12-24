// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
// Index rules at the edge of the domain. Physical boundary conditions belong to the model.
#pragma once
#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>

#include "cksim/field.hpp"
#include "cksim/iterate.hpp"

// Cell bodies are large and appear at several call sites, where compilers stop inlining them. That costs up to half the speed.
// Clang takes the request at the call, GCC only for everything a function calls.
#if defined(__clang__)
#define CKSIM_INLINE_CALL [[clang::always_inline]]
#define CKSIM_INLINE_ALL_CALLS
#else
#define CKSIM_INLINE_CALL
#define CKSIM_INLINE_ALL_CALLS [[gnu::flatten]]
#endif

namespace cksim {

enum class Boundary {
    periodic,   // index i and i + n are the same cell
    clamp       // indices outside the domain read the nearest cell
};

constexpr index_t wrap_index(index_t i, index_t n) noexcept {
    const index_t r = i % n;
    return r < 0 ? r + n : r;
}
constexpr index_t map_index(Boundary b, index_t i, index_t n) noexcept {
    return b == Boundary::periodic ? wrap_index(i, n) : std::clamp<index_t>(i, 0, n - 1);
}

// f(i, im, ip) for i = 0 ... n-1 with the mapped neighbours i - 1 and i + 1.
// The inner part has constant distances, so the compiler sees a plain loop.
template <class F>
CKSIM_INLINE_ALL_CALLS inline void for_each_with_neighbours(Boundary b, index_t n, F&& f) {
    CKSIM_INLINE_CALL f(index_t{0}, map_index(b, -1, n), map_index(b, 1, n));
    for (index_t i = 1; i < n - 1; ++i) { CKSIM_INLINE_CALL f(i, i - 1, i + 1); }
    if (n > 1) { CKSIM_INLINE_CALL f(n - 1, map_index(b, n - 2, n), map_index(b, n, n)); }
}

// A cell of a 3D grid with its lower and upper neighbours along each axis.
struct Cell3 {
    index_t i, j, k, im, jm, km, ip, jp, kp;

    // The index at offset -1, 0 or 1 along an axis, for stencils given as a list of offsets.
    constexpr index_t x(int d) const noexcept { return pick(d, im, i, ip); }
    constexpr index_t y(int d) const noexcept { return pick(d, jm, j, jp); }
    constexpr index_t z(int d) const noexcept { return pick(d, km, k, kp); }

private:
    static constexpr index_t pick(int d, index_t below, index_t here, index_t above) noexcept {
        assert(d >= -1 && d <= 1);
        return d < 0 ? below : d > 0 ? above : here;
    }
};
// The cell with plain neighbours, for fields with a filled halo.
constexpr Cell3 cell_in_halo_field(index_t i, index_t j, index_t k) noexcept { return {i, j, k, i - 1, j - 1, k - 1, i + 1, j + 1, k + 1}; }

// f(cell) for every cell of plane k, with mapped neighbours. The usual body of one parallel chunk.
template <class F>
CKSIM_INLINE_ALL_CALLS inline void for_each_in_plane(Boundary b, const Index<3>& n, index_t k, F&& f) {
    const index_t km = map_index(b, k - 1, n[2]), kp = map_index(b, k + 1, n[2]);
    for (index_t j = 0; j < n[1]; ++j) {
        const index_t jm = map_index(b, j - 1, n[1]), jp = map_index(b, j + 1, n[1]);
        for_each_with_neighbours(b, n[0], [&](index_t i, index_t im, index_t ip) { CKSIM_INLINE_CALL f(Cell3{i, j, k, im, jm, km, ip, jp, kp}); });
    }
}

// Copies the mapped interior values into the halo of every component, corners included.
template <class T, int Rank>
void fill_halo(const FieldView<T, Rank>& v, const std::array<Boundary, static_cast<std::size_t>(Rank)>& rule) {
    const auto& n = v.layout().extents();
    const auto boxes = halo_boxes<Rank>(n, v.layout().halo());
    for (int c = 0; c < v.layout().components(); ++c)
        for (std::size_t q = 0; q < boxes.size(); ++q) {
            const std::size_t a = q / 2;
            for_each(boxes[q], [&](auto... i) {
                const Index<Rank> to{i...};
                Index<Rank> from = to;
                from[a] = map_index(rule[a], to[a], n[a]);
                v.data()[v.layout().offset(c, to) - v.layout().origin_offset()] = v.data()[v.layout().offset(c, from) - v.layout().origin_offset()];
            });
        }
}

}  // namespace cksim
