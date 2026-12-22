// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace cksim {

// XXH64 (Yann Collet), seed 0. Detects accidental damage. It is no protection against deliberate changes.
class Checksum {
public:
    void update(const void* data, std::size_t bytes) noexcept;
    std::uint64_t value() const noexcept;

private:
    void block(const unsigned char* p) noexcept;
    std::array<std::uint64_t, 4> lane_{0x60ea27eeadc0b5d6ULL, 0xc2b2ae3d27d4eb4fULL, 0ULL, 0x61c8864e7a143579ULL};
    std::array<unsigned char, 32> pending_{};
    std::uint64_t total_ = 0;
    std::size_t held_ = 0;
};

std::uint64_t checksum(std::string_view bytes) noexcept;
std::string hex(std::uint64_t value);   // 16 lower-case digits

}  // namespace cksim
