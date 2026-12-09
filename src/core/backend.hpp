#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "core/model.hpp"

namespace turbotoot {

enum class TimelineKind { Home, Local, Federated, Bookmarks, Favourites };

struct PageRequest {
  std::string maxId;  // Page::next of the previous page; empty for the newest page.
  int limit = 20;
};

// A page of a timeline or of the notifications, newest first.
template <typename T>
struct Page {
  std::vector<T> items;
  // Where the next older page starts, to be passed as PageRequest::maxId.
  // Empty if there is nothing older. Not necessarily the id of the last item:
  // bookmarks and favourites are paginated by when they were made.
  std::string next;
};

struct NewStatus {
  std::string text;
  std::string spoilerText;
  mastodon::Visibility visibility = mastodon::Visibility::Public;
  std::string inReplyToId;
  bool sensitive = false;
};

using mastodon::SearchResults;

// The Mastodon operations turbotoot uses. Calls block, so they are made from
// AsyncRunner worker threads, possibly concurrently. Failures are reported by
// throwing ApiError.
class Backend {
 public:
  virtual ~Backend() = default;

  // Whether requests are made on behalf of an account. If not, only public
  // information is available and the other calls fail with
  // ErrorKind::Unauthorized. Never changes.
  virtual bool signedIn() const = 0;

  // Makes requests in progress fail soon and later ones fail at once, so that
  // the backend can be discarded without waiting for slow servers.
  virtual void shutDown() {}

  virtual mastodon::Instance instance() = 0;
  virtual mastodon::Account verifyCredentials() = 0;
  virtual Page<mastodon::Status> timeline(TimelineKind kind, const PageRequest& page) = 0;
  virtual Page<mastodon::Notification> notifications(const PageRequest& page) = 0;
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
