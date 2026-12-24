// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
#include "cksim/points.hpp"

#include <numbers>
#include <set>
#include <vector>

#include "check.hpp"
#include "cksim/boundary.hpp"

using namespace cksim;

namespace {
template <int Rank, class T>
std::vector<std::vector<T>> all_columns(const RandomPoints<Rank, T>& p, int marks) {
    std::vector<std::vector<T>> out;
    for (int a = 0; a < Rank; ++a) out.emplace_back(p.x(a).begin(), p.x(a).end());
    for (int m = 0; m < marks; ++m) out.emplace_back(p.mark(m).begin(), p.mark(m).end());
    return out;
}
// Index of cell c, by the plain definition: the first axis is the fastest.
template <int Rank, class T>
Index<Rank> index_of(const RandomPoints<Rank, T>& p, index_t c) {
    Index<Rank> i{};
    for (std::size_t a = 0; a < i.size(); ++a) {
        const index_t n = p.cells().hi[a] - p.cells().lo[a];
        i[a] = p.cells().lo[a] + c % n;
        c /= n;
    }
    return i;
}
// Every point lies in its cell, every mark in [0, 1), and the cells follow each other without a gap.
template <int Rank, class T>
bool in_place(const RandomPoints<Rank, T>& p, int marks) {
    bool ok = p.in_cell(0).begin == 0 && p.in_cell(p.cells().size() - 1).end == p.size();
    for (index_t c = 0; c < p.cells().size(); ++c) {
        const auto i = index_of(p, c);
        ok = ok && p.cell(i) == c && (c == 0 || p.in_cell(c).begin == p.in_cell(c - 1).end);
        for (index_t q = p.in_cell(c).begin; q < p.in_cell(c).end; ++q) {
            const auto n = static_cast<std::size_t>(q);
            for (int a = 0; a < Rank; ++a) ok = ok && p.x(a)[n] >= static_cast<T>(i[static_cast<std::size_t>(a)]) && p.x(a)[n] < static_cast<T>(i[static_cast<std::size_t>(a)] + 1);
            for (int m = 0; m < marks; ++m) ok = ok && p.mark(m)[n] >= 0 && p.mark(m)[n] < 1;
        }
    }
    return ok;
}
}  // namespace

TEST("points: a cell uses the numbers of its site, first the count, then the coordinates and marks of each point") {
    const SiteRandom random(65);
    RandomPoints<3> p({{-3, -2, 5}, {2, 2, 8}}, 2);
    WorkerPool pool(1);
    const double mean = 1.7;
    p.draw(pool, random, mean, 11);
    index_t point = 0;
    bool same = true;
    for (index_t c = 0; c < p.cells().size(); ++c) {
        const auto i = index_of(p, c);
        auto next = random.at(RandomPoints<3>::site(i), 11);
        // the smallest n for which the probability of at most n points is larger than the first number
        const double u = next.uniform();
        index_t n = 0;
        for (double sum = std::exp(-mean); sum <= u; ++n) sum += std::exp(-mean + static_cast<double>(n + 1) * std::log(mean) - std::lgamma(static_cast<double>(n + 2)));
        same = same && p.in_cell(c) == Range{point, point + n};
        for (; point < p.in_cell(c).end; ++point) {
            const auto q = static_cast<std::size_t>(point);
            for (int a = 0; a < 3; ++a) same = same && p.x(a)[q] == static_cast<double>(i[static_cast<std::size_t>(a)]) + next.uniform();
            for (int m = 0; m < 2; ++m) same = same && p.mark(m)[q] == next.uniform();
        }
    }
    CHECK(same);
    CHECK(point == p.size() && point > 60 && point < 150);   // 102 expected
}

