// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
// Points at random places for models without a grid (a Poisson process), stored in the order of the cells they lie in.
// Coordinates are measured in cells. Finding the points near another one, and what a point means, belongs to the model.
#pragma once
#include <algorithm>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <limits>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

#include "cksim/parallel.hpp"
#include "cksim/random.hpp"

namespace cksim {

// The cells are a box of an unbounded lattice, for example {{0, 0}, {64, 64}} or {{-8, -8, -8}, {8, 8, 8}}. The points of
// a cell depend on the seed, the stream and the index of the cell, but not on the box. A larger box therefore holds the
// same points and more. A periodic box is a box whose cells the model visits with wrap_index.
template <int Rank, class T = double>
class RandomPoints {
    static_assert(Rank >= 1 && Rank <= 4, "RandomPoints: 1 to 4 axes");
    static_assert(std::is_same_v<T, double> || std::is_same_v<T, float>, "RandomPoints: double or float");
    static constexpr std::size_t R = static_cast<std::size_t>(Rank);
    static constexpr int bits = 48 / Rank;   // of a site number, for each axis

public:
    // Indices of cells lie in [-limit, limit). For float, a cell far from the origin would also be too coarse.
    static constexpr index_t limit = index_t{1} << (std::is_same_v<T, float> && bits > 23 ? 22 : bits - 1);
    static constexpr double max_mean = 500;

    explicit RandomPoints(const Box<Rank>& cells) : RandomPoints(cells, 0) {}
    // `marks` further uniform numbers belong to every point, for example a time or a kind. A template, because GCC 12 would
    // otherwise find two meanings in RandomPoints<1>({{0}, {50}}): cells 0 to 50, or a copy of points with 50 marks.
    template <std::integral M>
    explicit RandomPoints(const Box<Rank>& cells, M marks) : cells_(cells) {
        if (cells.empty() || std::cmp_less(marks, 0) || !std::in_range<int>(marks)) throw Error(Errc::invalid_argument, "RandomPoints: at least one cell is needed, and marks must not be negative");
        for (std::size_t a = 0; a < R; ++a)
            if (cells.lo[a] < -limit || cells.hi[a] > limit) throw Error(Errc::invalid_argument, "RandomPoints: a cell is too far from the origin");
        start_.assign(static_cast<std::size_t>(detail::checked_add(cells.size(), 1, "RandomPoints")), 0);
        columns_.resize(R + static_cast<std::size_t>(marks));
    }

    // Replaces all points by new ones, on average `mean` per cell. With `keep`, cells for which keep(index) is false stay
    // empty and the others are the same as without it. keep runs on the workers. After an exception there are no points.
    void draw(WorkerPool& pool, const SiteRandom& random, double mean, index_t stream = 0) {
        draw(pool, random, mean, stream, [](const Index<Rank>&) { return true; });
    }
    template <class Keep>
    void draw(WorkerPool& pool, const SiteRandom& random, double mean, index_t stream, Keep&& keep) {
        // The first number of a cell gives the number of its points, so all places are known before the first point is drawn.
        const std::vector<double> up_to = cumulative(mean);
        if (buffer_.size() < static_cast<std::size_t>(pool.workers())) buffer_.resize(static_cast<std::size_t>(pool.workers()));
        try {
            start_[0] = 0;
            for_each_row(pool, [&](index_t cell, Index<Rank> i, index_t n, int worker) {
                auto& first = buffer_[static_cast<std::size_t>(worker)];
                first.resize(static_cast<std::size_t>(n));
                random.fill_uniform(site(i), stream, first);
                for (std::size_t q = 0; q < first.size(); ++q, ++i[0]) {
                    index_t count = 0;
                    if (keep(static_cast<const Index<Rank>&>(i)))
                        while (first[q] >= up_to[static_cast<std::size_t>(count)]) ++count;
                    start_[static_cast<std::size_t>(cell) + q + 1] = count;
                }
            });
            for (std::size_t c = 1; c < start_.size(); ++c) start_[c] += start_[c - 1];
            for (auto& column : columns_) column.resize(static_cast<std::size_t>(size()));
            for_each_row(pool, [&](index_t cell, Index<Rank> i, index_t n, int) {
                for (index_t c = cell; c < cell + n; ++c, ++i[0]) {
                    const Range points = in_cell(c);
                    if (points.size() == 0) continue;
                    RandomSequence next = random.at(site(i), stream);
                    next.uniform();
                    for (index_t p = points.begin; p < points.end; ++p)
                        for (std::size_t a = 0; a < columns_.size(); ++a) columns_[a][static_cast<std::size_t>(p)] = inside(a < R ? i[a] : 0, next.uniform());
                }
            });
        } catch (...) {
            std::fill(start_.begin(), start_.end(), index_t{0});
            for (auto& column : columns_) column.clear();
            throw;
        }
    }

