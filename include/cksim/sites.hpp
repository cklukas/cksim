// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
// Sites of a periodic lattice with tables of their nearest neighbours, for updates that visit one site at a time.
// Which numbers live on sites or links, and how they are updated, belongs to the model.
#pragma once
#include <array>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

#include "cksim/boundary.hpp"

namespace cksim {

template <int Rank>
class PeriodicSites {
    static constexpr std::size_t R = static_cast<std::size_t>(Rank);

public:
    using Site = std::int32_t;
    using Neighbours = std::array<Site, 2 * R>;   // up along axis 0, 1, ..., then down along axis 0, 1, ...

    // Sites are numbered with the first axis fastest.
    explicit PeriodicSites(const Index<Rank>& extents) : extents_(extents) {
        index_t n = 1;
        for (std::size_t a = 0; a < R; ++a) {
            if (extents[a] < 1) throw Error(Errc::invalid_argument, "PeriodicSites: extents must be at least 1");
            stride_[a] = n;
            n = detail::checked_mul(n, extents[a], "PeriodicSites");
            two_colours_ = two_colours_ && extents[a] % 2 == 0;
        }
        if (n > std::numeric_limits<Site>::max()) throw Error(Errc::overflow, "PeriodicSites: more sites than a 32-bit index can hold");
        position_.resize(static_cast<std::size_t>(n));
        neighbours_.resize(static_cast<std::size_t>(n));
        std::size_t s = 0;
        for_each(Box<Rank>{{}, extents}, [&](auto... i) {
            const Index<Rank> x{i...};
            for (std::size_t a = 0; a < R; ++a) {
                position_[s][a] = static_cast<Site>(x[a]);
                for (std::size_t down = 0; down < 2; ++down) {
                    auto y = x;
                    y[a] = wrap_index(x[a] + (down ? -1 : 1), extents[a]);
                    neighbours_[s][a + down * R] = site(y);
                }
            }
            ++s;
        });
        if (!two_colours_) return;
        order_.reserve(position_.size());
        for (int colour : {0, 1})
            for (Site q = 0; q < static_cast<Site>(n); ++q)
                if (parity(q) == colour) order_.push_back(q);
    }

    const Index<Rank>& extents() const noexcept { return extents_; }
    Site count() const noexcept { return static_cast<Site>(position_.size()); }
    Site site(const Index<Rank>& x) const noexcept {   // every coordinate inside its extent
        index_t s = 0;
        for (std::size_t a = 0; a < R; ++a) s += x[a] * stride_[a];
        return static_cast<Site>(s);
    }
    const std::array<Site, R>& position(Site s) const noexcept { return position_[static_cast<std::size_t>(s)]; }
    const Neighbours& neighbours(Site s) const noexcept { return neighbours_[static_cast<std::size_t>(s)]; }
    Site up(Site s, int axis) const noexcept { return neighbours(s)[static_cast<std::size_t>(axis)]; }
    Site down(Site s, int axis) const noexcept { return neighbours(s)[static_cast<std::size_t>(axis) + R]; }
    int parity(Site s) const noexcept {
        Site sum = 0;
        for (Site x : position(s)) sum += x;
        return static_cast<int>(sum % 2);
    }

    // All even sites, then all odd ones, each in rising order. No two sites of one colour are neighbours.
    // With an odd extent that is impossible, and the call is refused.
    std::span<const Site> two_colour_order() const {
        if (!two_colours_) throw Error(Errc::invalid_argument, "PeriodicSites: two colours need an even extent along every axis");
        return order_;
    }
    std::span<const Site> colour(int parity) const {
        const auto all = two_colour_order();
        if (parity != 0 && parity != 1) throw Error(Errc::invalid_argument, "PeriodicSites: a colour is 0 or 1");
        return all.subspan(parity ? all.size() / 2 : 0, all.size() / 2);
    }

private:
    Index<Rank> extents_{}, stride_{};
    bool two_colours_ = true;
    std::vector<std::array<Site, R>> position_;
    std::vector<Neighbours> neighbours_;
    std::vector<Site> order_;
};

}  // namespace cksim
