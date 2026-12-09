#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <string_view>

namespace turbotoot::timefmt {

using Timestamp = std::chrono::sys_seconds;

// Parses an RFC 3339 timestamp as returned by the Mastodon API, for example
// "2025-01-26T10:24:00.000Z" or "2025-01-26T12:24:00+02:00". Fractional
// seconds are ignored and a bare date means midnight UTC.
std::optional<Timestamp> parse(std::string_view text);

enum class Zone { Local, Utc };

// Formats `time` as "YYYY-MM-DD HH:MM".
std::string format(Timestamp time, Zone zone = Zone::Local);

// Formats `time` the way the API does, e.g. "2025-01-26T10:24:00.000Z".
std::string formatRfc3339(Timestamp time);

}  // namespace turbotoot::timefmt