TEST("points: the same for every number of workers, in every box, with and without marks") {
    const SiteRandom random(1);
    const Box<2> large{{-130, -90}, {170, 80}}, small{{-5, -90}, {60, 13}};
    RandomPoints<2> a(large, 1), b(small), c({{-5, -90}, {60, 13}}, 3);
    WorkerPool one(1), two(2), four(4);
    a.draw(one, random, 0.8, 3);
    const auto reference = all_columns(a, 1);
    for (auto* pool : {&two, &four}) {
        RandomPoints<2> again(large, 1);
        again.draw(*pool, random, 2.5, 4);   // other points before must leave no trace
        again.draw(*pool, random, 0.8, 3);
        CHECK(all_columns(again, 1) == reference);
        CHECK(again.in_cell(777) == a.in_cell(777));
    }
    b.draw(four, random, 0.8, 3);
    c.draw(two, random, 0.8, 3);
    bool counts = true, first = true;
    for_each(small, [&](index_t i, index_t j) {
        const Range in_a = a.in_cell(a.cell({i, j})), in_b = b.in_cell(b.cell({i, j})), in_c = c.in_cell(c.cell({i, j}));
        counts = counts && in_a.size() == in_b.size() && in_a.size() == in_c.size();
        if (in_a.size() > 0)
            for (int k = 0; k < 2; ++k) {
                const double x = a.x(k)[static_cast<std::size_t>(in_a.begin)];
                first = first && x == b.x(k)[static_cast<std::size_t>(in_b.begin)] && x == c.x(k)[static_cast<std::size_t>(in_c.begin)];
            }
    });
    CHECK(counts);
    CHECK(first);
    b.draw(one, random, 0.8, 4);   // another stream gives other points
    CHECK(b.size() > 0 && b.x(0)[0] != c.x(0)[0]);
}

TEST("points: cells that are not kept stay empty and do not change the others") {
    const SiteRandom random(7);
    const Box<3> box{{-9, -9, -9}, {9, 9, 9}};
    const auto near = [](const Index<3>& i) { return i[0] * i[0] + i[1] * i[1] + i[2] * i[2] < 50; };
    RandomPoints<3, float> all(box, 1), some(box, 1);
    WorkerPool pool(3);
    all.draw(pool, random, 1, 5);
    some.draw(pool, random, 1, 5, near);
    bool ok = true;
    index_t kept = 0;
    for (index_t c = 0; c < box.size(); ++c) {
        const Range a = all.in_cell(c), b = some.in_cell(c);
        const bool keep = near(index_of(all, c));
        kept += keep;
        ok = ok && b.size() == (keep ? a.size() : 0);
        for (index_t q = 0; ok && q < b.size(); ++q) {
            const auto u = static_cast<std::size_t>(a.begin + q), v = static_cast<std::size_t>(b.begin + q);
            ok = all.x(0)[u] == some.x(0)[v] && all.x(1)[u] == some.x(1)[v] && all.x(2)[u] == some.x(2)[v] && all.mark(0)[u] == some.mark(0)[v];
        }
    }
    CHECK(ok);
    CHECK(kept > 1000 && kept < 2000);
    CHECK(in_place(some, 1));
}

TEST("points: none leaves its cell, also where single precision rounds up") {
    const SiteRandom random(3);
    WorkerPool pool(4);
    RandomPoints<1, float> far({{RandomPoints<1, float>::limit - 20000}, {RandomPoints<1, float>::limit}}, 1);   // steps of a quarter
    far.draw(pool, random, 3);
    CHECK(in_place(far, 1));
    RandomPoints<2, float> negative({{-40000 / 2, -7}, {-19000, 7}}, 1);
    negative.draw(pool, random, 3);
    CHECK(in_place(negative, 1));
    RandomPoints<4> four({{-2048, 2040, 0, -1}, {-2040, 2048, 7, 6}}, 1);
    four.draw(pool, random, 1);
    CHECK(in_place(four, 1));
    // without the correction, some would have left
    index_t at_the_end = 0;
    for (index_t c = 0; c < far.cells().size(); ++c)
        for (index_t q = far.in_cell(c).begin; q < far.in_cell(c).end; ++q) at_the_end += far.x(0)[static_cast<std::size_t>(q)] == static_cast<float>(far.cells().lo[0] + c) + 0.75F;
    CHECK(at_the_end > far.size() / 3);   // the last quarter and the half quarter that would be rounded up
}

