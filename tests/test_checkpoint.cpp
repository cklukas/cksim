// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
#include "check.hpp"
#include "cksim/checkpoint.hpp"
#include "cksim/hash.hpp"
#include "wave1d.hpp"

#include <complex>
#include <csignal>
#include <cstring>
#include <fstream>
#include <sys/wait.h>
#include <unistd.h>

using namespace cksim;
namespace fs = std::filesystem;

namespace {
// A directory of its own under the build tree, removed at exit.
struct Scratch {
    fs::path dir = fs::current_path() / ("checkpoint_test_" + std::to_string(::getpid()));
    Scratch() { fs::remove_all(dir); fs::create_directories(dir); }
    ~Scratch() { std::error_code ec; fs::remove_all(dir, ec); }
} scratch;

std::string slurp(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}
void spill(const fs::path& p, const std::string& s) { std::ofstream(p, std::ios::binary) << s; }

Identity wave_identity(index_t cells = 64) { return Identity().set("model", "wave").set("cells", cells).set("dt", 0.5 / static_cast<double>(cells)).set("boundary", "periodic"); }
void save_wave(const fs::path& p, const wave1d::Wave& w, const StepClock& c, const SaveOptions& o = {.durable = false}) {
    save_checkpoint(p, wave_identity(), c, [&](CheckpointWriter& out) { out.put("u", w.u.storage()); out.put("v", w.v.storage()); out.put("a", w.a.storage()); }, o);
}
void load_wave(const fs::path& p, wave1d::Wave& w, StepClock& c, const Identity& id = wave_identity()) {
    const auto in = Checkpoint::open(p, id);
    in.get("u", w.u.storage());
    in.get("v", w.v.storage());
    in.get("a", w.a.storage());
    in.restore(c);
}
const auto wave_step = [](wave1d::Wave& s, const StepClock& c) { s.step(c.dt()); };
template <class A, class B>
bool same_bits(const A& a, const B& b) { return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(a[0])) == 0; }
}  // namespace

TEST("checksum: published XXH64 values, independent of how the data is split") {
    CHECK(checksum("") == 0xef46db3751d8e999ULL);
    CHECK(checksum("a") == 0xd24ec4f1a98c6e5bULL);
    CHECK(checksum("abc") == 0x44bc2cf5ad770999ULL);
    std::string s;
    for (int i = 0; i < 1000; ++i) s += static_cast<char>(i * 37 + 11);
    for (const std::size_t cut : std::vector<std::size_t>{1, 7, 31, 32, 33, 64, 500}) {
        Checksum c;
        for (std::size_t at = 0; at < s.size(); at += cut) c.update(s.data() + at, std::min(cut, s.size() - at));
        CHECK(c.value() == checksum(s));
    }
    CHECK(hex(0x0123456789abcdefULL) == "0123456789abcdef");
}

TEST("identity: exact doubles, sorted text, readable differences") {
    const Identity a = Identity().set("z", 0.1).set("a", 3).set("flag", true).set("name", "x = y");
    CHECK(a.text() == "a=3\nflag=true\nname=x = y\nz=0.1\n");
    CHECK(Identity::parse(a.text()) == a);
    CHECK(Identity().set("x", 0.1 + 0.2).entries().at("x") == "0.30000000000000004");
    CHECK(Identity().set("x", 1.0).digest() != Identity().set("x", std::nextafter(1.0, 2.0)).digest());
    const auto d = a.differences(Identity().set("z", 0.2).set("a", 3).set("flag", true).set("extra", 1));
    CHECK(d.size() == 3 && d[0] == "name: 'x = y' against nothing" && d[1] == "z: '0.1' against '0.2'" && d[2] == "extra: nothing against '1'");
    CHECK_ERROR(invalid_argument, Identity().set("a", 1).set("a", 1));
    CHECK_ERROR(invalid_argument, Identity().set("a=b", 1));
    CHECK_ERROR(invalid_argument, Identity().set("a", "two\nlines"));
    CHECK_ERROR(format, Identity::parse("no line end"));
}

TEST("a stopped and resumed run equals the continuous run bit by bit") {
    const auto file = scratch.dir / "wave.ckpt";
    wave1d::Wave whole = wave1d::travelling_wave(64), part = wave1d::travelling_wave(64), resumed(64, 1, 1);
    StepClock a(0.5 / 64), b(0.5 / 64), c(0.5 / 64);
    run_until(a, 1000, whole, wave_step);
    run_until(b, 333, part, wave_step);
    save_wave(file, part, b);
    load_wave(file, resumed, c);
    CHECK(c.step() == 333 && c.time() == b.time());
    run_until(c, 1000, resumed, wave_step);
    CHECK(same_bits(whole.u.storage(), resumed.u.storage()) && same_bits(whole.v.storage(), resumed.v.storage()));
    CHECK(a.time() == c.time());
}

