// Copyright (c) 2026 Dr. Christian Klukas. All rights reserved.
// Index rules at the edge of the domain. Physical boundary conditions belong to the model.
#pragma once
#include <algorithm>
#include <array>
#include <cstddef>

#include "cksim/field.hpp"
#include "cksim/iterate.hpp"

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
inline void for_each_with_neighbours(Boundary b, index_t n, F&& f) {
    f(index_t{0}, map_index(b, -1, n), map_index(b, 1, n));
    for (index_t i = 1; i < n - 1; ++i) f(i, i - 1, i + 1);
    if (n > 1) f(n - 1, map_index(b, n - 2, n), map_index(b, n, n));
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
