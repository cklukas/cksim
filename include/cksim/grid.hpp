// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
// Geometry of a uniform rectangular grid: extents, spacing, origin, halo width and half-cell placement.
#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>

#include "cksim/error.hpp"

namespace cksim {

using index_t = std::int64_t;

template <int Rank>
using Index = std::array<index_t, static_cast<std::size_t>(Rank)>;

namespace detail {
inline index_t checked_mul(index_t a, index_t b, const char* what) {   // both operands are non-negative
    if (a != 0 && b > std::numeric_limits<index_t>::max() / a) throw Error(Errc::overflow, std::string(what) + ": size does not fit a 64-bit index");
    return a * b;
}
inline index_t checked_add(index_t a, index_t b, const char* what) {
    if (b > std::numeric_limits<index_t>::max() - a) throw Error(Errc::overflow, std::string(what) + ": size does not fit a 64-bit index");
    return a + b;
}
}  // namespace detail

// Half-open index box [lo, hi) along every axis.
template <int Rank>
struct Box {
    Index<Rank> lo{}, hi{};

    bool empty() const noexcept {
        for (std::size_t a = 0; a < static_cast<std::size_t>(Rank); ++a)
            if (hi[a] <= lo[a]) return true;
        return false;
    }
    index_t size() const {
        if (empty()) return 0;
        index_t n = 1;
        for (std::size_t a = 0; a < static_cast<std::size_t>(Rank); ++a) n = detail::checked_mul(n, hi[a] - lo[a], "Box");
        return n;
    }
    bool contains(const Index<Rank>& i) const noexcept {
        for (std::size_t a = 0; a < static_cast<std::size_t>(Rank); ++a)
            if (i[a] < lo[a] || i[a] >= hi[a]) return false;
        return true;
    }
    friend bool operator==(const Box&, const Box&) = default;
};

// true along an axis: the value lives half a cell above the integer index.
template <int Rank>
using Placement = std::array<bool, static_cast<std::size_t>(Rank)>;

// Component c of an edge field lives on the edge along axis c. Component c of a face field lives on the face normal to axis c.
inline constexpr std::array<Placement<3>, 3> edge_placement{{{true, false, false}, {false, true, false}, {false, false, true}}};
inline constexpr std::array<Placement<3>, 3> face_placement{{{false, true, true}, {true, false, true}, {true, true, false}}};
template <int Rank>
constexpr Placement<Rank> node_placement() noexcept { return Placement<Rank>{}; }
template <int Rank>
constexpr Placement<Rank> cell_placement() noexcept {
    Placement<Rank> p{};
    for (bool& b : p) b = true;
    return p;
}

template <int Rank>
class Grid {
    static_assert(Rank >= 1 && Rank <= 4, "cksim grids have one to four axes");

public:
    static constexpr int rank = Rank;
    using Real = std::array<double, static_cast<std::size_t>(Rank)>;

    Grid(const Index<Rank>& extents, const Real& spacing, const Real& origin, const Index<Rank>& halo = {})
        : extents_(extents), halo_(halo), spacing_(spacing), origin_(origin) {
        index_t total = 1;
        for (std::size_t a = 0; a < static_cast<std::size_t>(Rank); ++a) {
            if (extents[a] < 1) throw Error(Errc::invalid_argument, "Grid: extents must be at least 1");
            if (halo[a] < 0) throw Error(Errc::invalid_argument, "Grid: halo widths must not be negative");
            if (!(std::isfinite(spacing[a]) && spacing[a] > 0)) throw Error(Errc::invalid_argument, "Grid: spacing must be finite and positive");
            if (!std::isfinite(origin[a])) throw Error(Errc::invalid_argument, "Grid: origin must be finite");
            const index_t padded = detail::checked_add(extents[a], detail::checked_mul(2, halo[a], "Grid"), "Grid");
            total = detail::checked_mul(total, padded, "Grid");
        }
    }

    const Index<Rank>& extents() const noexcept { return extents_; }
    const Index<Rank>& halo() const noexcept { return halo_; }
    index_t extent(int axis) const { return extents_.at(static_cast<std::size_t>(axis)); }
    double spacing(int axis) const { return spacing_.at(static_cast<std::size_t>(axis)); }
    double origin(int axis) const { return origin_.at(static_cast<std::size_t>(axis)); }

    // origin + i * spacing, then half a cell. Halo indices give the unwrapped position outside the domain.
    double coordinate(int axis, index_t i, bool half = false) const noexcept {
        const auto a = static_cast<std::size_t>(axis);
        const double x = origin_[a] + static_cast<double>(i) * spacing_[a];
        return half ? x + 0.5 * spacing_[a] : x;
    }
    Real position(const Index<Rank>& i, const Placement<Rank>& p = {}) const noexcept {
        Real x{};
        for (int a = 0; a < Rank; ++a) x[static_cast<std::size_t>(a)] = coordinate(a, i[static_cast<std::size_t>(a)], p[static_cast<std::size_t>(a)]);
        return x;
    }

    // Number of an interior cell, first axis fastest, halo not counted. PeriodicSites numbers its sites the same way.
    index_t number(const Index<Rank>& i) const noexcept {
        index_t n = 0;
        for (std::size_t a = static_cast<std::size_t>(Rank); a-- > 0;) n = n * extents_[a] + i[a];
        return n;
    }

    Box<Rank> interior() const noexcept { return {Index<Rank>{}, extents_}; }
    Box<Rank> padded() const noexcept {
        Box<Rank> b;
        for (std::size_t a = 0; a < static_cast<std::size_t>(Rank); ++a) { b.lo[a] = -halo_[a]; b.hi[a] = extents_[a] + halo_[a]; }
        return b;
    }

private:
    Index<Rank> extents_, halo_;
    Real spacing_, origin_;
};

}  // namespace cksim
