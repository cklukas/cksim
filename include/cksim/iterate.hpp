// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
// Serial traversal of index boxes. The first axis runs fastest.
#pragma once
#include <array>
#include <cstddef>

#include "cksim/grid.hpp"

namespace cksim {

namespace detail {
template <int Rank, int Axis, class F, class... I>
void for_each_axis(const Box<Rank>& b, F& f, I... inner) {
    if constexpr (Axis < 0) {
        f(inner...);
    } else {
        for (index_t i = b.lo[static_cast<std::size_t>(Axis)]; i < b.hi[static_cast<std::size_t>(Axis)]; ++i) for_each_axis<Rank, Axis - 1>(b, f, i, inner...);
    }
}
}  // namespace detail

// f(i), f(i, j), f(i, j, k) or f(i, j, k, l) for every index of the box.
template <int Rank, class F>
void for_each(const Box<Rank>& box, F&& f) {
    detail::for_each_axis<Rank, Rank - 1>(box, f);
}

// Disjoint boxes that cover the halo exactly: padded box minus interior. Boxes 2a and 2a+1 are the low and high
// side of axis a. They include the halo of the axes before a, so filling them in order also fills the corners.
template <int Rank>
std::array<Box<Rank>, 2 * static_cast<std::size_t>(Rank)> halo_boxes(const Index<Rank>& extents, const Index<Rank>& halo) {
    std::array<Box<Rank>, 2 * static_cast<std::size_t>(Rank)> out;
    for (std::size_t a = 0; a < static_cast<std::size_t>(Rank); ++a) {
        Box<Rank> b;
        for (std::size_t q = 0; q < static_cast<std::size_t>(Rank); ++q) {
            b.lo[q] = q < a ? -halo[q] : 0;
            b.hi[q] = q < a ? extents[q] + halo[q] : extents[q];
        }
        Box<Rank> low = b, high = b;
        low.lo[a] = -halo[a];
        low.hi[a] = 0;
        high.lo[a] = extents[a];
        high.hi[a] = extents[a] + halo[a];
        out[2 * a] = low;
        out[2 * a + 1] = high;
    }
    return out;
}

}  // namespace cksim
