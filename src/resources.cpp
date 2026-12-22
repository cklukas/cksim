// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
#include "cksim/resources.hpp"

#if defined(__unix__) || defined(__APPLE__)
#include <sys/resource.h>
#endif

namespace cksim {

std::uint64_t peak_resident_bytes() noexcept {
#if defined(__unix__) || defined(__APPLE__)
    rusage usage{};
    if (getrusage(RUSAGE_SELF, &usage) != 0) return 0;
#if defined(__APPLE__)
    return static_cast<std::uint64_t>(usage.ru_maxrss);          // bytes
#else
    return static_cast<std::uint64_t>(usage.ru_maxrss) * 1024;   // kibibytes
#endif
#else
    return 0;
#endif
}

}  // namespace cksim