TEST("saving from an observer: every record restarts to the same end") {
    wave1d::Wave w = wave1d::travelling_wave(64);
    StepClock clock(0.5 / 64);
    std::vector<fs::path> files;
    const Observer<wave1d::Wave> save{20, [&](const StepClock& c, const wave1d::Wave& s) { files.push_back(scratch.dir / ("s" + std::to_string(c.step()))); save_wave(files.back(), s, c); }};
    run_until<wave1d::Wave>(clock, 100, w, wave_step, std::span(&save, 1));
    CHECK(files.size() == 6);
    for (const auto& f : files) {
        wave1d::Wave r(64, 1, 1);
        StepClock c(0.5 / 64);
        load_wave(f, r, c);
        run_until<wave1d::Wave>(c, 100, r, wave_step, {}, {.observe_start = false});
        CHECK(same_bits(w.u.storage(), r.u.storage()));
    }
}

TEST("sections: every element type, scalars, empty arrays, wrong requests") {
    const auto file = scratch.dir / "types.ckpt";
    const std::vector<float> f{1.5f, -2.0f};
    const std::vector<std::uint64_t> rng{1, ~0ULL, 42, 7};
    const std::vector<std::int32_t> i{-5};
    const std::string text = "block";
    save_checkpoint(file, Identity(), StepClock(1), [&](CheckpointWriter& w) {
        w.put("f", f); w.put("rng", rng); w.put("i", i); w.put("text", std::span<const char>(text)); w.put("nothing", std::vector<double>{}); w.put("flux", -0.0); w.put("count", std::int64_t{1} << 40);
    });
    const auto c = Checkpoint::open(file, Identity());
    CHECK(c.sections().size() == 7 && c.file_bytes() == fs::file_size(file));
    CHECK(c.vector<float>("f") == f && c.vector<std::uint64_t>("rng") == rng && c.vector<std::int32_t>("i") == i && c.vector<double>("nothing").empty());
    CHECK(std::signbit(c.value<double>("flux")) && c.value<std::int64_t>("count") == std::int64_t{1} << 40);
    const auto t = c.vector<char>("text");
    CHECK(std::string(t.begin(), t.end()) == text);
    CHECK_ERROR(missing_section, c.value<double>("absent"));
    CHECK_ERROR(missing_section, c.value<double>("count"));       // another type
    CHECK_ERROR(missing_section, c.value<float>("f"));            // another length
    CHECK_ERROR(invalid_argument, save_checkpoint(file, Identity(), StepClock(1), [&](CheckpointWriter& w) { w.put("x", 1.0); w.put("x", 2.0); }));
    CHECK(Checkpoint::open(file, Identity()).sections().size() == 7);   // the failed save left the old record alone
}

TEST("vectors and complex values: loading mirrors saving") {
    using C = std::complex<double>;
    const auto file = scratch.dir / "complex.ckpt";
    const std::vector<double> x{1, 2, 3};
    const std::vector<C> z{{1, -2}, {0.1, 0.2}};
    const std::vector<std::complex<float>> f{{3, 4}};
    save_checkpoint(file, Identity(), StepClock(1), [&](CheckpointWriter& w) { w.put("x", x); w.put("z", z); w.put("f", f); w.put("one", C(5, 6)); }, {.durable = false});
    const auto c = Checkpoint::open(file, Identity());
    std::vector<double> x2(3), pairs(4), wrong(4);
    std::vector<C> z2(2), z3(3);
    const double* const place = x2.data();
    c.get("x", x2);
    c.get("z", z2);
    c.get("z", pairs);   // a complex section is a real one of twice the length
    CHECK(x2 == x && x2.data() == place && z2 == z && pairs == std::vector<double>({1, -2, 0.1, 0.2}));
    CHECK(c.vector<C>("z") == z && c.vector<std::complex<float>>("f") == f && c.value<C>("one") == C(5, 6));
    CHECK(c.sections()[1].type == ElementType::f64 && c.sections()[1].count == 4);
    CHECK_ERROR(missing_section, c.get("x", wrong));
    CHECK_ERROR(missing_section, c.get("z", z3));
    CHECK_ERROR(missing_section, c.vector<C>("x"));   // three real numbers are no complex ones
    CHECK_ERROR(missing_section, c.vector<C>("f"));
    CHECK(wrong == std::vector<double>(4) && z3 == std::vector<C>(3));
}

