// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
#include "cksim/hash.hpp"

#include <algorithm>
#include <bit>
#include <cstring>

namespace cksim {

static_assert(std::endian::native == std::endian::little, "cksim checkpoints are defined for little-endian machines");

namespace {
constexpr std::uint64_t P1 = 0x9e3779b185ebca87ULL, P2 = 0xc2b2ae3d27d4eb4fULL, P3 = 0x165667b19e3779f9ULL, P4 = 0x85ebca77c2b2ae63ULL, P5 = 0x27d4eb2f165667c5ULL;

template <class T>
T load(const unsigned char* p) noexcept {
    T v;
    std::memcpy(&v, p, sizeof v);
    return v;
}
constexpr std::uint64_t round(std::uint64_t acc, std::uint64_t word) noexcept { return std::rotl(acc + word * P2, 31) * P1; }
constexpr std::uint64_t merge(std::uint64_t h, std::uint64_t lane) noexcept { return (h ^ round(0, lane)) * P1 + P4; }
}  // namespace

void Checksum::block(const unsigned char* p) noexcept {
    for (std::size_t q = 0; q < 4; ++q) lane_[q] = round(lane_[q], load<std::uint64_t>(p + 8 * q));
}

void Checksum::update(const void* data, std::size_t bytes) noexcept {
    if (bytes == 0) return;
    const auto* p = static_cast<const unsigned char*>(data);
    total_ += bytes;
    if (held_ > 0) {
        const std::size_t take = std::min(bytes, pending_.size() - held_);
        std::memcpy(pending_.data() + held_, p, take);
        held_ += take;
        p += take;
        bytes -= take;
        if (held_ < pending_.size()) return;
        block(pending_.data());
        held_ = 0;
    }
    for (; bytes >= 32; p += 32, bytes -= 32) block(p);
    std::memcpy(pending_.data(), p, bytes);
    held_ = bytes;
}

std::uint64_t Checksum::value() const noexcept {
    std::uint64_t h = P5;
    if (total_ >= 32) {
        h = std::rotl(lane_[0], 1) + std::rotl(lane_[1], 7) + std::rotl(lane_[2], 12) + std::rotl(lane_[3], 18);
        for (const std::uint64_t v : lane_) h = merge(h, v);
    }
    h += total_;
    const unsigned char* p = pending_.data();
    std::size_t n = held_;
    for (; n >= 8; p += 8, n -= 8) h = std::rotl(h ^ round(0, load<std::uint64_t>(p)), 27) * P1 + P4;
    if (n >= 4) {
        h = std::rotl(h ^ load<std::uint32_t>(p) * P1, 23) * P2 + P3;
        p += 4;
        n -= 4;
    }
    for (; n > 0; ++p, --n) h = std::rotl(h ^ *p * P5, 11) * P1;
    h = (h ^ (h >> 33)) * P2;
    h = (h ^ (h >> 29)) * P3;
    return h ^ (h >> 32);
}

std::uint64_t checksum(std::string_view bytes) noexcept {
    Checksum c;
    c.update(bytes.data(), bytes.size());
    return c.value();
}

std::string hex(std::uint64_t value) {
    std::string s(16, '0');
    for (std::size_t i = 16; i-- > 0; value >>= 4) s[i] = "0123456789abcdef"[value & 15];
    return s;
}

}  // namespace cksim
