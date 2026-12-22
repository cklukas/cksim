// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
#include "cksim/version.hpp"

#include "cksim/error.hpp"

namespace cksim {

const char* version() noexcept { return CKSIM_VERSION; }
const char* source_revision() noexcept { return CKSIM_REVISION; }

const char* to_string(Errc code) noexcept {
    switch (code) {
        case Errc::invalid_argument: return "invalid argument";
        case Errc::overflow: return "overflow";
        case Errc::storage_too_small: return "storage too small";
        case Errc::nested_parallel: return "nested parallel region";
        case Errc::cancelled: return "cancelled";
        case Errc::io: return "input/output error";
        case Errc::format: return "unsupported format";
        case Errc::truncated: return "wrong file length";
        case Errc::checksum: return "checksum mismatch";
        case Errc::identity_mismatch: return "identity mismatch";
        case Errc::missing_section: return "missing section";
    }
    return "unknown error";
}

}  // namespace cksim