    index_t size() const noexcept { return start_.back(); }
    const Box<Rank>& cells() const noexcept { return cells_; }
    index_t cell(const Index<Rank>& i) const noexcept {   // number of a cell inside the box, the first axis fastest
        index_t c = 0;
        for (std::size_t a = R; a-- > 0;) c = c * (cells_.hi[a] - cells_.lo[a]) + i[a] - cells_.lo[a];
        return c;
    }
    Range in_cell(index_t cell) const noexcept { return {start_[static_cast<std::size_t>(cell)], start_[static_cast<std::size_t>(cell) + 1]}; }

    // One value for every point. index <= x < index + 1 holds along every axis for the cell of the point, and 0 <= mark < 1.
    std::span<const T> x(int axis) const { return column(axis, 0, R); }
    std::span<const T> mark(int number) const { return column(number, R, columns_.size() - R); }

    // The site number of a cell in SiteRandom, the same for every box. With another stream, it gives a cell more numbers.
    static index_t site(const Index<Rank>& i) noexcept {
        index_t s = 0;
        for (std::size_t a = R; a-- > 0;) s = (s << bits) + i[a] + (index_t{1} << (bits - 1));
        return s;
    }

private:
    // up_to[k]: probability of at most k points
    static std::vector<double> cumulative(double mean) {
        if (!(mean >= 0 && mean <= max_mean)) throw Error(Errc::invalid_argument, "RandomPoints: the mean number of points per cell must lie in [0, 500]. Choose smaller cells for more");
        double p = std::exp(-mean), sum = p;
        std::vector<double> up_to{sum};
        for (int k = 1; k < mean || p > 1e-18; ++k) up_to.push_back(sum += p *= mean / k);
        up_to.push_back(std::numeric_limits<double>::infinity());
        return up_to;
    }
    static T inside(index_t cell, double u) noexcept {
        const auto x = static_cast<T>(static_cast<double>(cell) + u), end = static_cast<T>(cell + 1);
        return x < end ? x : std::nextafter(end, -std::numeric_limits<T>::infinity());   // rounding must not move a point into the next cell
    }
    // f(number, index, n, worker) for pieces of n cells that follow each other along the first axis
    template <class F>
    void for_each_row(WorkerPool& pool, F&& f) {
        parallel_for(pool, static_cast<index_t>(start_.size()) - 1, 4096, [&](Range r, int worker) {
            while (r.begin < r.end) {
                Index<Rank> i{};
                index_t rest = r.begin;
                for (std::size_t a = 0; a < R; ++a) {
                    const index_t n = cells_.hi[a] - cells_.lo[a];
                    i[a] = cells_.lo[a] + rest % n;
                    rest /= n;
                }
                const index_t n = std::min(r.end - r.begin, cells_.hi[0] - i[0]);
                f(r.begin, i, n, worker);
                r.begin += n;
            }
        });
    }
    std::span<const T> column(int q, std::size_t first, std::size_t count) const {
        if (q < 0 || static_cast<std::size_t>(q) >= count) throw Error(Errc::invalid_argument, "RandomPoints: no such axis or mark");
        return columns_[first + static_cast<std::size_t>(q)];
    }

    Box<Rank> cells_;
    std::vector<index_t> start_;            // first point of every cell, and the number of all points at the end
    std::vector<std::vector<T>> columns_;   // coordinates, then marks
    std::vector<std::vector<double>> buffer_;
};

}  // namespace cksim
