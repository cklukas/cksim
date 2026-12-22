// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
#include <unistd.h>

#include <filesystem>
#include <string>

#include "check.hpp"
#include "cksim/cksim.hpp"

using namespace cksim;

TEST("sites: numbering, neighbours and colours on a 4D lattice with unequal extents") {
    const PeriodicSites<4> g({4, 6, 2, 8});
    CHECK(g.count() == 384);
    bool numbering = true, tables = true, colours = true;
    for (int s = 0; s < g.count(); ++s) {
        const auto& x = g.position(s);
        numbering = numbering && s == x[0] + 4 * (x[1] + 6 * (x[2] + 2 * x[3])) && g.site({x[0], x[1], x[2], x[3]}) == s;
        for (int a = 0; a < 4; ++a) {
            const auto q = static_cast<std::size_t>(a);
            const auto n = static_cast<int>(g.extents()[q]);
            tables = tables && g.up(s, a) == g.neighbours(s)[q] && g.down(s, a) == g.neighbours(s)[q + 4] && g.down(g.up(s, a), a) == s && g.up(g.down(s, a), a) == s;
            for (int b = 0; b < 4; ++b) tables = tables && g.position(g.up(s, a))[static_cast<std::size_t>(b)] == (a == b ? (x[q] + 1) % n : x[static_cast<std::size_t>(b)]);
            colours = colours && g.parity(s) != g.parity(g.up(s, a));
        }
    }
    CHECK(numbering);
    CHECK(tables);
    CHECK(colours);

    const auto order = g.two_colour_order();
    bool sorted = order.size() == 384;
    for (std::size_t i = 0; i < order.size(); ++i) sorted = sorted && g.parity(order[i]) == (i < 192 ? 0 : 1) && (i % 192 == 0 || order[i] > order[i - 1]);
    CHECK(sorted);
    CHECK(g.colour(1).size() == 192 && g.colour(1)[0] == order[192] && g.colour(0)[0] == 0);
}

TEST("sites: an odd extent has neighbours but no two colours, impossible sizes are refused") {
    const PeriodicSites<2> g({3, 4});
    CHECK(g.up(2, 0) == 0 && g.down(0, 0) == 2 && g.down(0, 1) == 9);
    CHECK_ERROR(invalid_argument, g.two_colour_order());
    CHECK_ERROR(invalid_argument, g.colour(0));
    CHECK_ERROR(invalid_argument, PeriodicSites<2>({0, 4}));
    CHECK_ERROR(overflow, PeriodicSites<4>({256, 256, 256, 256}));
}

namespace {
// A Markov chain of its own: Ising spins on a ring-shaped lattice, one random stream per chain, running averages in blocks.
struct Chain {
    const PeriodicSites<2>* sites = nullptr;
    std::uint64_t random = 1;
    std::int64_t updates = 0;
    std::vector<int> spin;
    double block = 0;                 // unfinished block
    std::vector<double> blocks;

    Chain(const PeriodicSites<2>& g, std::uint64_t seed) : sites(&g), random(seed), spin(static_cast<std::size_t>(g.count()), 1) {}
    double uniform() { random ^= random << 13; random ^= random >> 7; random ^= random << 17; return static_cast<double>(random >> 11) * 0x1p-53; }
    void update() {
        double m = 0;
        for (int s : sites->two_colour_order()) {
            int field = 0;
            for (int q : sites->neighbours(s)) field += spin[static_cast<std::size_t>(q)];
            m += spin[static_cast<std::size_t>(s)] = uniform() < 1 / (1 + std::exp(-0.6 * field)) ? 1 : -1;
        }
        block += m;
        if (++updates % 10 == 0) { blocks.push_back(block / 10); block = 0; }
    }
    void save(CheckpointWriter& w) const { w.put("random", random); w.put("spin", spin); w.put("block", block); w.put("blocks", blocks); }
    void load(const Checkpoint& c) { random = c.value<std::uint64_t>("random"); spin = c.vector<int>("spin"); block = c.value<double>("block"); blocks = c.vector<double>("blocks"); updates = c.step(); }
};
}  // namespace

TEST("ensemble: every chain continues bit by bit from its own file, whichever worker takes it") {
    const PeriodicSites<2> g({8, 6});
    constexpr int chains = 5;
    const auto id = [](int c) { return Identity().set("model", "spins").set("chain", c).set("start", "ordered"); };
    const auto dir = std::filesystem::current_path() / ("sites_test_" + std::to_string(::getpid()));
    std::filesystem::create_directories(dir);
    const auto file = [&](index_t c) { return dir / ("chain" + std::to_string(c)); };
    std::vector<Chain> whole, first;
    for (int c = 0; c < chains; ++c) { whole.emplace_back(g, 100 + c); first.emplace_back(g, 100 + c); }
    WorkerPool one(1), two(2), four(4);
    one.run(chains, [&](index_t c, int) { for (int i = 0; i < 95; ++i) whole[static_cast<std::size_t>(c)].update(); });
    // The chains stop at different counts, all inside a block.
    two.run(chains, [&](index_t c, int) {
        Chain& x = first[static_cast<std::size_t>(c)];
        for (index_t i = 0; i < 33 + c; ++i) x.update();
        save_checkpoint(file(c), id(static_cast<int>(c)), x.updates, [&](CheckpointWriter& w) { x.save(w); }, {.durable = false, .probe = {}});
    });
    std::vector<Chain> second(chains, Chain(g, 1));
    four.run(chains, [&](index_t k, int) {
        const index_t c = chains - 1 - k;   // another order than before
        Chain& x = second[static_cast<std::size_t>(c)];
        x.load(Checkpoint::open(file(c), id(static_cast<int>(c))));
        while (x.updates < 95) x.update();
    });
    bool same = true;
    for (std::size_t c = 0; c < chains; ++c) same = same && second[c].spin == whole[c].spin && second[c].random == whole[c].random && second[c].blocks == whole[c].blocks && second[c].block == whole[c].block && whole[c].blocks.size() == 9;
    CHECK(same);
    CHECK(whole[0].spin != whole[1].spin);
    CHECK(Checkpoint::inspect(file(2)).step() == 35 && Checkpoint::inspect(file(2)).time() == 0);
    CHECK_ERROR(identity_mismatch, Checkpoint::open(file(2), id(3)));
    CHECK_ERROR(invalid_argument, save_checkpoint(file(0), id(0), std::int64_t{-1}, [](CheckpointWriter&) {}));
    std::filesystem::remove_all(dir);
}

int main() { return test::run(); }
