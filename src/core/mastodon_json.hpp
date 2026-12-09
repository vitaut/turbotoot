#pragma once

#include <string_view>
#include <vector>

#include "core/model.hpp"

// Parsers for Mastodon API responses. Missing or null fields keep their
// defaults so that responses from older servers and other fediverse software
// still load. Text is sanitized for display. Malformed JSON or a response of
// the wrong shape throws ApiError with ErrorKind::Parse.
namespace turbotoot::mastodon {

Account parseAccount(std::string_view json);
Status parseStatus(std::string_view json);
std::vector<Status> parseStatuses(std::string_view json);
std::vector<Notification> parseNotifications(std::string_view json);
std::vector<CustomEmoji> parseCustomEmojis(std::string_view json);
SearchResults parseSearchResults(std::string_view json);
// Accepts both /api/v2/instance and the legacy /api/v1/instance format.
Instance parseInstance(std::string_view json);

}  // namespace turbotoot::mastodon
