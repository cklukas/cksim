// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

namespace cksim {

// Largest resident memory of this process so far, in bytes. Zero if the system does not report it.
std::uint64_t peak_resident_bytes() noexcept;

}  // namespace cksim
