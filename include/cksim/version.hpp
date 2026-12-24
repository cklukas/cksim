// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
#pragma once

namespace cksim {

const char* version() noexcept;           // project version, for example "0.2.0"
const char* source_revision() noexcept;   // commit passed at configure time, or an empty string

}  // namespace cksim
