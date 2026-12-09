#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "core/model.hpp"

namespace turbotoot {

enum class TimelineKind { Home, Local, Federated, Bookmarks, Favourites };

struct PageRequest {
  std::string maxId;  // Only return items older than this id; empty for the newest.
  int limit = 20;
};

struct NewStatus {
  std::string text;
  std::string spoilerText;
  mastodon::Visibility visibility = mastodon::Visibility::Public;
  std::string inReplyToId;
  bool sensitive = false;
};

struct SearchResults {
  std::vector<mastodon::Account> accounts;
  std::vector<mastodon::Status> statuses;
  std::vector<mastodon::Tag> hashtags;
};

// The Mastodon operations turbotoot uses. Calls block, so they are made from
// AsyncRunner worker threads, possibly concurrently. Failures are reported by
// throwing ApiError.
class Backend {
 public:
  virtual ~Backend() = default;

  virtual mastodon::Instance instance() = 0;
  virtual mastodon::Account verifyCredentials() = 0;
  virtual std::vector<mastodon::Status> timeline(TimelineKind kind, const PageRequest& page) = 0;
  virtual std::vector<mastodon::Notification> notifications(const PageRequest& page) = 0;
  virtual std::vector<mastodon::CustomEmoji> customEmojis() = 0;
  virtual SearchResults search(const std::string& query) = 0;
  virtual mastodon::Status post(const NewStatus& status) = 0;

  // These return the updated status itself, never the boost that wraps it.
  virtual mastodon::Status setReblogged(const std::string& id, bool reblogged) = 0;
  virtual mastodon::Status setFavourited(const std::string& id, bool favourited) = 0;
  virtual mastodon::Status setBookmarked(const std::string& id, bool bookmarked) = 0;

  // Downloads an avatar or emoji image.
  virtual std::vector<std::uint8_t> fetchMedia(const std::string& url) = 0;
};

}  // namespace turbotoot
