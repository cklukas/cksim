// Copyright (c) 2026 Dr. Christian Klukas
// SPDX-License-Identifier: MIT
#include "cksim/identity.hpp"

#include <array>
#include <charconv>

#include "cksim/error.hpp"
#include "cksim/hash.hpp"

namespace cksim {

Identity& Identity::set(const std::string& key, std::string_view value) {
    constexpr std::string_view breaks("\n\r\0", 3);
    if (key.empty() || key.find('=') != std::string::npos || key.find_first_of(breaks) != std::string::npos || value.find_first_of(breaks) != std::string_view::npos)
        throw Error(Errc::invalid_argument, "Identity: keys need text without '=', and keys and values must be single lines");
    if (!entries_.emplace(key, value).second) throw Error(Errc::invalid_argument, "Identity: '" + key + "' is set twice");
    return *this;
}

Identity& Identity::set(const std::string& key, double value) {
    std::array<char, 40> buffer{};
    const auto [end, ec] = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
    if (ec != std::errc{}) throw Error(Errc::invalid_argument, "Identity: cannot format the value of '" + key + "'");
    return set(key, std::string_view(buffer.data(), static_cast<std::size_t>(end - buffer.data())));
}

std::string Identity::text() const {
    std::string s;
    for (const auto& [k, v] : entries_) s += k + '=' + v + '\n';
    return s;
}

std::string Identity::digest() const { return hex(checksum(text())); }

Identity Identity::parse(std::string_view text) {
    Identity id;
    while (!text.empty()) {
        const std::size_t end = text.find('\n'), eq = text.find('=');
        if (end == std::string_view::npos || eq == std::string_view::npos || eq > end) throw Error(Errc::format, "Identity: malformed text");
        id.set(std::string(text.substr(0, eq)), text.substr(eq + 1, end - eq - 1));
        text.remove_prefix(end + 1);
    }
    return id;
}

std::vector<std::string> Identity::differences(const Identity& other) const {
    std::vector<std::string> out;
    for (const auto& [k, v] : entries_) {
        const auto it = other.entries_.find(k);
        if (it == other.entries_.end()) out.push_back(k + ": '" + v + "' against nothing");
        else if (it->second != v) out.push_back(k + ": '" + v + "' against '" + it->second + "'");
    }
    for (const auto& [k, v] : other.entries_)
        if (!entries_.contains(k)) out.push_back(k + ": nothing against '" + v + "'");
    return out;
}

}  // namespace cksim