TEST("points: numbers per cell follow the Poisson distribution, for small and large means") {
    const SiteRandom random(2026);
    WorkerPool pool(4);
    const double cells = 300.0 * 300.0;
    for (double mean : {0.05, 1.0, 6.5, 120.0, 500.0}) {
        RandomPoints<2, float> p({{0, 0}, {300, 300}});
        p.draw(pool, random, mean, static_cast<index_t>(mean * 100));
        double square = 0, neighbours = 0;
        std::vector<double> seen(1200, 0);
        for (index_t c = 0; c < p.cells().size(); ++c) {
            const double n = static_cast<double>(p.in_cell(c).size()), d = n - mean;
            square += d * d;
            neighbours += d * (static_cast<double>(p.in_cell((c + 1) % p.cells().size()).size()) - mean);
            seen[std::min<std::size_t>(static_cast<std::size_t>(n), seen.size() - 1)] += 1;
        }
        // five standard deviations of the mean, the variance and the correlation of neighbours
        CHECK(std::abs(static_cast<double>(p.size()) - cells * mean) < 5 * std::sqrt(cells * mean));
        CHECK(std::abs(square / cells - mean) < 5 * std::sqrt((mean + 2 * mean * mean) / cells));
        CHECK(std::abs(neighbours / cells) < 5 * mean / std::sqrt(cells));
        double chi = 0, groups = 0, want = 0, have = 0;
        for (std::size_t n = 0; n < seen.size(); ++n) {
            const double k = static_cast<double>(n);
            want += cells * std::exp(-mean + k * std::log(mean) - std::lgamma(k + 1));
            have += seen[n];
            if (want < 20) continue;
            chi += (have - want) * (have - want) / want;
            groups += 1;
            want = have = 0;
        }
        CHECK(std::abs(chi - (groups - 1)) < 5 * std::sqrt(2 * groups) + 5);
    }
    RandomPoints<1> none({{0}, {50}});
    none.draw(pool, random, 0);
    CHECK(none.size() == 0 && none.x(0).empty() && none.in_cell(49).size() == 0);
}

TEST("points: number of pairs within a distance in a periodic box, for one to three axes") {
    const SiteRandom random(14);
    WorkerPool pool(4);
    const double mean = 0.9, reach = 1.6;
    const auto pairs = [&]<int Rank>(const Box<Rank>& box, double ball) {
        RandomPoints<Rank> p(box);
        p.draw(pool, random, mean, Rank);
        const index_t n = box.hi[0];
        ReduceScratch<index_t> scratch;
        const auto found = parallel_reduce(
            pool, scratch, box.size(), 512, index_t{0},
            [&](Range r, int) {
                index_t sum = 0;
                for (index_t c = r.begin; c < r.end; ++c)
                    for_each(Box<3>{{-2, Rank > 1 ? -2 : 0, Rank > 2 ? -2 : 0}, {3, Rank > 1 ? 3 : 1, Rank > 2 ? 3 : 1}}, [&](index_t di, index_t dj, index_t dk) {
                        auto i = index_of(p, c);
                        const index_t step[3] = {di, dj, dk};
                        for (std::size_t a = 0; a < i.size(); ++a) i[a] = wrap_index(i[a] + step[a], n);
                        const Range other = p.in_cell(p.cell(i));
                        for (index_t q = p.in_cell(c).begin; q < p.in_cell(c).end; ++q)
                            for (index_t s = other.begin; s < other.end; ++s) {
                                double square = 0;
                                for (int a = 0; a < Rank; ++a) {
                                    double d = p.x(a)[static_cast<std::size_t>(s)] - p.x(a)[static_cast<std::size_t>(q)];
                                    d -= static_cast<double>(n) * std::round(d / static_cast<double>(n));
                                    square += d * d;
                                }
                                sum += q != s && square < reach * reach;
                            }
                    });
                return sum;
            },
            [](index_t a, index_t b) { return a + b; });
        const double count = static_cast<double>(found) / 2, want = static_cast<double>(box.size()) * mean * mean * ball / 2;
        // variance of the number of pairs in a Poisson process: expected pairs + points * (mean * ball)^2
        CHECK(std::abs(count - want) < 5 * std::sqrt(want + static_cast<double>(box.size()) * mean * mean * ball * mean * ball));
        CHECK(count > 1000);
    };
    pairs(Box<1>{{0}, {20000}}, 2 * reach);
    pairs(Box<2>{{0, 0}, {120, 120}}, std::numbers::pi * reach * reach);
    pairs(Box<3>{{0, 0, 0}, {24, 24, 24}}, 4 * std::numbers::pi / 3 * reach * reach * reach);
}