TEST("every single-byte change and every truncation is refused, and the state is not touched") {
    const auto file = scratch.dir / "small.ckpt", bad = scratch.dir / "bad.ckpt";
    const std::vector<double> x{1, 2, 3};
    save_checkpoint(file, Identity().set("n", 3), StepClock(0.5), [&](CheckpointWriter& w) { w.put("x", x); }, {.durable = false});
    const std::string good = slurp(file);
    std::vector<double> state{7, 7, 7};
    int accepted = 0, touched = 0;
    const auto refused = [&](const std::string& contents) {
        spill(bad, contents);
        try {
            const auto c = Checkpoint::open(bad, Identity().set("n", 3));
            c.get("x", std::span<double>(state));
            ++accepted;
        } catch (const Error&) {}
        touched += state != std::vector<double>{7, 7, 7};
    };
    for (std::size_t p = 0; p < good.size(); ++p) for (const int bit : {0, 7}) {
        std::string s = good;
        s[p] = static_cast<char>(s[p] ^ (1 << bit));
        refused(s);
    }
    for (std::size_t n = 0; n < good.size(); ++n) refused(good.substr(0, n));
    refused(good + "x");
    refused(good + good);
    CHECK(accepted == 0 && touched == 0);
    spill(bad, good);
    CHECK(Checkpoint::open(bad, Identity().set("n", 3)).vector<double>("x") == x);
    spill(bad, good.substr(0, good.size() - 8));
    CHECK_ERROR(truncated, Checkpoint::inspect(bad));
    spill(bad, std::string(500, 'z'));
    CHECK_ERROR(format, Checkpoint::inspect(bad));
    std::string damaged = good;
    damaged[good.size() - 40] ^= 1;
    spill(bad, damaged);
    CHECK_ERROR(checksum, Checkpoint::inspect(bad));
    CHECK_ERROR(io, Checkpoint::inspect(scratch.dir / "absent.ckpt"));
}

TEST("changed inputs are refused and named") {
    const auto file = scratch.dir / "identity.ckpt";
    wave1d::Wave w = wave1d::travelling_wave(64);
    StepClock c(0.5 / 64);
    save_wave(file, w, c);
    std::string why;
    try { load_wave(file, w, c, wave_identity(128)); } catch (const Error& e) { why = e.what(); CHECK(e.code() == Errc::identity_mismatch); }
    CHECK(why.find("cells: '64' against '128'") != std::string::npos && why.find("dt:") != std::string::npos && why.find("model") == std::string::npos);
    CHECK_ERROR(identity_mismatch, Checkpoint::open(file, Identity()));
}

TEST("a failure at any stage of a save keeps the previous record and leaves no partial file") {
    const auto file = scratch.dir / "failing.ckpt";
    fs::path partial = file;
    partial += ".partial";
    wave1d::Wave w = wave1d::travelling_wave(64);
    StepClock c(0.5 / 64);
    save_wave(file, w, c);
    const std::string before = slurp(file);
    w.step(c.dt());
    c.advance();
    for (const char* stage : {"open", "header", "section u", "section v", "section a", "written", "validated"}) {
        bool thrown = false;
        try { save_wave(file, w, c, {.durable = false, .probe = [&](std::string_view s) { if (s == stage) throw std::runtime_error("disk full"); }}); } catch (const std::runtime_error&) { thrown = true; }
        CHECK(thrown && slurp(file) == before && !fs::exists(partial));
    }
    save_wave(file, w, c);
    CHECK(Checkpoint::inspect(file).step() == 1);
}

TEST("a process killed during a save keeps the previous record, and the next save works") {
    const auto file = scratch.dir / "killed.ckpt";
    wave1d::Wave w = wave1d::travelling_wave(64);
    StepClock c(0.5 / 64);
    save_wave(file, w, c);
    w.step(c.dt());
    c.advance();
    std::int64_t expected = 0;
    for (const char* stage : {"open", "header", "section u", "section a", "written", "validated", "replaced"}) {
        const pid_t child = ::fork();
        if (child == 0) {
            save_wave(file, w, c, {.durable = false, .probe = [&](std::string_view s) { if (s == stage) ::raise(SIGKILL); }});
            ::_exit(0);
        }
        int status = 0;
        CHECK(::waitpid(child, &status, 0) == child && WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL);
        if (std::string_view(stage) == "replaced") expected = 1;
        CHECK(Checkpoint::open(file, wave_identity()).step() == expected);
    }
    w.step(c.dt());
    c.advance();
    save_wave(file, w, c);
    CHECK(Checkpoint::open(file, wave_identity()).step() == 2);
}

TEST("only one process saves to a path at a time") {
    const auto file = scratch.dir / "shared.ckpt";
    wave1d::Wave w = wave1d::travelling_wave(64);
    StepClock c(0.5 / 64);
    bool refused = false;
    save_wave(file, w, c, {.durable = false, .probe = [&](std::string_view s) {
        if (s != "header") return;
        const pid_t child = ::fork();
        if (child == 0) {
            int code = 1;
            try { save_wave(file, w, c); } catch (const Error& e) { code = e.code() == Errc::io ? 0 : 2; }
            ::_exit(code);
        }
        int status = 0;
        ::waitpid(child, &status, 0);
        refused = WIFEXITED(status) && WEXITSTATUS(status) == 0;
    }});
    CHECK(refused && Checkpoint::open(file, wave_identity()).step() == 0);
}

TEST("an opened record keeps its contents when the path is replaced") {
    const auto file = scratch.dir / "replaced.ckpt";
    const auto save = [&](double v) { save_checkpoint(file, Identity(), StepClock(1), [&](CheckpointWriter& w) { w.put("x", v); }, {.durable = false}); };
    save(1);
    const auto old = Checkpoint::open(file, Identity());
    save(2);
    CHECK(old.value<double>("x") == 1 && Checkpoint::open(file, Identity()).value<double>("x") == 2);
}

int main() { return test::run(); }
