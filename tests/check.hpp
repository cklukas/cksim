// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
// A very small test harness: no download, no dependency.
#pragma once
#include <cmath>
#include <functional>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

#include "cksim/error.hpp"

namespace test {

inline int failures = 0, checks = 0;
inline std::vector<std::pair<std::string, std::function<void()>>>& cases() {
    static std::vector<std::pair<std::string, std::function<void()>>> all;
    return all;
}
struct Register {
    Register(const char* name, std::function<void()> f) { cases().emplace_back(name, std::move(f)); }
};
inline void report(bool ok, const char* file, int line, const std::string& what) {
    ++checks;
    if (ok) return;
    ++failures;
    std::cerr << file << ':' << line << ": failed: " << what << '\n';
}
template <class F>
void expect_error(cksim::Errc want, F&& f, const char* file, int line, const char* what) {
    try {
        f();
        report(false, file, line, std::string(what) + " did not throw");
    } catch (const cksim::Error& e) {
        report(e.code() == want, file, line, std::string(what) + " threw " + cksim::to_string(e.code()) + ": " + e.what());
    }
}
inline int run() {
    for (auto& [name, f] : cases()) {
        const int before = failures;
        try {
            f();
        } catch (const std::exception& e) {
            report(false, name.c_str(), 0, std::string("unexpected exception: ") + e.what());
        }
        std::cout << (failures == before ? "ok      " : "FAILED  ") << name << '\n';
    }
    std::cout << checks << " checks, " << failures << " failures\n";
    return failures == 0 ? 0 : 1;
}

}  // namespace test

#define TEST_CAT2(a, b) a##b
#define TEST_CAT(a, b) TEST_CAT2(a, b)
#define TEST(name)                                                                       \
    static void TEST_CAT(test_body_, __LINE__)();                                        \
    static const ::test::Register TEST_CAT(test_reg_, __LINE__)(name, TEST_CAT(test_body_, __LINE__)); \
    static void TEST_CAT(test_body_, __LINE__)()
#define CHECK(cond) ::test::report(static_cast<bool>(cond), __FILE__, __LINE__, #cond)
#define CHECK_NEAR(a, b, tol)                                                            \
    do {                                                                                 \
        const double test_a = (a), test_b = (b);                                         \
        ::test::report(std::abs(test_a - test_b) <= (tol), __FILE__, __LINE__, std::string(#a " = ") + std::to_string(test_a) + ", expected " #b " = " + std::to_string(test_b)); \
    } while (0)
#define CHECK_ERROR(code, expr) ::test::expect_error(::cksim::Errc::code, [&] { (void)(expr); }, __FILE__, __LINE__, #expr)