TEST("points: site numbers are different, valid and follow each other along the first axis") {
    const auto L3 = RandomPoints<3>::limit;
    using Line = RandomPoints<1, float>;
    CHECK(L3 == 32768 && RandomPoints<4>::limit == 2048);
    CHECK(RandomPoints<2>::limit == index_t{1} << 23 && Line::limit == index_t{1} << 22);
    CHECK(RandomPoints<3>::site({-L3, -L3, -L3}) == 0);
    CHECK(RandomPoints<3>::site({L3 - 1, L3 - 1, L3 - 1}) == SiteRandom::limit - 1);
    CHECK(RandomPoints<1>::site({RandomPoints<1>::limit - 1}) == SiteRandom::limit - 1);
    CHECK(RandomPoints<3>::site({5, -7, 9}) + 1 == RandomPoints<3>::site({6, -7, 9}));
    CHECK((RandomPoints<2>::site({5, -7}) == RandomPoints<2, float>::site({5, -7})));
    std::set<index_t> seen;
    for_each(Box<3>{{-6, -6, -6}, {6, 6, 6}}, [&](index_t i, index_t j, index_t k) { seen.insert(RandomPoints<3>::site({i, j, k})); });
    CHECK(seen.size() == 12 * 12 * 12);
}

TEST("points: wrong arguments are refused, and an exception leaves no points") {
    const SiteRandom random(1);
    WorkerPool pool(2);
    CHECK_ERROR(invalid_argument, RandomPoints<2>({{0, 0}, {5, 0}}));
    CHECK_ERROR(invalid_argument, RandomPoints<1>({{0}, {5}}, -1));
    CHECK_ERROR(invalid_argument, RandomPoints<3>({{0, 0, 32700}, {1, 1, 32769}}));
    CHECK_ERROR(invalid_argument, RandomPoints<4>({{-2049, 0, 0, 0}, {1, 1, 1, 1}}));
    RandomPoints<1> p({{0}, {20000}}, 1);
    p.draw(pool, random, 2);
    const auto before = all_columns(p, 1);
    CHECK_ERROR(invalid_argument, p.draw(pool, random, -0.1));
    CHECK_ERROR(invalid_argument, p.draw(pool, random, 501));
    CHECK_ERROR(invalid_argument, p.draw(pool, random, std::nan("")));
    CHECK(all_columns(p, 1) == before);   // refused before anything happened
    CHECK_ERROR(invalid_argument, p.x(1));
    CHECK_ERROR(invalid_argument, p.x(-1));
    CHECK_ERROR(invalid_argument, p.mark(1));
    CHECK_ERROR(cancelled, p.draw(pool, random, 2, 0, [](const Index<1>& i) { return i[0] < 9000 ? true : throw Error(Errc::cancelled, "stop"); }));
    CHECK(p.size() == 0 && p.x(0).empty() && p.in_cell(17).size() == 0 && p.in_cell(19999).size() == 0);
    p.draw(pool, random, 2);
    CHECK(all_columns(p, 1) == before);
    CHECK_ERROR(invalid_argument, p.draw(pool, random, 2, SiteRandom::limit));
    CHECK(p.size() == 0);
}

int main() { return test::run(); }
