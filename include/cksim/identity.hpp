// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
// The full description of a run as sorted key-value text. A restart is accepted only if every entry agrees.
#pragma once
#include <concepts>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace cksim {

class Identity {
public:
    // Keys and values are single lines, keys without '='. Setting a key twice is an error.
    Identity& set(const std::string& key, std::string_view value);
    Identity& set(const std::string& key, const char* value) { return set(key, std::string_view(value)); }
    Identity& set(const std::string& key, double value);   // shortest text that reads back to the same double
    Identity& set(const std::string& key, std::integral auto value) {
        if constexpr (std::same_as<decltype(value), bool>) return set(key, std::string_view(value ? "true" : "false"));
        else return set(key, std::string_view(std::to_string(value)));
    }

    const std::map<std::string, std::string>& entries() const noexcept { return entries_; }
    std::string text() const;                       // "key=value\n" for every entry, sorted by key
    std::string digest() const;                     // checksum of text(), for file names
    static Identity parse(std::string_view text);   // inverse of text()

    // One line per key that is missing on a side or has another value. Empty means equal.
    std::vector<std::string> differences(const Identity& other) const;
    friend bool operator==(const Identity&, const Identity&) = default;

private:
    std::map<std::string, std::string> entries_;
};

}  // namespace cksim
