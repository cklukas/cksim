// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
#pragma once
#include <stdexcept>
#include <string>

namespace cksim {

enum class Errc {
    invalid_argument,    // a value outside its documented range
    overflow,            // a size does not fit the index type
    storage_too_small,   // caller-owned memory is shorter than the layout needs
    nested_parallel,     // a pool with several workers entered from inside a parallel region
    cancelled,           // the caller asked to stop, output of the current call is incomplete
    io,                  // the operating system refused a file operation
    format,              // the file is not a checkpoint of a supported version
    truncated,           // the file is shorter or longer than it claims
    checksum,            // the file has the right length and wrong contents
    identity_mismatch,   // the checkpoint belongs to a different run
    missing_section      // a named section is absent, or has another type or length
};

const char* to_string(Errc code) noexcept;

class Error : public std::runtime_error {
public:
    Error(Errc code, const std::string& what) : std::runtime_error(what), code_(code) {}
    Errc code() const noexcept { return code_; }

private:
    Errc code_;
};

}  // namespace cksim
