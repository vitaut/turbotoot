#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "core/backend.hpp"

namespace turbotoot {

struct MockOptions {
  // Simulated round-trip times, so that the UI shows realistic loading states.
  std::chrono::milliseconds apiLatency{0};
  std::chrono::milliseconds mediaLatency{0};
};

// An offline stand-in for a Mastodon server that serves the sample data
// compiled into turbotoot and keeps new posts, boosts, favourites and
// bookmarks in memory. Thread-safe.
class MockBackend final : public Backend {
 public:
  // Media URLs in the sample data start with this; fetchMedia() serves them
  // from the embedded assets.
  static constexpr std::string_view mediaBaseUrl = "https://media.turbotoot.example/";

  // Throws ApiError if the embedded sample data cannot be parsed.
  explicit MockBackend(MockOptions options = {});

  bool signedIn() const override { return true; }
  mastodon::Instance instance() override;
  mastodon::Account verifyCredentials() override;
  Page<mastodon::Status> timeline(TimelineKind kind, const PageRequest& page) override;
  Page<mastodon::Notification> notifications(const PageRequest& page) override;
  std::vector<mastodon::CustomEmoji> customEmojis() override;
  SearchResults search(const std::string& query) override;
  mastodon::Status post(const NewStatus& status) override;
  mastodon::Status setReblogged(const std::string& id, bool reblogged) override;
  mastodon::Status setFavourited(const std::string& id, bool favourited) override;
  mastodon::Status setBookmarked(const std::string& id, bool bookmarked) override;
  std::vector<std::uint8_t> fetchMedia(const std::string& url) override;

 private:
  std::vector<mastodon::Status> statuses(TimelineKind kind) const;
  // Applies `change` to every copy of the status and returns the result.
  mastodon::Status update(const std::string& id, const std::function<void(mastodon::Status&)>& change);

  const MockOptions options_;
  mutable std::mutex mutex_;
  mastodon::Instance instance_;
  mastodon::Account account_;
  std::map<TimelineKind, std::vector<mastodon::Status>> timelines_;
  std::vector<mastodon::Notification> notifications_;
  std::vector<mastodon::CustomEmoji> emojis_;
  std::uint64_t lastId_ = 0;
};

}  // namespace turbotoot
